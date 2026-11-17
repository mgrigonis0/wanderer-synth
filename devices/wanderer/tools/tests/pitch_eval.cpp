#include "../../source/engine/pitch.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <fstream>
#include <sstream>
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

static const double SR = 44100;
static std::mt19937 rng(5);
static double ur(double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); }
static double hz(double m) { return 440 * std::pow(2, (m - 69) / 12); }
// pitch_eval.cpp — the slice note detector (pitch.h) on generated material.
//   g++ -std=c++17 -O2 -o pitch_eval pitch_eval.cpp && ./pitch_eval [-v] [file.wav labels.txt]
// kind: 0 saw, 1 sine, 2 pluck(KS), 3 vibrato saw, 4 slide-in saw (from -2 st over 120 ms), 5 droop (decays 0.5 st flat),
// 6 bass-like (weak fundamental, h2 strong, slide in + droop), 7 two notes in sequence (60% / 40%)
static std::vector<float> tone(std::vector<double> ms, int kind, double len = 0.4) {
    std::vector<float> x((size_t)(len * SR), 0.f);
    std::vector<double> ph(ms.size(), 0);
    std::vector<float> ks;
    if (kind == 2) { ks.resize((size_t)(SR / hz(ms[0]))); for (auto& v : ks) v = (float)ur(-1, 1); }
    for (size_t i = 0; i < x.size(); i++) {
        const double t = i / SR, env = std::exp(-t * 4) * std::min(1.0, t / 0.004);
        double s = 0;
        if (kind == 2) { const size_t L = ks.size(), j = i % L; const float nv = 0.5f * (ks[j] + ks[(j + 1) % L]) * 0.996f; s = ks[j]; ks[j] = nv; }
        else for (size_t k = 0; k < ms.size(); k++) {
            double m = ms[k];
            if (kind == 3) m += 0.25 * std::sin(2 * M_PI * 5.5 * t);
            if (kind == 4 || kind == 6) m -= 2 * std::max(0.0, 1 - t / 0.12);
            if (kind == 5 || kind == 6) m -= 0.5 * t / len;
            if (kind == 7 && t > 0.6 * len) m += 3;
            ph[k] += hz(m) / SR;
            if (kind == 1) s += std::sin(2 * M_PI * ph[k]);
            else if (kind == 6) for (int h = 1; h <= 8; h++) s += std::sin(2 * M_PI * ph[k] * h) * (h == 1 ? 0.35 : h == 2 ? 1.0 : 0.7 / h);
            else for (int h = 1; h <= 10; h++) s += std::sin(2 * M_PI * ph[k] * h) / h;
        }
        if (kind != 2) s /= ms.size();
        x[i] = (float)(0.4 * s * env + 0.002 * ur(-1, 1));
    }
    return x;
}
static std::vector<float> drum(int kind) {
    std::vector<float> x((size_t)(0.35 * SR), 0.f); double ph = 0, lp = 0;
    for (size_t i = 0; i < x.size(); i++) {
        const double t = i / SR, nz = ur(-1, 1); double s = 0;
        if (kind == 0) { ph += (50 + 110 * std::exp(-t * 30)) / SR; s = std::sin(2 * M_PI * ph) * std::exp(-t * 6); }
        else if (kind == 1) { lp += 0.3 * (nz - lp); s = (0.6 * lp + 0.4 * std::sin(2 * M_PI * 190 * t)) * std::exp(-t * 18); }
        else if (kind == 2) { s = (nz - lp) * std::exp(-t * 40); lp += 0.5 * (nz - lp); }
        else s = nz * 0.5;
        x[i] = (float)(0.5 * s);
    }
    return x;
}
template <class F> static int run(F det, const char* name, bool verbose) {
    int ok = 0, tot = 0, wrongNote = 0, chordSure = 0, noiseSure = 0, missed = 0;
    auto check = [&](const std::vector<float>& x, int want, double midi, const std::string& what) {
        const wnd::SliceNote r = det(x.data(), (long)x.size(), SR);
        tot++;
        bool good;
        if (want == 3) { good = r.cls != 2 || std::fabs(r.midi - midi) < 0.6; if (!good) wrongNote++; }
        else if (want == 2) { good = r.cls == 2 && std::fabs(r.midi - midi) < 0.6; if (r.cls == 2 && !good) wrongNote++; if (r.cls != 2) missed++; }
        else { good = r.cls != 2; if (!good) (want == 1 ? chordSure : noiseSure)++; }
        if (good) ok++;
        if (verbose && !good) std::printf("  MISS %-28s want %d got %d %.2f\n", what.c_str(), want, r.cls, r.midi);
    };
    const char* kn[] = {"saw", "sine", "pluck", "vibrato", "slide-in", "droop", "bass", "two-notes"};
    for (int kind = 0; kind <= 6; kind++)
        for (double m = 28; m <= 84; m += 3) {
            if (kind == 6 && m > 55) continue;
            check(tone({m}, kind), 2, m, std::string(kn[kind]) + " " + std::to_string((int)m));
            check(tone({m}, kind, 0.15), (kind == 4 || kind == 6) ? 3 : 2, m, std::string(kn[kind]) + " short " + std::to_string((int)m));
        }
    for (double m = 33; m <= 60; m += 4) check(tone({m}, 7), 2, m, "two-notes " + std::to_string((int)m));   // dominant first note
    const std::vector<std::vector<double>> chords = {{60, 64, 67}, {57, 60, 64}, {48, 55, 64}, {62, 65, 69, 72}, {55, 59, 62},
        {40, 47, 52}, {60, 63, 67}, {64, 68, 71}, {50, 57}, {60, 67}, {45, 52, 57, 61}};
    for (auto& c : chords) for (int k : {0, 3}) check(tone(c, k), 1, 0, "chord " + std::to_string((int)c[0]) + (k ? " vib" : ""));

    // a melody note over a quieter chord (other notes sounding): not one clear note
    for (double m : {67.0, 72.0, 76.0}) for (double lvl : {0.5, 0.3}) {
        auto a = tone({m}, 0), b = tone({48, 52, 55}, 0);
        for (size_t i = 0; i < a.size(); i++) a[i] = (float)((a[i] + lvl * b[i]) / (1 + lvl));
        check(a, 1, 0, "melody " + std::to_string((int)m) + " over chord " + std::to_string(lvl));
    }
    for (int d = 0; d < 4; d++) for (int r = 0; r < 3; r++) check(drum(d), 0, 0, "drum " + std::to_string(d));
    std::printf("%s: generated %d / %d ok  (missed notes %d, wrong note %d, chord sure %d, noise sure %d)\n",
                name, ok, tot, missed, wrongNote, chordSure, noiseSure);
    // bars (11-17d: 283 / 295, missed 5, wrong 1, chord 6 = melody over a pad, noise 0)
    int f = 0;
    if (missed > 8) { std::printf("  FAIL: more than 8 clear notes missed\n"); f++; }
    if (wrongNote > 2) { std::printf("  FAIL: more than 2 wrong sure notes\n"); f++; }
    if (chordSure > 6) { std::printf("  FAIL: more than the 6 melody-over-pad cases sure\n"); f++; }
    if (noiseSure > 0) { std::printf("  FAIL: noise or drums sure\n"); f++; }
    std::printf(f ? "FAILED\n" : "all passed\n");
    return f;
}
int main(int argc, char** argv) {
    // pitch_eval [-v] [file.wav ref.txt]: the generated suite (fails under the bars below); with a file and its labels
    // ("<tag> <start> <end> <midi> <share>" per slice, e.g. from pYIN), how many slices are sure and right / wrong
    int a = 1; const bool v = argc > a && !std::strcmp(argv[a], "-v"); if (v) a++;
    const int fails = run(wnd::detectNote, "detectNote", v);
    if (argc > a + 1) {
        std::vector<float> x; double sr = 44100;
        if (!readWav(argv[a], x, sr)) { std::printf("can't read %s\n", argv[a]); return 1; }
        std::ifstream f(argv[a + 1]); std::string line; int n = 0, sure = 0, right = 0, wrong = 0;
        while (std::getline(f, line)) {
            std::istringstream is(line); std::string tag; long s, e2; int ref; double share;
            if (!(is >> tag >> s >> e2 >> ref >> share)) continue;
            const auto r = wnd::detectNote(&x[(size_t)s], e2 - s, sr);
            n++; if (r.cls == 2) { sure++; if (std::fabs(r.midi - ref) < 0.7) right++; else wrong++; }
            if (v) std::printf("%s %6.2fs %4ldms ref %2d (%.2f)  got %d %5.2f%s\n", tag.c_str(), s / sr, (e2 - s) * 1000 / (long)sr, ref, share, r.cls, r.midi,
                               r.cls == 2 && std::fabs(r.midi - ref) >= 0.7 ? "  <-- wrong" : "");
        }
        std::printf("%s: %d slices, sure %d (right %d, wrong %d)\n", argv[a], n, sure, right, wrong);
    }
    return fails;
}
