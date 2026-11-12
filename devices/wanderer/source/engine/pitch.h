// pitch.h — the note of a slice, for Key mode. Runs on the slicing thread (runSliceJob), once per slice.
//
// A YIN-style detector reads up to 5 windows of 2048 samples over the 400 ms after the slice's first 25 ms (the
// attack). Three states:
//   NOTE_SURE    one clear note: the windows agree, the signal is periodic, its lowest harmonics carry energy (not a
//                chord's common fundamental) and almost nothing sounds off its harmonics (not a voice over a chord)
//   NOTE_UNSURE  tonal but not one note: chords, mixes, notes that change inside the slice, pitch glides
//   NOTE_NONE    noise-like (hats, noise) or silent
// Tested in tools/tests/pitch_proto.cpp (generated notes, chords, drums, noise, and real recordings checked against
// pYIN): every "sure" note was right; chords, voice over guitar and noise were never "sure".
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
    const int tmin = std::max(2, (int)(sr / 1500)), tmax = std::min(n / 2, (int)(sr / 38));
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
// share of the first 8 harmonics' energy in harmonics 1-2: near 0 for a chord read as its common fundamental
inline double lowShare(const float* x, int n, double sr, double f0) {
    double e[9] = {}, tot = 0;
    for (int h = 1; h <= 8; h++) {
        const double w = 2 * M_PI * f0 * h / sr;
        if (w >= M_PI) break;
        const double c = 2 * std::cos(w);
        double s1 = 0, s2 = 0;
        const auto& hw = hann(n);
        for (int i = 0; i < n; i++) { const double s0 = x[i] * hw[(size_t)i] + c * s1 - s2; s2 = s1; s1 = s0; }
        e[h] = s1 * s1 + s2 * s2 - c * s1 * s2; tot += e[h];
    }
    return tot > 0 ? (e[1] + e[2]) / tot : 0;
}
// spectral flatness 60 Hz..10 kHz: near 0 tonal, toward 1 noise-like
inline double flatness(const float* x, int n, double sr) {
    const auto a = spectrum(x, n);
    const int lo = std::max(1, (int)(60.0 * n / sr)), hi = std::min(n / 2, (int)(10000.0 * n / sr));
    double lg = 0, ar = 0; int c = 0;
    for (int k = lo; k < hi; k++) { const double pw = std::norm(a[(size_t)k]) + 1e-20; lg += std::log(pw); ar += pw; c++; }
    return c > 0 ? std::exp(lg / c) / (ar / c) : 1;
}
// share of energy (60 Hz..5 kHz) off the harmonics of f0 (±4.5 %): other notes sounding
inline double offHarmonic(const float* x, int n, double sr, double f0) {
    const auto a = spectrum(x, n);
    const double bin = sr / n;
    double off = 0, tot = 0;
    for (int k = std::max(1, (int)(60 / bin)); k < std::min(n / 2, (int)(5000 / bin)); k++) {
        const double f = k * bin, pw = std::norm(a[(size_t)k]);
        const double h = std::max(1.0, std::round(f / f0));
        tot += pw;
        if (std::fabs(f - h * f0) > std::max(1.5 * bin, 0.045 * h * f0)) off += pw;
    }
    return tot > 1e-12 ? off / tot : 0;
}

}  // namespace pitchdetail

inline SliceNote detectNote(const float* x, long n, double sr) {
    using namespace pitchdetail;
    SliceNote out;
    const int W = 2048;
    const long skip = (long)(0.025 * sr);
    if (n < skip + W) return out;
    const long span = std::min<long>(n - skip - W, (long)(0.4 * sr));
    std::vector<double> mids, dips, lows, flats;
    for (int k = 0; k < 5; k++) {
        const long at = skip + (span > 0 ? span * k / 4 : 0);
        double e = 0;
        for (int i = 0; i < W; i++) e += (double)x[at + i] * x[at + i];
        if (e / W < 1e-7) continue;   // the sound has ended
        double dip;
        const double f = yin(x + at, W, sr, dip);
        if (f <= 0) continue;
        mids.push_back(69 + 12 * std::log2(f / 440)); dips.push_back(dip);
        lows.push_back(lowShare(x + at, W, sr, f)); flats.push_back(flatness(x + at, W, sr));
    }
    if (mids.empty()) return out;
    std::vector<double> s = mids;
    std::sort(s.begin(), s.end());
    const double midi = s[s.size() / 2];
    int agree = 0;
    for (double m : mids) if (std::fabs(m - midi) < 0.5) agree++;
    auto mean = [](const std::vector<double>& v) { double a = 0; for (double x2 : v) a += x2; return a / v.size(); };
    double conf = (1 - std::min(1.0, mean(dips) / 0.3)) * agree / (double)mids.size();
    const double ml = mean(lows);
    if (ml < 0.2) conf *= ml / 0.2;
    // other notes: one longer window (fine steps for low notes: A#1's harmonics are 58 Hz apart)
    int LW = W;
    while (LW < 8192 && skip + 2 * LW <= n) LW *= 2;
    const double other = offHarmonic(x + skip, LW, sr, 440 * std::pow(2, (midi - 69) / 12));
    const bool sure = conf > 0.5 && agree >= std::max<int>(2, (int)mids.size() * 3 / 4) && other < 0.05;
    out.midi = (float)midi;
    out.cls = sure ? NOTE_SURE : mean(flats) < 0.1 ? NOTE_UNSURE : NOTE_NONE;
    return out;
}

}  // namespace wnd
