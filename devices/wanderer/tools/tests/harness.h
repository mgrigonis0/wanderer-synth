// Test harness: the real engine (player + model) with a fake host that "loads" synthetic audio files,
// runs slicing synchronously and keeps the saved state. Time advances in 64-sample blocks.
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../../source/engine/model.h"

namespace test {
using namespace wnd;

// Allocations during the audio thread's work (RULEBOOK: must be 0). engine_test.cpp replaces operator new and counts
// the ones made while g_inAudio is set; the Rig sets it around every process() call.
inline bool g_inAudio = false;
inline long g_audioAllocs = 0;

struct Audio { std::vector<float> data; int chans = 1; double sr = 44100; long frames() const { return (long)data.size() / chans; } };

// ---- synthetic files ------------------------------------------------------------------------------
inline uint32_t lcg(uint32_t& s) { s = s * 1664525u + 1013904223u; return s; }
inline double noise(uint32_t& s) { return (lcg(s) >> 8) / double(1 << 24) * 2 - 1; }

// a drum loop: kick / snare / hat pattern at `bpm`, `bars` bars; returns the true hit positions
inline Audio drumLoop(double bpm, int bars, std::vector<long>* truth, uint32_t seed = 7) {
    Audio a; a.sr = 44100; a.chans = 2;
    const double spb = 60.0 / bpm * a.sr;          // samples per beat
    const long n = (long)(spb * 4 * bars);
    a.data.assign((size_t)n * 2, 0.f);
    uint32_t s = seed;
    const char* pat = "K.h.S.h.K.hKS.hh";            // 16 sixteenths
    for (int b = 0; b < bars; b++)
        for (int i = 0; i < 16; i++) {
            char c = pat[i];
            if (c == '.') continue;
            const long st = (long)((b * 16 + i) * spb / 4);
            if (truth) truth->push_back(st);
            const double amp = c == 'K' ? 0.9 : (c == 'S' ? 0.7 : 0.35);
            for (long j = 0; j < (long)(0.25 * a.sr) && st + j < n; j++) {
                const double t = j / a.sr;
                double v;
                if (c == 'K') v = std::sin(2 * M_PI * (50 + 120 * std::exp(-t * 40)) * t) * std::exp(-t * 12);
                else if (c == 'S') v = (0.6 * noise(s) + 0.4 * std::sin(2 * M_PI * 190 * t)) * std::exp(-t * 18);
                else v = noise(s) * std::exp(-t * 60);
                a.data[(size_t)(st + j) * 2] += (float)(v * amp);
                a.data[(size_t)(st + j) * 2 + 1] += (float)(v * amp * 0.95);
            }
        }
    return a;
}

// legato notes (a sine-ish tone that changes pitch without a loudness jump); returns note starts
inline Audio legato(double noteSec, int notes, std::vector<long>* truth) {
    Audio a; a.sr = 44100; a.chans = 1;
    const long per = (long)(noteSec * a.sr), n = per * notes;
    a.data.assign((size_t)n, 0.f);
    static const int semis[] = {0, 3, 7, 5, 10, 8, 12, 7, 3, 5, 0, -2, 2, 9, 4, 11};
    double phs = 0;
    for (int k = 0; k < notes; k++) {
        if (truth) truth->push_back(k * per);
        const double f = 220 * std::pow(2.0, semis[k % 16] / 12.0);
        for (long j = 0; j < per; j++) {
            phs += 2 * M_PI * f / a.sr;
            const double v = 0.5 * std::sin(phs) + 0.2 * std::sin(2 * phs) + 0.1 * std::sin(3 * phs);
            a.data[(size_t)(k * per + j)] = (float)(v * 0.6);
        }
    }
    return a;
}

inline Audio sine(double f, double sec, double amp = 0.5) {
    Audio a; a.sr = 44100; a.chans = 1;
    const long n = (long)(sec * a.sr);
    a.data.resize((size_t)n);
    for (long i = 0; i < n; i++) a.data[(size_t)i] = (float)(amp * std::sin(2 * M_PI * f * i / a.sr));
    return a;
}

// ---- the fake host --------------------------------------------------------------------------------
struct Rig;
struct TestHost : Host {
    Rig* rig = nullptr;
    std::vector<Out> outs;
    std::vector<double> set[NSTORE];       // what Live keeps in each hidden store ([pattr], blob)
    int saves = 0, storeWrites[NSTORE] = {};
    bool answers = true;                   // the stores answer requests (off: Live restoring late)
    bool float32 = false;                  // Live keeps 32-bit numbers
    bool lastLoadNow = false;              // the last load was asked for at once (a name-only file, 13h)
    std::vector<std::string> logs;
    void answer(int k);
    void ui(const Out& o) override { outs.push_back(o); if (outs.size() > 20000) outs.erase(outs.begin(), outs.begin() + 10000); }
    void loadBuffer(int f, const std::string& path, bool now) override;
    void clearBuffer(int f) override;
    void analyze(int f, int gen, const SliceJob& job) override;
    void askRelink(int) override {}
    void requestState() override { if (answers) for (int k = 0; k < NSTORE; k++) answer(k); }
    void storeState(int k, const std::vector<double>& v) override;
    void log(const std::string& t) override { logs.push_back(t); }
    bool logged(const std::string& part) const { for (auto& l : logs) if (l.find(part) != std::string::npos) return true; return false; }
    bool fileExists(const std::string& path) override;
    std::map<int, std::string> holder;     // what each slot's hidden live.drop holds
    void keepFile(int f, const std::string& p) override { holder[f] = p; }
    void forgetFile(int f) override { holder.erase(f); }
    // keep a copy of a name-only file under ~/Music/Wanderer Samples (as the Max wrapper does)
    std::string persistFile(int f, const std::string& name) override;
};

struct Rig {
    std::unique_ptr<Player> pl{new Player()};
    TestHost host;
    std::unique_ptr<Model> m;
    std::map<std::string, Audio> disk;      // path -> audio
    Audio buf[NF];                          // what each slot's buffer holds
    double sr = 44100, bpm = 120;
    double phase = 0;                       // bar phase
    long sample = 0;
    double ms = 0;
    std::vector<float> L, R;                // everything rendered
    ~Rig() { m.reset(); pl->releaseAll(); }   // free what is in flight (keeps sanitizer runs clean)
    bool keep = true;
    std::vector<Report> seen;               // (copies of the R_PLAYED reports would be consumed by the model)

    // fresh = a new device (no set to load); otherwise call openSet()
    explicit Rig(bool fresh = true, const std::string& id = "012") {
        host.rig = this; m.reset(new Model(pl.get(), &host)); m->busId = id; if (fresh) m->noState();
    }

    // the device loads in a set that holds what `from`'s stores hold
    void openSet(const TestHost& from) {
        for (int k = 0; k < NSTORE; k++) host.set[k] = from.set[k];
        m->init(ms);
    }

    void msg(const std::string& sel, std::vector<double> nums = {}, std::string s = "") {
        std::vector<Model::Atom> a;
        for (double d : nums) { Model::Atom x; x.d = d; a.push_back(x); }
        if (!s.empty()) { Model::Atom x; x.num = false; x.s = s; a.push_back(x); }
        m->message(sel, a);
    }
    void play(bool on) { msg("playing", {on ? 1.0 : 0.0}); }
    void tempo(double b) { bpm = b; msg("tempo", {b}); }

    // run for `sec` seconds
    size_t played = 0;   // samples rendered so far (bar lines at multiples of a bar: the phase starts at 0)
    void run(double sec) {
        const int B = 64;
        const long n = (long)(sec * sr);
        std::vector<float> ph(B), l(B), r(B);
        for (long done = 0; done < n; done += B, played += B) {
            const double inc = bpm / 60.0 / 4.0 / sr;   // bars per sample
            for (int i = 0; i < B; i++) {
                ph[(size_t)i] = (float)phase;
                if (pl->g[G_PLAYING] > 0.5 || true) { phase += inc; if (phase >= 1) phase -= 1; }
            }
            for (int f = 0; f < NF; f++) {
                Source& s = pl->src[f];
                s = Source();
                if (buf[f].frames() > 1) { s.data = buf[f].data.data(); s.frames = buf[f].frames(); s.chans = buf[f].chans; s.sr = buf[f].sr; }
            }
            g_inAudio = true;
            pl->process(ph.data(), l.data(), r.data(), B, sr);
            g_inAudio = false;
            if (keep) { L.insert(L.end(), l.begin(), l.end()); R.insert(R.end(), r.begin(), r.end()); }
            sample += B;
            const double nms = sample / sr * 1000;
            if (nms - ms >= 15) { ms = nms; m->tick(ms); }
        }
    }
    void load(int slot, const std::string& path, const Audio& a) {
        disk[path] = a;
        m->select(slot);
        m->drop(path);
        run(0.2);
    }
};

inline void TestHost::loadBuffer(int f, const std::string& path, bool now) {
    lastLoadNow = now;
    auto it = rig->disk.find(path);
    if (it == rig->disk.end()) { rig->m->bufferLoaded(f, false, 0, 0); return; }
    rig->buf[f] = it->second;
    rig->m->bufferLoaded(f, true, it->second.frames(), it->second.sr);
}
inline void TestHost::clearBuffer(int f) { rig->buf[f] = Audio(); }
inline void TestHost::analyze(int f, int gen, const SliceJob& job) {
    const Audio& a = rig->buf[f];
    Analysis an;
    an.sr = a.sr;
    an.mono.resize((size_t)a.frames());
    for (long i = 0; i < a.frames(); i++) {
        double s = 0;
        for (int c = 0; c < a.chans; c++) s += a.data[(size_t)(i * a.chans + c)];
        an.mono[(size_t)i] = (float)(s / a.chans);
    }
    SliceResult r = runSliceJob(an, job);
    rig->m->analysisDone(f, gen, r);
}
inline std::string TestHost::persistFile(int f, const std::string& name) {
    const std::string p = "/home/Music/Wanderer Samples/" + name + ".wav";
    rig->disk[p] = rig->buf[f];
    return p;
}
// a pattr outputs its value when asked (bang) and whenever it is set; an empty one gives a bare 0
inline void TestHost::answer(int k) {
    std::vector<Model::Atom> a;
    if (set[k].empty()) { Model::Atom z; z.d = 0; a.push_back(z); }
    for (double v : set[k]) { Model::Atom x; x.d = float32 ? (double)(float)v : v; a.push_back(x); }
    rig->m->stateFrom(k, a);
}
inline void TestHost::storeState(int k, const std::vector<double>& v) {
    saves++; storeWrites[k]++;
    set[k] = v;
    if (float32) for (double& x : set[k]) x = (double)(float)x;
    answer(k);   // the echo
}
inline bool TestHost::fileExists(const std::string& path) { return path.find('/') == std::string::npos || rig->disk.count(path) > 0; }

// ---- measurements ------------------------------------------------------------------------------
// clicks: a jump in the second difference far above what the signal's own content allows
struct ClickStats { long count = 0; double worst = 0; long worstAt = -1; };
inline ClickStats findClicks(const std::vector<float>& x, double ratio = 0.02, double absFloor = 2e-3) {
    ClickStats cs;
    const size_t n = x.size();
    // the level around each sample: a running peak over the ~10 ms before it and the 10 ms after it (a sound that
    // fades in from silence is judged against the level it fades in to, not against the silence before it)
    std::vector<float> ahead(n, 0.f);
    double pa = 0;
    for (size_t i = n; i-- > 0;) { pa = std::max(pa * 0.9995, (double)std::fabs(x[i])); ahead[i] = (float)pa; }
    double pk = 0;
    for (size_t i = 2; i < n; i++) {
        pk = std::max(pk * 0.9995, (double)std::fabs(x[i]));
        const double d2 = std::fabs(x[i] - 2 * x[i - 1] + x[i - 2]);
        const double lim = std::max(absFloor, ratio * std::max(std::max(pk, (double)ahead[i]), 0.05));
        if (d2 > lim) {
            cs.count++;
            if (d2 / lim > cs.worst) { cs.worst = d2 / lim; cs.worstAt = (long)i; }
        }
    }
    return cs;
}

inline int expect(bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    return ok ? 0 : 1;
}

}  // namespace test
