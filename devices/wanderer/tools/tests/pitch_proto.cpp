// pitch_proto.cpp — offline test of per-slice note detection for the planned Key mode (nothing in the device uses it
// yet). A YIN-style detector looks at several windows after the slice's attack; a slice counts as "sure" when the
// windows agree and are clearly periodic. Generated material: single notes (saw, pluck, sine, vibrato), detuned
// notes, chords, drums, noise. Optional: pass .wav files (16/24-bit PCM or float, any channels) to print per-slice
// notes with the device's own slicing left out: each file is cut every 0.25 s.
//   g++ -std=c++17 -O2 -o pitch_proto pitch_proto.cpp && ./pitch_proto [file.wav ...]
//   ./pitch_proto --slice <0 Hits | 1 Notes> file.wav   slices like the device (Sens 25, Min Len 100 ms) and prints
//   "start end state midi conf" per slice (state 0 no pitch, 1 unsure, 2 sure)
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <complex>
#include "../../source/engine/analysis.h"   // the device's own slicing, for --slice

static const double SR = 44100;
static const char* NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static double OTHER_MAX = 0.05, TOL = 0.045;
struct Pitch { double midi = 0; double conf = 0, dip = 1, other = 0; bool sure = false; int cls = 0; };   // cls 0 no pitch, 1 unsure, 2 sure

// one window: YIN cumulative-mean-normalised difference, first dip under the threshold (else the global minimum),
// parabolic refinement. Returns f0 (0 = none) and the dip depth (0 = perfectly periodic, 1 = noise).
static double yin(const float* x, int n, double& dip) {
    const int tmin = (int)(SR / 1500), tmax = std::min(n / 2, (int)(SR / 38));
    std::vector<double> d(tmax + 2, 0.0);
    for (int t = 1; t <= tmax + 1; t++) {
        double s = 0;
        for (int i = 0; i < n - tmax - 1; i++) { const double e = x[i] - x[i + t]; s += e * e; }
        d[t] = s;
    }
    double run = 0;
    std::vector<double> c(tmax + 2, 1.0);
    for (int t = 1; t <= tmax + 1; t++) { run += d[t]; c[t] = run > 0 ? d[t] * t / run : 1; }
    int best = -1;
    for (int t = tmin; t <= tmax; t++) {
        if (c[t] < 0.2) { while (t + 1 <= tmax && c[t + 1] < c[t]) t++; best = t; break; }
    }
    if (best < 0) { best = tmin; for (int t = tmin; t <= tmax; t++) if (c[t] < c[best]) best = t; }
    dip = c[best];
    double tt = best;
    if (best > 1 && best < tmax) {
        const double a = c[best - 1], b = c[best], cc = c[best + 1], den = a - 2 * b + cc;
        if (std::fabs(den) > 1e-12) tt = best + 0.5 * (a - cc) / den;
    }
    return SR / tt;
}

// share of harmonic energy in the first two harmonics of f0 (Goertzel, harmonics 1..8). A chord read as one "note"
// is a common fundamental an octave or two under its notes: nothing sounds there, so this share is near 0.
static double lowShare(const float* x, int n, double f0) {
    double e[9] = {}, tot = 0;
    for (int h = 1; h <= 8; h++) {
        const double w = 2 * M_PI * f0 * h / SR; if (w >= M_PI) break;
        const double c = 2 * std::cos(w); double s1 = 0, s2 = 0;
        for (int i = 0; i < n; i++) { const double hann = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)); const double s0 = x[i] * hann + c * s1 - s2; s2 = s1; s1 = s0; }
        e[h] = s1 * s1 + s2 * s2 - c * s1 * s2; tot += e[h];
    }
    return tot > 0 ? (e[1] + e[2]) / tot : 0;
}

// tonality: spectral flatness of the window (geometric / arithmetic mean of the power spectrum, 60 Hz..10 kHz).
// Near 0 = tonal (notes, chords), near 1 = noise-like (hats, noise).
static void fftc(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> wl = std::polar(1.0, -2 * M_PI / len);
        for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1;
            for (size_t k = 0; k < len / 2; k++) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
}
static double flatness(const float* x, int n) {
    std::vector<std::complex<double>> a(n);
    for (int i = 0; i < n; i++) a[i] = x[i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)));
    fftc(a);
    const int lo = (int)(60.0 * n / SR), hi = (int)(10000.0 * n / SR);
    double lg = 0, ar = 0; int c = 0;
    for (int k = lo; k < hi; k++) { const double pw = std::norm(a[k]) + 1e-20; lg += std::log(pw); ar += pw; c++; }
    return std::exp(lg / c) / (ar / c);
}

// other notes sounding: the share of spectral energy (60 Hz..5 kHz) that lies off the harmonics of the detected
// note. A single note of any timbre puts nearly all its energy on its harmonics; a voice over a guitar chord leaves the
// guitar's partials in between, so the slice can't be moved as one note.
static double otherNotes(const float* x, int n, double f0) {
    std::vector<std::complex<double>> a(n);
    for (int i = 0; i < n; i++) a[i] = x[i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)));
    fftc(a);
    const double bin = SR / n;
    double off = 0, tot = 0;
    for (int k = (int)(60 / bin); k < (int)(5000 / bin); k++) {
        const double f = k * bin, pw = std::norm(a[k]);
        const double h = std::max(1.0, std::round(f / f0));
        const bool on = std::fabs(f - h * f0) <= std::max(1.5 * bin, TOL * h * f0);
        tot += pw; if (!on) off += pw;
    }
    return tot > 1e-12 ? off / tot : 0;
}

// a slice: skip the first 25 ms (the attack), then up to 5 windows of 2048 spread over the next 400 ms
static Pitch detect(const float* x, long n) {
    Pitch p;
    const int W = 2048;
    const long skip = (long)(0.025 * SR);
    if (n < skip + W) return p;
    const long span = std::min<long>(n - skip - W, (long)(0.4 * SR));
    std::vector<double> mids, dips, lows, flats, others;
    for (int k = 0; k < 5; k++) {
        const long at = skip + (span > 0 ? span * k / 4 : 0);
        double e = 0; for (int i = 0; i < W; i++) e += x[at + i] * x[at + i];
        if (e / W < 1e-7) continue;   // silent: the note has ended
        double dip; const double f = yin(x + at, W, dip);
        if (f <= 0) continue;
        mids.push_back(69 + 12 * std::log2(f / 440)); dips.push_back(dip); lows.push_back(lowShare(x + at, W, f)); flats.push_back(flatness(x + at, W));
    }
    if (mids.empty()) return p;   // (silent: no pitch)
    std::vector<double> s = mids; std::sort(s.begin(), s.end());
    p.midi = s[s.size() / 2];
    int agree = 0; for (double m : mids) if (std::fabs(m - p.midi) < 0.5) agree++;
    double md = 0; for (double d : dips) md += d; md /= dips.size();
    p.conf = (1 - std::min(1.0, md / 0.3)) * agree / (double)mids.size();
    double ml = 0; for (double l : lows) ml += l; ml /= lows.size();
    if (ml < 0.2) p.conf *= ml / 0.2;
    // the other-notes check needs fine frequency steps for low notes (harmonics of A#1 are 58 Hz apart): one long
    // window after the attack, the longest power of two that fits (4096..8192, 93..186 ms); shorter slices use 2048
    int LW = 2048; while (LW < 8192 && skip + 2 * LW <= n) LW *= 2;
    others.push_back(otherNotes(x + skip, LW, 440 * std::pow(2, (p.midi - 69) / 12)));
    double mo = 0; for (double v : others) mo += v; mo /= others.size();
    p.other = mo;
    p.sure = p.conf > 0.5 && agree >= std::max<int>(2, (int)mids.size() * 3 / 4) && mo < OTHER_MAX;
    // three states: sure (one clear note); unsure (periodic but not one note: chords, mixes); no pitch (noise, hats)
    p.dip = md;
    double mf = 0; for (double v : flats) mf += v; mf /= flats.size();
    p.dip = mf;
    p.cls = p.sure ? 2 : mf < 0.1 ? 1 : 0;
    return p;
}

// ---- generated material ----
static std::mt19937 rng(5);
static double urand(double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); }
static double hz(double midi) { return 440 * std::pow(2, (midi - 69) / 12); }
static std::vector<float> tone(const std::vector<double>& midis, int kind, double len = 0.6) {
    std::vector<float> x((size_t)(len * SR), 0.f);
    std::vector<double> ph(midis.size(), 0);
    double ks_state = 0; std::vector<float> ks;
    if (kind == 2) { ks.resize((size_t)(SR / hz(midis[0]))); for (auto& v : ks) v = (float)urand(-1, 1); }
    for (size_t i = 0; i < x.size(); i++) {
        const double t = i / SR, env = std::exp(-t * 3) * std::min(1.0, t / 0.004);
        double s = 0;
        if (kind == 2) {   // Karplus-Strong pluck
            const size_t L = ks.size(), j = i % L; const double nv = 0.5 * (ks[j] + ks[(j + 1) % L]) * 0.996;
            s = ks[j]; ks[j] = (float)nv; (void)ks_state;
        } else {
            for (size_t m = 0; m < midis.size(); m++) {
                double f = hz(midis[m]);
                if (kind == 3) f *= std::pow(2, 0.25 / 12 * std::sin(2 * M_PI * 5.5 * t));   // vibrato ±25 cents
                ph[m] += f / SR;
                if (kind == 1) s += std::sin(2 * M_PI * ph[m]);
                else for (int h = 1; h <= 10; h++) s += std::sin(2 * M_PI * ph[m] * h) / h;   // saw-ish
            }
            s /= midis.size();
        }
        x[i] = (float)(0.4 * s * env);
    }
    return x;
}
static std::vector<float> drum(int kind) {
    std::vector<float> x((size_t)(0.4 * SR), 0.f); double ph = 0, lp = 0;
    for (size_t i = 0; i < x.size(); i++) {
        const double t = i / SR, nz = urand(-1, 1);
        double s = 0;
        if (kind == 0) { ph += (50 + 110 * std::exp(-t * 30)) / SR; s = std::sin(2 * M_PI * ph) * std::exp(-t * 6); }   // kick
        else if (kind == 1) { lp += 0.3 * (nz - lp); s = (0.6 * lp + 0.4 * std::sin(2 * M_PI * 190 * t)) * std::exp(-t * 18); }   // snare
        else if (kind == 2) { s = (nz - lp) * std::exp(-t * 40); lp += 0.5 * (nz - lp); }   // hat
        else s = nz * 0.5;   // noise
        x[i] = (float)(0.5 * s);
    }
    return x;
}

// ---- optional wav files ----
static bool readWav(const char* path, std::vector<float>& out, double& sr) {
    FILE* f = std::fopen(path, "rb"); if (!f) return false;
    std::vector<unsigned char> b; unsigned char buf[65536]; size_t r;
    while ((r = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + r);
    std::fclose(f);
    if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) return false;
    int fmt = 0, ch = 0, bits = 0; size_t p = 12;
    while (p + 8 <= b.size()) {
        uint32_t len; std::memcpy(&len, &b[p + 4], 4);
        if (!std::memcmp(&b[p], "fmt ", 4)) { uint16_t v; std::memcpy(&v, &b[p + 8], 2); fmt = v; std::memcpy(&v, &b[p + 10], 2); ch = v;
            uint32_t s; std::memcpy(&s, &b[p + 12], 4); sr = s; std::memcpy(&v, &b[p + 22], 2); bits = v; if (fmt == 0xFFFE) fmt = bits == 32 ? 3 : 1; }
        if (!std::memcmp(&b[p], "data", 4) && ch > 0) {
            const int bpf = bits / 8 * ch; const size_t nfr = std::min<size_t>(len, b.size() - p - 8) / bpf;
            out.assign(nfr, 0.f);
            for (size_t i = 0; i < nfr; i++) { double s = 0;
                for (int c = 0; c < ch; c++) { const unsigned char* q = &b[p + 8 + i * bpf + c * bits / 8];
                    if (fmt == 3 && bits == 32) { float v; std::memcpy(&v, q, 4); s += v; }
                    else if (bits == 16) { int16_t v; std::memcpy(&v, q, 2); s += v / 32768.0; }
                    else if (bits == 24) { int32_t v = (q[0] << 8) | (q[1] << 16) | (q[2] << 24); s += (v >> 8) / 8388608.0; } }
                out[i] = (float)(s / ch); }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}

int main(int argc, char** argv) {
    if (getenv("OTHER_MAX")) OTHER_MAX = std::atof(getenv("OTHER_MAX"));
    if (getenv("TOL")) TOL = std::atof(getenv("TOL"));
    if (argc > 3 && !std::strcmp(argv[1], "--slice")) {
        std::vector<float> x; double sr = SR;
        if (!readWav(argv[3], x, sr)) { std::printf("can't read %s\n", argv[3]); return 1; }
        wnd::Analysis an; an.mono = x; an.sr = sr; an.findAttacks();
        std::vector<long> st = an.slice(std::atoi(argv[2]), 0.25, 0.1 * sr);
        st.push_back((long)x.size());
        for (size_t k = 0; k + 1 < st.size(); k++) {
            const Pitch p = detect(&x[st[k]], st[k + 1] - st[k]);
            std::printf("%ld %ld %d %.3f %.3f %.3f\n", st[k], st[k + 1], p.cls, p.midi, p.conf, p.other);
        }
        return 0;
    }
    if (argc > 1) {
        for (int a = 1; a < argc; a++) {
            std::vector<float> x; double sr = SR;
            if (!readWav(argv[a], x, sr)) { std::printf("%s: can't read\n", argv[a]); continue; }
            if (std::fabs(sr - SR) > 1) std::printf("(note: %s is %.0f Hz; this prototype assumes 44100)\n", argv[a], sr);
            std::printf("%s\n", argv[a]);
            const long step = (long)(0.25 * SR);
            for (long s = 0; s + step <= (long)x.size(); s += step) {
                const Pitch p = detect(&x[s], step);
                const int n = (int)std::lround(p.midi);
                if (p.midi > 0) std::printf("  %6.2f s  %-3s%d %+4.0f c  conf %.2f %s\n", s / SR, NOTE[((n % 12) + 12) % 12], n / 12 - 1,
                                            (p.midi - n) * 100, p.conf, p.sure ? "sure" : "-");
                else std::printf("  %6.2f s  (none)\n", s / SR);
            }
        }
        return 0;
    }
    struct Row { const char* name; int ok = 0, sure = 0, n = 0; } rows[] = {{"saw notes"}, {"sine notes"}, {"plucks"}, {"vibrato"},
        {"detuned ±40 c"}, {"chords (3-4 notes)"}, {"kick"}, {"snare"}, {"hat"}, {"noise"}};
    for (int k = 0; k < 40; k++) {
        const double m = std::floor(urand(33, 84));
        auto check = [&](Row& r, const std::vector<float>& x, double truth) {
            const Pitch p = detect(x.data(), (long)x.size()); r.n++;
            if (getenv("CONF")) std::printf("CONF %s %.3f %.3f %d\n", r.name, p.other, p.dip, p.cls);
            if (p.sure) r.sure++;
            if (p.sure && truth > 0 && std::fabs(p.midi - truth) < 0.5) r.ok++;
        };
        check(rows[0], tone({m}, 0), m);
        check(rows[1], tone({m}, 1), m);
        check(rows[2], tone({m}, 2), 69 + 12 * std::log2((SR / std::floor(SR / hz(m))) / 440));
        check(rows[3], tone({m}, 3), m);
        const double det = urand(-0.4, 0.4); check(rows[4], tone({m + det}, 0), m + det);
        const bool minor = k % 2, sev = k % 3 == 0;
        std::vector<double> ch = {m, m + (minor ? 3 : 4), m + 7}; if (sev) ch.push_back(m + 10);
        check(rows[5], tone(ch, 0), -1);
        check(rows[6], drum(0), -1); check(rows[7], drum(1), -1); check(rows[8], drum(2), -1); check(rows[9], drum(3), -1);
    }
    std::printf("%-20s %8s %8s\n", "material", "sure", "right");
    for (const Row& r : rows) std::printf("%-20s %5d/%-3d %5d/%-3d\n", r.name, r.sure, r.n, r.ok, r.n);
    std::printf("(single notes: \"right\" = sure and within 50 cents; chords/drums/noise: \"sure\" should stay low)\n");
}
