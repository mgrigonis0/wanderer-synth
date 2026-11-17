// pitch.h — the note of a slice, for Key mode. Runs on the slicing thread (runSliceJob), once per slice.
//
// YIN on frames of ~90 ms (4096 samples at 44.1 / 48 kHz: the lowest notes, 38 Hz, fit twice) across the slice (up
// to 2 s of it, at most 12 frames). The slice's note is the one held longest: the frames within half a semitone of
// each other that weigh most (loudness x clarity), so a slide into the note, a drooping decay or a short second
// note don't decide it. Each frame is checked for an octave-high read (a weak fundamental, as on an upright bass,
// looks periodic at half the period; then there is real energy at half the frequency).
// Three states:
//   NOTE_SURE    one clear note: it holds at least half the slice's sound, is periodic, has a fundamental (a chord
//                read as its common fundamental has almost nothing there; bassoon, trombone and low piano have
//                little, so the bar is -25 dB), little off its harmonics (a quiet tail of
//                the previous note or a quiet pad is allowed), is not still sliding, and is not noise
//   NOTE_UNSURE  tonal but not one note: chords, mixes, two notes of similar length, slides that never settle
//   NOTE_NONE    noise-like (hats, noise) or silent
// Tested in tools/tests/pitch_eval.cpp (generated notes, slides, droops, bass-like tones, chords, drums, noise;
// optionally a real file against pYIN labels).
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <deque>
#include <vector>

namespace wnd {

enum { NOTE_NONE = 0, NOTE_UNSURE = 1, NOTE_SURE = 2 };

struct SliceNote { float midi = 0; unsigned char cls = NOTE_NONE; };

namespace pitchdetail {

// radix-2 FFT in place; twiddles from a per-size table (made once per size and thread), products written out by
// hand (std::complex's operator* adds NaN checks that made this the slowest part of slicing)
inline void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    thread_local std::deque<std::vector<std::complex<double>>> tables;   // deque: earlier tables never move
    const std::vector<std::complex<double>>* tw = nullptr;
    for (const auto& t : tables) if (t.size() == n / 2) tw = &t;
    if (!tw) {
        std::vector<std::complex<double>> t(n / 2);
        for (size_t k = 0; k < n / 2; k++) t[k] = std::polar(1.0, -2 * M_PI * (double)k / (double)n);
        tables.push_back(std::move(t));
        tw = &tables.back();
    }
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    double* d = reinterpret_cast<double*>(a.data());
    const double* w = reinterpret_cast<const double*>(tw->data());
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t half = len / 2, step = n / len;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < half; k++) {
                const double wr = w[2 * k * step], wi = w[2 * k * step + 1];
                double* u = d + 2 * (i + k); double* v = d + 2 * (i + k + half);
                const double vr = v[0] * wr - v[1] * wi, vi = v[0] * wi + v[1] * wr;
                v[0] = u[0] - vr; v[1] = u[1] - vi; u[0] += vr; u[1] += vi;
            }
    }
}
// Hann window of length n, made once per length and thread (the slicing thread)
inline const std::vector<double>& hann(int n) {
    thread_local std::deque<std::vector<double>> cache;   // deque: a returned window never moves
    for (const auto& w : cache) if ((int)w.size() == n) return w;
    std::vector<double> w((size_t)n);
    for (int i = 0; i < n; i++) w[(size_t)i] = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1));
    cache.push_back(std::move(w));
    return cache.back();
}
inline std::vector<std::complex<double>> spectrum(const float* x, int n) {
    std::vector<std::complex<double>> a((size_t)n);
    const auto& hw = hann(n);
    for (int i = 0; i < n; i++) a[(size_t)i] = x[i] * hw[(size_t)i];
    fft(a);
    return a;
}

// one window: cumulative-mean-normalised difference, first dip under 0.2 (else the deepest), parabolic refinement.
// Returns f0 and the dip depth (0 periodic .. 1 noise).
inline double yin(const float* x, int n, double sr, double& dip) {
    // 38 Hz .. 4.2 kHz (C8); up to 11-17d the top was 1500 Hz and flute, piccolo and high piano notes read octaves low
    const int tmin = std::max(2, (int)(sr / 4200)), tmax = std::min(n / 2, (int)(sr / 38));
    std::vector<double> d((size_t)tmax + 2, 0.0), c((size_t)tmax + 2, 1.0);
    const int m = n - tmax - 1;
    // d(t) = sum (x[i] - x[i+t])^2 over i < m = e(0) + e(t) - 2 r(t): the cross-correlation r by FFT, the energies
    // by running sums (the plain double loop cost ~1 s per 100 slices)
    size_t N = 1; while (N < (size_t)(n + m)) N <<= 1;
    std::vector<std::complex<double>> A(N), B(N);
    for (int i = 0; i < m; i++) A[(size_t)i] = x[i];
    for (int i = 0; i < n; i++) B[(size_t)i] = x[i];
    fft(A); fft(B);
    for (size_t k = 0; k < N; k++) A[k] = std::conj(A[k]) * B[k];
    for (auto& v : A) v = std::conj(v);   // inverse FFT via conjugates
    fft(A);
    std::vector<double> pre((size_t)n + 1, 0.0);
    for (int i = 0; i < n; i++) pre[(size_t)i + 1] = pre[(size_t)i] + (double)x[i] * x[i];
    const double e0 = pre[(size_t)m];
    for (int t = 1; t <= tmax + 1; t++) {
        const double r = A[(size_t)t].real() / (double)N;
        d[(size_t)t] = std::max(0.0, e0 + (pre[(size_t)(t + m)] - pre[(size_t)t]) - 2 * r);
    }
    double run = 0;
    for (int t = 1; t <= tmax + 1; t++) { run += d[(size_t)t]; c[(size_t)t] = run > 0 ? d[(size_t)t] * t / run : 1; }
    int best = -1;
    for (int t = tmin; t <= tmax; t++)
        if (c[(size_t)t] < 0.2) { while (t + 1 <= tmax && c[(size_t)t + 1] < c[(size_t)t]) t++; best = t; break; }
    if (best < 0) { best = tmin; for (int t = tmin; t <= tmax; t++) if (c[(size_t)t] < c[(size_t)best]) best = t; }
    dip = c[(size_t)best];
    double tt = best;
    if (best > 1 && best < tmax) {
        const double a = c[(size_t)best - 1], b = c[(size_t)best], cc = c[(size_t)best + 1], den = a - 2 * b + cc;
        if (std::fabs(den) > 1e-12) tt = best + 0.5 * (a - cc) / den;
    }
    return sr / tt;
}
// energy at one frequency (Goertzel, Hann window): exact where the spectrum's bins are too coarse (low notes)
inline double goertzel(const float* x, int n, double sr, double f) {
    const double w = 2 * M_PI * f / sr;
    if (w >= M_PI || f <= 0) return 0;
    const double c = 2 * std::cos(w);
    const auto& hw = hann(n);
    double s1 = 0, s2 = 0;
    for (int i = 0; i < n; i++) { const double s0 = x[i] * hw[(size_t)i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}
// energy near f in a power spectrum (the strongest of the 3 nearest bins)
inline double binE(const std::vector<double>& P, double bin, double f) {
    const int k = (int)std::lround(f / bin);
    double m = 0;
    for (int j = k - 1; j <= k + 1; j++) if (j >= 1 && j < (int)P.size()) m = std::max(m, P[(size_t)j]);
    return m;
}
// share of energy (from below the fundamental up to 5 kHz) off the harmonics of f0 (±4.5 %): other notes sounding.
// (Up to 11-17b the range started at 60 Hz: for notes under it, F#1 and below, the fundamental itself was left out.)
inline double offHarmonic(const float* x, int n, double sr, double f0) {
    const auto a = spectrum(x, n);
    const double bin = sr / n;
    double off = 0, tot = 0;
    for (int k = std::max(1, (int)(std::min(60.0, 0.7 * f0) / bin)); k < std::min(n / 2, (int)(5000 / bin)); k++) {
        const double f = k * bin, pw = std::norm(a[(size_t)k]);
        const double h = std::max(1.0, std::round(f / f0));
        tot += pw;
        if (std::fabs(f - h * f0) > std::max(1.5 * bin, 0.045 * h * f0)) off += pw;
    }
    return tot > 1e-12 ? off / tot : 0;
}
struct Frame { double midi, dip, e, flat, h1; long at; };

}  // namespace pitchdetail

inline SliceNote detectNote(const float* x, long n, double sr) {
    using namespace pitchdetail;
    SliceNote out;
    const double DIPMAX = 0.25;   // a frame counts as pitched below this YIN dip
    int W = 1024; while (W < 0.08 * sr) W <<= 1;
    const long skip = (long)(0.008 * sr);
    while (W > 1024 && n < skip + W) W >>= 1;   // short slices: shorter frames
    if (n < skip + W) return out;
    const long last = std::min<long>(n - W, skip + (long)(2.0 * sr));
    const long hop = std::max<long>(W / 3, (last - skip) / 11 + 1);
    std::vector<Frame> fr;
    double emax = 0;
    for (long at = skip; at <= last; at += hop) {
        double e = 0;
        for (int i = 0; i < W; i++) e += (double)x[at + i] * x[at + i];
        fr.push_back({0, 1, e / W, 1, 0, at});
        emax = std::max(emax, e / W);
    }
    if (emax < 1e-7) return out;   // silent
    std::vector<int> vo;           // pitched frames
    std::vector<double> P((size_t)W / 2);
    double flatSum = 0; int flatN = 0;
    const double bin = sr / W;
    for (size_t i = 0; i < fr.size(); i++) {
        Frame& f = fr[i];
        if (f.e < emax * 0.01 || f.e < 1e-7) continue;   // the sound has (nearly) ended
        double dip;
        const double hz = yin(x + f.at, W, sr, dip);
        // one spectrum per frame: flatness (60 Hz..10 kHz; near 0 tonal) and the harmonics' energies
        { const auto a = spectrum(x + f.at, W); for (int k = 0; k < W / 2; k++) P[(size_t)k] = std::norm(a[(size_t)k]); }
        { const int lo = std::max(1, (int)(60.0 / bin)), hi = std::min(W / 2, (int)(10000.0 / bin));
          double lg = 0, ar = 0;
          for (int k = lo; k < hi; k++) { const double pw = P[(size_t)k] + 1e-20; lg += std::log(pw); ar += pw; }
          f.flat = std::exp(lg / (hi - lo)) / (ar / (hi - lo)); }
        flatSum += f.flat; flatN++;
        if (hz <= 0 || dip > DIPMAX) continue;
        // octave-high read: real energy at half the frequency (> -20 dB; a clean read has < -30 dB there)
        const double eF = goertzel(x + f.at, W, sr, hz), eH = hz / 2 >= 36 ? goertzel(x + f.at, W, sr, hz / 2) : 0;
        const bool down = eH > 0.01 * eF;
        const double h = down ? hz / 2 : hz;
        // the fundamental against the strongest of harmonics 2-16 (below 5 kHz)
        double e1 = down ? eH : eF, mx = std::max(e1, down ? eF : binE(P, bin, 2 * h));
        for (int k = 3; k <= 16 && h * k < 5000; k++) mx = std::max(mx, binE(P, bin, h * k));
        f.h1 = mx > 0 ? e1 / mx : 0;
        f.midi = 69 + 12 * std::log2(h / 440);
        f.dip = dip;
        vo.push_back((int)i);
    }
    const double meanFlat = flatN ? flatSum / flatN : 1;
    if (vo.empty()) { out.cls = meanFlat < 0.1 ? NOTE_UNSURE : NOTE_NONE; return out; }
    // the note held longest: the frames within half a semitone that weigh most (loudness x clarity)
    auto w = [&](int i) { return std::sqrt(fr[(size_t)i].e) * (1 - fr[(size_t)i].dip); };
    double best = -1, centre = 0;
    for (int i : vo) {
        double s = 0;
        for (int j : vo) if (std::fabs(fr[(size_t)j].midi - fr[(size_t)i].midi) < 0.5) s += w(j);
        if (s > best) { best = s; centre = fr[(size_t)i].midi; }
    }
    { double sw = 0, sm = 0;
      for (int j : vo) if (std::fabs(fr[(size_t)j].midi - centre) < 0.5) { sw += w(j); sm += w(j) * fr[(size_t)j].midi; }
      centre = sm / sw; }
    std::vector<int> cl;   // the held frames
    double cw = 0;
    for (int j : vo) {
        const double d = std::fabs(fr[(size_t)j].midi - centre);
        if (d < 0.6) { cl.push_back(j); cw += w(j); }
        else if (std::fabs(d - 12) < 0.6) cw += w(j);   // the same note, read an octave off
    }
    double all = 0;
    for (const Frame& f : fr) if (f.e >= emax * 0.01) all += std::sqrt(f.e);
    const double share = cw / std::max(1e-12, all);   // of the whole slice's sound (unpitched frames count against)
    // other notes: one longer window from the first held frame (fine steps for low notes)
    const long a0 = fr[(size_t)cl.front()].at, a1 = std::min<long>(n, fr[(size_t)cl.back()].at + W);
    int LW = W; while (LW < 8192 && a0 + 2 * LW <= a1) LW *= 2;
    const double other = offHarmonic(x + a0, LW, sr, 440 * std::pow(2, (centre - 69) / 12));
    double md = 0, flh = 0;
    std::vector<double> h1s;
    for (int j : cl) { md += fr[(size_t)j].dip; flh += fr[(size_t)j].flat; h1s.push_back(fr[(size_t)j].h1); }
    md /= cl.size(); flh /= cl.size();
    std::sort(h1s.begin(), h1s.end());
    const double h1 = h1s[h1s.size() / 2];
    // still sliding: the held frames drift faster than 12 semitones a second (vibrato and droops stay under it)
    double slope = 0;
    { double st = 0, sm = 0, stt = 0, stm = 0; const double k = (double)cl.size();
      for (int j : cl) { const double t = fr[(size_t)j].at / sr, m = fr[(size_t)j].midi; st += t; sm += m; stt += t * t; stm += t * m; }
      const double den = k * stt - st * st;
      if (den > 1e-12) slope = (k * stm - st * sm) / den; }
    // a short slice (frames all overlap): its last window must agree too, or it is a slide that never settles
    bool settled = true;
    if (fr.size() <= 3 && n - W > fr[(size_t)cl.back()].at) {
        double dip2; const double hz = yin(x + (n - W), W, sr, dip2);
        if (hz > 0 && dip2 < DIPMAX) {
            const double d = std::fabs(69 + 12 * std::log2(hz / 440) - centre);
            if (d > 0.5 && std::fabs(d - 12) > 0.5) settled = false;
        }
    }
    const bool sure = settled && cl.size() >= std::min<size_t>(2, fr.size()) && share >= 0.5 && md < 0.2 && h1 >= 0.003
                      && other < 0.15 && flh < 0.05 && std::fabs(slope) < 12;
    out.midi = (float)centre;
    out.cls = sure ? NOTE_SURE : meanFlat < 0.1 ? NOTE_UNSURE : NOTE_NONE;   // (half-pitched drums, a tuned snare: no pitch)
    return out;
}

}  // namespace wnd
