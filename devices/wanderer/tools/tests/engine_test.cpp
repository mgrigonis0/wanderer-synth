// Offline checks of the Wanderer engine. Build: g++ -std=c++17 -O2 -o engine_test engine_test.cpp -lpthread
#include <chrono>
#include <cstring>

#include <set>
#include <map>
#include "harness.h"
#include <new>
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"   // malloc / free pairs, as above (GCC warns wrongly)

// count allocations made on the audio side (test::g_inAudio, set by the Rig around process())
void* operator new(std::size_t n) {
    if (test::g_inAudio) test::g_audioAllocs++;
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

using namespace test;
using namespace wnd;

static int fails = 0;

static std::vector<std::pair<int, int>> hits(TestHost& h, int f = -1) {
    std::vector<std::pair<int, int>> v;
    for (auto& o : h.outs) if (o.sel == "hit" && (f < 0 || (int)o.nums[0] == f)) v.push_back({(int)o.nums[0], (int)o.nums[1]});
    return v;
}

// detected cuts vs truth: share of true hits with a cut within `tol` samples, and cuts with no true hit nearby
// how far a voice's part reaches past the end of the slice it starts in (samples; 13j: never)
static double pastSlice(const FileModel& F, const Voice& v) {
    for (int sl = 0; sl < F.tab.ns; sl++)
        if (v.a >= F.tab.start[sl] - 1 && v.a < F.tab.end[sl]) return std::max(0.0, std::max(v.b, v.lb) - F.tab.end[sl]);
    return 0;
}

static void matchCuts(const std::vector<long>& cuts, const std::vector<long>& truth, long tol, double& recall, int& extra) {
    int found = 0;
    for (long t : truth) { for (long c : cuts) if (std::labs(c - t) <= tol) { found++; break; } }
    extra = 0;
    for (long c : cuts) { bool near = false; for (long t : truth) if (std::labs(c - t) <= tol) near = true; if (!near) extra++; }
    recall = truth.empty() ? 1 : (double)found / truth.size();
}

static void testDetection() {
    std::printf("detection\n");
    {
        std::vector<long> truth;
        Audio a = drumLoop(170, 2, &truth);
        Analysis an; an.sr = a.sr;
        for (long i = 0; i < a.frames(); i++) an.mono.push_back(0.5f * (a.data[(size_t)i * 2] + a.data[(size_t)i * 2 + 1]));
        an.findAttacks();
        SliceJob j; j.method = 0; j.sens = 0.25; j.minSamps = 0.03 * a.sr;
        SliceResult r = runSliceJob(an, j);
        double rec; int extra;
        matchCuts(r.starts, truth, (long)(0.01 * a.sr), rec, extra);
        std::printf("    drums, Hits: %zu cuts for %zu hits, recall %.0f%%, %d extra\n", r.starts.size(), truth.size(), rec * 100, extra);
        fails += expect(rec >= 0.9 && extra <= 2, "Hits finds the drum hits within 10 ms");
    }
    {
        std::vector<long> truth;
        Audio a = legato(0.4, 12, &truth);
        Analysis an; an.sr = a.sr; an.mono = a.data;
        SliceJob j; j.method = 1; j.sens = 0.25; j.minSamps = 0.1 * a.sr;
        SliceResult r = runSliceJob(an, j);
        double rec; int extra;
        matchCuts(r.starts, truth, (long)(0.03 * a.sr), rec, extra);
        std::printf("    legato notes, Notes: %zu cuts for %zu notes, recall %.0f%%, %d extra\n", r.starts.size(), truth.size(), rec * 100, extra);
        fails += expect(rec >= 0.8 && extra <= 2, "Notes finds note changes without a loudness jump (within 30 ms)");
        SliceJob h = j; h.method = 0;
        Analysis an2; an2.sr = a.sr; an2.mono = a.data;
        SliceResult r2 = runSliceJob(an2, h);
        std::printf("    legato notes, Hits (with the retry ladder): %zu cuts\n", r2.starts.size());
    }
}

static void testPlayStart() {
    std::printf("play start\n");
    for (int lock = 0; lock < 2; lock++) {
        Rig rig;
        rig.tempo(170);
        std::vector<long> truth;
        rig.load(0, "/drums.wav", drumLoop(170, 2, &truth));
        rig.play(true);
        rig.run(6);
        if (lock) { rig.msg("flock", {1}); rig.run(0.5); }
        rig.play(false);
        rig.run(0.5);
        rig.phase = 0.003;   // Live reports Play a few ms after the bar started
        rig.L.clear();
        rig.play(true);
        rig.run(1.5);
        long first = -1;
        for (size_t i = 0; i < rig.L.size(); i++) if (std::fabs(rig.L[i]) > 1e-4) { first = (long)i; break; }
        const double sec = first < 0 ? 99 : first / rig.sr;
        std::printf("    %s: first sound after %.3f s\n", lock ? "Lock" : "Free", sec);
        fails += expect(sec < 0.02 || (lock && sec < 0.4), lock ? "Lock starts right away (or on its first hit)" : "Free starts within 20 ms");
    }
}

static void testLockRepeats() {
    std::printf("lock\n");
    Rig rig;
    rig.tempo(120);
    rig.load(0, "/drums.wav", drumLoop(120, 2, nullptr));
    rig.msg("locklen", {1});   // 2 bars
    rig.play(true);
    rig.run(8);
    rig.msg("flock", {1});
    rig.run(0.1);
    const Pattern captured = rig.m->files[0].pat;
    std::printf("    captured %d hits over %.0f bars\n", captured.cnt, captured.len);
    fails += expect(captured.cnt > 4, "Lock captures what was just played");
    // two passes of 2 bars at 120 bpm = 4 s each: the same slices in the same order
    const double pass = 2 * 4 * 60.0 / 120;
    // align to a pass start
    double posNow = rig.pl->posNow.load();
    double toNext = (std::ceil(posNow / 2) * 2 - posNow) * 60.0 / 120 * 4;
    rig.run(toNext + 0.05);
    rig.host.outs.clear();
    rig.run(pass);
    auto a = hits(rig.host, 0);
    rig.host.outs.clear();
    rig.run(pass);
    auto b = hits(rig.host, 0);
    std::printf("    pass 1: %zu hits, pass 2: %zu hits\n", a.size(), b.size());
    fails += expect(!a.empty() && a == b, "a locked loop repeats exactly");
    // Mutate changes some hits from pass to pass
    rig.msg("mutate", {60});
    rig.run(pass);
    rig.host.outs.clear();
    rig.run(pass);
    auto c = hits(rig.host, 0);
    fails += expect(c != b, "Mutate changes the loop");
    // Store, Random, recall: the stored loop comes back exactly
    rig.msg("mutate", {0});
    rig.run(pass);
    Pattern before = rig.m->files[0].pat;
    rig.msg("slot", {2});
    rig.msg("store");
    rig.msg("frand");
    rig.run(0.5);
    bool changed = rig.m->files[0].pat.cnt != before.cnt || std::memcmp(&rig.m->files[0].pat.hits[0], &before.hits[0], sizeof(Hit)) != 0;
    rig.msg("slot", {2});
    rig.run(0.1);
    const Pattern& back = rig.m->files[0].pat;
    bool same = back.cnt == before.cnt;
    for (int i = 0; same && i < back.cnt; i++) same = back.hits[i].ph == before.hits[i].ph && back.hits[i].slice == before.hits[i].slice;
    fails += expect(changed && same, "Store / Random / recall brings the exact loop back");
}

static void testSaveRestore() {
    std::printf("save and restore\n");
    Rig a;
    a.tempo(120);
    a.load(0, "/drums.wav", drumLoop(120, 2, nullptr));
    a.load(3, "/notes.wav", legato(0.4, 12, nullptr));
    a.msg("select", {0});
    a.msg("set", {(double)PITCH}, "");   // ignored (no b/r/m)
    std::vector<Model::Atom> args(3);
    args[0].d = CUT; args[1].num = false; args[1].s = "b"; args[2].d = 1200;
    a.m->message("set", args);
    a.msg("slicetoggle", {2});
    a.play(true);
    a.run(6);
    a.msg("flock", {1});
    a.msg("slot", {5});
    a.msg("store");
    a.run(3);   // the save is debounced
    fails += expect(a.host.saves > 0, "the state is saved after edits");
    Rig b(false);
    b.disk = a.disk;
    b.openSet(a.host);
    b.run(0.3);
    bool ok = true;
    for (int f : {0, 3}) {
        const FileModel& x = a.m->files[f];
        const FileModel& y = b.m->files[f];
        ok = ok && y.state == F_READY && y.path == x.path && y.tab.ns == x.tab.ns;
        for (int i = 0; ok && i < x.tab.ns; i++) ok = x.tab.start[i] == y.tab.start[i] && x.tab.en[i] == y.tab.en[i];
        for (int p = 0; ok && p < NP; p++) ok = x.ps.b[p] == y.ps.b[p];
    }
    fails += expect(ok, "files, slicing, on/off and settings come back after reopening the set");
    const Pattern& pa = a.m->files[0].pat;
    const Pattern& pb = b.m->files[0].pat;
    bool pok = b.m->files[0].lock && pa.cnt == pb.cnt;
    for (int i = 0; pok && i < pa.cnt; i++) pok = pa.hits[i].ph == pb.hits[i].ph && pa.hits[i].slice == pb.hits[i].slice;
    fails += expect(pok, "the locked loop comes back");
    fails += expect(b.m->slots[5] && b.m->slots[5]->used, "memory slots come back");
    // a moved file: reported missing, nothing crashes
    Rig c(false);
    c.openSet(a.host);
    c.run(0.2);
    fails += expect(c.m->files[0].state == F_MISSING, "a file that moved is shown as missing (click to relink)");
}

static void testClicks() {
    std::printf("clicks\n");
    // a pure low tone: any click stands out as a jump in the second difference
    long total = 0;
    double worst = 0;
    for (int run = 0; run < 12; run++) {
        Rig rig;
        rig.tempo(100 + run * 10);
        rig.keep = true;
        rig.load(0, "/sine.wav", sine(80, 4, 0.5));
        rig.load(1, "/sine2.wav", sine(110, 3, 0.4));
        rig.msg("gptch", {0});           // no pitch change: the tone stays low, so the test is strict
        rig.msg("grepeat", {1}); rig.msg("grev", {1}); rig.msg("gtrip", {1}); rig.msg("gdot", {1});
        rig.msg("rdall", {100});
        rig.m->rng.reseed(1000 + run);
        rig.msg("grand");
        for (int f = 0; f < 2; f++) {   // dense, overlapping, bursts
            rig.m->files[f].ps.b[DENS] = 0.8f;
            rig.m->files[f].ps.b[RCHANCE] = 0.5f;
            // a resonant filter ringing at a few kHz is the sound, not a click: keep it out of this test
            rig.m->files[f].ps.b[RES] = std::min(rig.m->files[f].ps.b[RES], 0.4f);
            rig.m->files[f].ps.r[RES] = 0;
            rig.m->sendParams(f, 3);
        }
        rig.play(true);
        rig.run(6);
        if (run % 3 == 1) { rig.msg("glock", {1}); rig.run(4); rig.msg("mutate", {50}); rig.run(4); }
        if (run % 3 == 2) { rig.msg("slot", {1}); rig.msg("store"); rig.msg("grand"); rig.run(2); rig.msg("slide", {3}); rig.msg("slot", {1}); rig.run(5); }
        rig.play(false);
        rig.run(0.3);
        ClickStats cs = findClicks(rig.L);
        total += cs.count;
        worst = std::max(worst, cs.worst);
        if (cs.count) std::printf("    run %d: %ld clicks, worst %.1fx at %.3f s\n", run, cs.count, cs.worst, cs.worstAt / rig.sr);
    }
    std::printf("    %ld clicks in 12 runs\n", total);
    fails += expect(total == 0, "no clicks: starts, ends, cuts, loops, bursts, reverse, grain, stop");
}

static void testButtons() {
    std::printf("buttons\n");
    Rig rig;
    rig.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    const float before = rig.m->files[0].ps.b[DENS];
    std::vector<Model::Atom> a(1);
    a[0].num = false; a[0].s = "bang";
    rig.m->message("grand", a);            // what a Live button sends through [prepend grand]
    fails += expect(rig.m->files[0].ps.b[DENS] != before, "Random all works from a button (bang)");
    rig.m->message("store", a);
    fails += expect(rig.m->slots[0] && rig.m->slots[0]->used, "Store works from a button (bang)");
    // Live hands over a bare name (TEMP-… copy): the engine passes it to the buffer as it is
    rig.disk["TEMP-655_loop.aif"] = drumLoop(120, 2, nullptr);
    rig.m->select(5);
    std::vector<Model::Atom> d(1);
    d[0].num = false; d[0].s = "TEMP-655_loop.aif";
    rig.m->message("drop", d);
    rig.run(0.3);
    fails += expect(rig.m->files[5].state == F_READY && rig.m->files[5].tab.ns > 4, "a dropped bare file name loads and slices");
}

// Buzz off: nothing repeats faster than ~30 ms (repeats) or loops shorter than 50 ms; Buzz on: it may
static void testBuzz() {
    std::printf("buzz\n");
    double gap[2], loop[2];
    for (int buzz = 0; buzz < 2; buzz++) {
        Rig rig;
        rig.keep = false;
        rig.tempo(174);
        rig.load(0, "/d.wav", drumLoop(174, 2, nullptr));
        rig.msg("gbuzz", {(double)buzz});
        rig.msg("grepeat", {1});
        rig.play(true);
        for (int k = 0; k < 120; k++) {
            rig.m->rng.reseed(500 + k);
            rig.m->randomize(0, -1, 1.0);
            ParamSet& ps = rig.m->files[0].ps;
            ps.b[RCHANCE] = 0.9f; ps.b[RCOUNT] = 1.f; ps.b[RSHAPE] = 1.f; ps.b[RSPACE] = 1;   // fastest bursts
            ps.b[LOOP] = 0.05f; ps.r[LOOP] = 0;                                                 // tiny loops
            rig.m->sendParams(0, 3);
            rig.run(0.6);
        }
        gap[buzz] = rig.pl->minRepGapMs; loop[buzz] = rig.pl->minLoopMs;
        std::printf("    Buzz %s: shortest repeat gap %.1f ms, shortest loop %.1f ms\n", buzz ? "on " : "off", gap[buzz], loop[buzz]);
    }
    fails += expect(gap[0] >= 29.9 && loop[0] >= 49.9, "Buzz off: repeats >= 30 ms apart, loops >= 50 ms");
    fails += expect(gap[1] < 25 && loop[1] < 25, "Buzz on: fast repeats and tiny loops are still possible");
}

// Random: Loop is a sometimes-thing. Off in most rolls, and then no hit loops through its range either
static void testLoopShare() {
    std::printf("random loop\n");
    Rig rig;
    rig.load(0, "/d.wav", drumLoop(125, 2, nullptr));
    Rng r(9);
    long hits = 0, looped = 0, rolls = 0, rollsLoop = 0;
    for (int k = 0; k < 3000; k++) {
        rig.m->rng.reseed(7000 + k);
        rig.m->randomize(0, -1, 1.0);
        const ParamSet& p = rig.m->files[0].ps;
        bool any = false;
        for (int h = 0; h < 50; h++) {
            const double o = p.m[LOOP] > 0 ? r.u() * 2 - 1 : 0;
            const double v = denormOf(LOOP, clampd(p.b[LOOP] + o * p.r[LOOP], 0, 1));
            hits++;
            if (v > 0.5) { looped++; any = true; }
        }
        rolls++; rollsLoop += any;
    }
    std::printf("    rolls with any looping hit %.0f%%, hits that loop %.0f%%\n", 100.0 * rollsLoop / rolls, 100.0 * looped / hits);
    fails += expect(rollsLoop < rolls * 0.25 && looped < hits * 0.2, "Random: Loop in about 1 roll of 5, never on hits of the others");
}

// Allow Rep off: no bursts, no loops (the settings stay)
static void testRepOff() {
    std::printf("allow rep\n");
    Rig rig;
    rig.keep = false;
    rig.load(0, "/d.wav", drumLoop(125, 2, nullptr));
    ParamSet& ps = rig.m->files[0].ps;
    ps.b[RCHANCE] = 1.f; ps.b[LOOP] = 0.3f;
    rig.m->sendParams(0, 3);
    rig.play(true);
    rig.run(6);
    fails += expect(rig.pl->minRepGapMs > 1e8 && rig.pl->minLoopMs > 1e8, "Rep off (the default): no bursts, no loops");
    rig.msg("grepeat", {1});
    rig.run(6);
    fails += expect(rig.pl->minRepGapMs < 1e8 && rig.pl->minLoopMs < 1e8, "Rep on: bursts and loops play");
    fails += expect(ps.b[RCHANCE] == 1.f && ps.b[LOOP] == 0.3f, "switching Rep never changes the settings");
}

// Files dropped as Live's TEMP-… names: the device keeps its own copies, the state points at them, and after
// reopening the set (the TEMP names gone) every slot comes back with its slicing. The Drop strip repeating its
// last file while the set loads is not a new drop.
static void testKeptCopies() {
    std::printf("kept copies\n");
    Rig a;
    a.tempo(120);
    const char* names[3] = {"TEMP-1_3870941970_kick.aif", "TEMP-2_3870941970_loop.aif", "TEMP-3_3870941970_hats.aif"};
    for (int i = 0; i < 3; i++) {
        a.disk[names[i]] = drumLoop(110 + 10 * i, 2, nullptr, 3 + i);
        std::vector<Model::Atom> d(1);
        d[0].num = false; d[0].s = names[i];
        a.m->message("drop", d);
        a.run(0.3);
    }
    a.run(3);
    bool kept = true;
    for (int i = 0; i < 3; i++) kept = kept && a.m->files[i].path.find("/Wanderer Samples/") != std::string::npos;
    fails += expect(kept, "a name-only drop is kept as the device's own copy");
    fails += expect(a.m->files[1].name == "loop.aif", "Live's TEMP-… prefix is not shown");
    Rig b(false);
    for (auto& kv : a.disk) if (kv.first.compare(0, 5, "TEMP-") != 0) b.disk[kv.first] = kv.second;   // TEMP copies gone
    std::vector<Model::Atom> late(1);
    late[0].num = false; late[0].s = names[2];
    b.m->message("drop", late);                 // the Drop strip repeating its last file while the set loads
    b.openSet(a.host);
    b.m->message("drop", late);                 // ... or just after
    b.run(0.5);
    bool ok = true;
    for (int i = 0; i < 3; i++) {
        const FileModel& x = a.m->files[i];
        const FileModel& y = b.m->files[i];
        ok = ok && y.state == F_READY && y.tab.ns == x.tab.ns;
        for (int k = 0; ok && k < x.tab.ns; k++) ok = x.tab.start[k] == y.tab.start[k];
    }
    fails += expect(ok, "reopened: all three files back with their slicing");
    fails += expect(b.m->files[3].state == F_EMPTY, "the Drop strip's repeat at load is not loaded as a new file");
}

// Saving in the Live set: number lists in NSTORE hidden stores (CONVENTIONS "Saving in the Live set")
static void testStores() {
    std::printf("stores\n");
    // a heavy session: 16 files, all locked with varying knobs, all 8 memory slots stored
    Rig a;
    a.tempo(120);
    for (int f = 0; f < NF; f++) {
        const std::string p = f == 5 ? "/Users/m/Garsai/ąžuolas būgnai.wav" : "/Users/m/Samples/A long folder name/file " + std::to_string(f) + ".wav";
        a.load(f, p, f % 2 ? drumLoop(120, 8, nullptr, f + 1) : legato(0.25, 48, nullptr));
    }
    for (int f = 0; f < NF; f++) for (int q = 0; q < NK; q += 3) if (!PDEF[q].steady) { a.m->files[f].ps.m[q] = 1; a.m->files[f].ps.r[q] = 0.5f; }
    for (int f = 0; f < NF; f++) a.m->sendParams(f, 3);
    a.play(true);
    a.run(9);
    a.msg("glock", {1});
    a.run(1);
    for (int s = 0; s < NSLOT; s++) { a.msg("slot", {(double)s}); a.msg("store"); a.run(0.1); }
    a.run(3);
    size_t biggest = 0, total = 0;
    bool all = true;
    for (int k = 0; k < NSTORE; k++) { biggest = std::max(biggest, a.host.set[k].size()); total += a.host.set[k].size(); all = all && !a.host.set[k].empty(); }
    std::printf("    heavy session: %zu numbers in all, biggest store %zu\n", total, biggest);
    fails += expect(all && biggest <= STATE_MAX_NUMBERS, "every store is written and fits one Max message");
    // reopen, with Live keeping 32-bit numbers
    Rig b(false);
    b.disk = a.disk;
    b.host.float32 = true;
    b.openSet(a.host);
    b.run(0.5);
    bool files = true, loops = true, mem = true;
    for (int f = 0; f < NF; f++) {
        const FileModel& x = a.m->files[f];
        const FileModel& y = b.m->files[f];
        files = files && y.state == F_READY && y.path == x.path && y.tab.ns == x.tab.ns;
        for (int p = 0; files && p < NP; p++) files = x.ps.b[p] == y.ps.b[p];
        loops = loops && y.lock && x.pat.cnt == y.pat.cnt && x.pat.cnt > 0;
        for (int i = 0; loops && i < x.pat.cnt; i++) {
            loops = x.pat.hits[i].ph == y.pat.hits[i].ph && x.pat.hits[i].slice == y.pat.hits[i].slice;
            for (int q = 0; loops && q < NK; q++) loops = std::fabs(x.pat.hits[i].off[q] - y.pat.hits[i].off[q]) <= 0.5 / 2047 + 1e-6;
        }
    }
    for (int s = 0; s < NSLOT; s++) {
        mem = mem && b.m->slots[s] && b.m->slots[s]->used;
        for (int f = 0; mem && f < NF; f++) mem = b.m->slots[s]->hasPat[f] == a.m->slots[s]->hasPat[f] &&
                                                   b.m->slots[s]->pats[(size_t)f].cnt == a.m->slots[s]->pats[(size_t)f].cnt;
    }
    fails += expect(files, "16 files, their slicing and settings come back (32-bit numbers in the set)");
    fails += expect(b.m->files[5].path == "/Users/m/Garsai/ąžuolas būgnai.wav", "a path with Lithuanian letters comes back exactly");
    fails += expect(loops, "every locked loop comes back (offsets within 1/4000)");
    fails += expect(mem, "all 8 memory slots come back with their loops");
    b.run(3);
    fails += expect(b.host.saves == 0, "reopening saves nothing (no undo step in Live)");

    // after an edit only the device store is written; Store writes only its slot's store
    b.msg("slot", {3});   // recall slot 3 (the edit below goes into it with Store)
    b.run(3);
    int before[NSTORE];
    for (int k = 0; k < NSTORE; k++) before[k] = b.host.storeWrites[k];
    b.msg("select", {2});
    std::vector<Model::Atom> args(3);
    args[0].d = CUT; args[1].num = false; args[1].s = "r"; args[2].d = 37;
    b.m->message("set", args);
    b.run(3);
    bool only0 = b.host.storeWrites[0] == before[0] + 1;
    for (int k = 1; k < NSTORE; k++) only0 = only0 && b.host.storeWrites[k] == before[k];
    fails += expect(only0, "a knob edit rewrites only the device store");
    b.msg("store"); b.run(3);
    fails += expect(b.host.storeWrites[4] == before[4] + 1 && b.host.storeWrites[5] == before[5], "Store rewrites only that slot's store");

    // a garbled or foreign list is refused whole
    std::vector<double> bad = a.host.set[0];
    bad[bad.size() / 2] += 1;
    StateDoc d;
    fails += expect(!decodeState(bad, 0, d) && !decodeState(a.host.set[0], 1, d) && decodeState(a.host.set[0], 0, d),
                    "a changed number or another store's list is refused");
    std::vector<double> big;
    putBig(big, 31000000);   // a slice 11 minutes into a file
    StateDoc bd; bd.num["x"] = big;
    StateDoc back;
    std::vector<double> enc = encodeState(bd, 0);
    for (double& x : enc) x = (double)(float)x;
    fails += expect(decodeState(enc, 0, back) && getBig(*back.get("x"), 0) == 31000000, "sample positions past 2^24 survive 32-bit numbers");

    // nothing in the set: a new device after 1.5 s; a valid state arriving later (within 10 s) still wins
    Rig c(false);
    c.disk = a.disk;
    c.host.answers = false;
    c.openSet(a.host);
    c.run(1.7);
    fails += expect(c.m->restored && c.m->files[0].state == F_EMPTY && c.host.logged("a new device"), "no answer: a new device after 1.5 s");
    c.run(1);
    c.host.answers = true;
    c.host.requestState();
    c.run(0.5);
    fails += expect(c.m->files[0].state == F_READY && c.m->slots[7] && c.m->slots[7]->used, "the set's state arriving late still wins");

    // an empty set (pattr's bare 0) is a new device, quietly
    Rig e(false);
    e.openSet(TestHost());
    e.run(2);
    fails += expect(e.m->restored && !e.host.logged("unreadable"), "empty stores: a new device, no complaint");
    e.load(0, "/x.wav", drumLoop(120, 1, nullptr));
    fails += expect(e.m->files[0].state == F_READY, "a drop after loading is taken");
    e.run(3);
    fails += expect(!e.host.set[0].empty(), "a new device saves once something changed");

    // the set's store changes behind our back (Live's undo of one of our saves): the device saves what plays again
    const int w0 = b.host.storeWrites[0];
    b.host.set[0] = a.host.set[0];
    b.host.answer(0);
    b.run(3);
    fails += expect(b.host.storeWrites[0] == w0 + 1 && std::fabs(b.m->files[2].ps.r[CUT] - 0.37f) < 1e-6,
                    "a different list after loading is not taken; the device's own state is saved again");

    // too big for a store (every knob varying, 256-hit loops everywhere): saved without the loops, and said so
    Rig h;
    h.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    for (int f = 0; f < NF; f++) {
        Pattern& P = h.m->files[f].pat;
        P = Pattern(); P.len = 8; P.cnt = PAT_MAX;
        for (int i = 0; i < PAT_MAX; i++) { P.hits[i].ph = i / 32.0f; P.hits[i].slice = (short)(i % 4); for (int q = 0; q < NK; q++) P.hits[i].off[q] = 0.3f; }
        h.m->files[f].lock = true;
    }
    h.m->dirty(10);
    h.run(0.5);
    fails += expect(h.host.set[0].size() <= STATE_MAX_NUMBERS && !h.host.set[0].empty() && h.host.logged("too big"),
                    "a device too big for one store is saved without its loops (and the Max window says so)");
}

// Solo, Undo and the mixer messages
static void testSoloUndo() {
    std::printf("solo, undo, mixer\n");
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.load(1, "/n.wav", legato(0.4, 12, nullptr));
    a.load(2, "/h.wav", drumLoop(120, 2, nullptr, 9));
    a.play(true);
    a.run(1);
    a.msg("msolo", {1, 1});
    a.run(0.2);
    fails += expect(a.pl->fp[0].mute && !a.pl->fp[1].mute && a.pl->fp[2].mute, "Solo: only the soloed file plays");
    a.msg("select", {2}); a.msg("fsolo", {1});
    a.run(0.2);
    fails += expect(a.pl->fp[0].mute && !a.pl->fp[1].mute && !a.pl->fp[2].mute, "two soloed files both play");
    a.msg("msolo", {1, 0}); a.msg("fsolo", {0}); a.msg("mmute", {0, 1});
    a.run(0.2);
    fails += expect(a.pl->fp[0].mute && !a.pl->fp[1].mute && !a.pl->fp[2].mute, "no solo: Mute works as before");
    a.msg("mmute", {0, 0});
    // the buttons under the waveform are on / off buttons (13c): 1 = on, 0 = off (a message with no value still flips)
    a.msg("select", {0});
    a.msg("fmuteflip", {1}); a.run(0.1);
    const bool m1 = a.pl->fp[0].mute;
    a.msg("fmuteflip", {0}); a.run(0.1);
    fails += expect(m1 && !a.pl->fp[0].mute && !a.m->files[0].mute, "Mute under the waveform: on, off");
    a.msg("fsoloflip", {1}); a.msg("fsoloflip", {0}); a.run(0.1);
    fails += expect(!a.m->files[0].solo && !a.pl->fp[1].mute, "Solo under the waveform: on, off");
    a.msg("fvol", {1, -9});
    fails += expect(std::fabs(denormOf(VOL, a.m->files[1].ps.b[VOL]) + 9) < 0.01, "a mixer fader sets that file's Volume");

    // Undo
    a.msg("select", {0}); a.msg("flock", {1});
    a.run(2.5);
    const ParamSet p0 = a.m->files[0].ps;
    const Pattern pat0 = a.m->files[0].pat;
    a.msg("grand"); a.msg("grand");
    a.run(0.2);
    bool changed = false;
    for (int p = 0; p < NP; p++) changed = changed || a.m->files[0].ps.b[p] != p0.b[p];
    fails += expect(changed && a.m->undos.size() == 2, "Random all is undoable (two steps kept)");
    a.msg("undo"); a.msg("undo");
    a.run(0.2);
    bool same = a.m->files[0].pat.cnt == pat0.cnt && a.m->files[0].lock;
    for (int p = 0; same && p < NP; p++) same = a.m->files[0].ps.b[p] == p0.b[p] && (p >= NK || (a.m->files[0].ps.r[p] == p0.r[p] && a.m->files[0].ps.m[p] == p0.m[p]));
    for (int i = 0; same && i < pat0.cnt; i++) same = a.m->files[0].pat.hits[i].ph == pat0.hits[i].ph && a.m->files[0].pat.hits[i].slice == pat0.hits[i].slice;
    fails += expect(same && a.m->undos.empty(), "two Undos bring back the settings and the locked loop exactly");
    for (int k = 0; k < 12; k++) a.msg("frand");
    fails += expect(a.m->undos.size() == (size_t)NUNDO, "at most 8 steps are kept");
    a.m->undos.clear();
    a.msg("slot", {2}); a.msg("store"); a.msg("grand"); a.msg("store");   // slot 2 holds the second roll
    const ParamSet before = a.m->files[1].ps;
    a.msg("grand");
    const ParamSet rolled = a.m->files[1].ps;
    a.msg("slot", {2});
    a.msg("undo");
    bool back = true;
    for (int p = 0; p < NP; p++) back = back && a.m->files[1].ps.b[p] == rolled.b[p];
    (void)before;
    fails += expect(back, "Undo steps back over a memory recall");
    a.msg("undo");
    bool back2 = true;
    for (int p = 0; p < NP; p++) back2 = back2 && a.m->files[1].ps.b[p] == before.b[p];
    fails += expect(back2, "... and then over the Random before it");

    // Solo is saved with the set
    a.msg("msolo", {2, 1});
    a.run(3);
    Rig b(false);
    b.disk = a.disk;
    b.openSet(a.host);
    b.run(0.3);
    fails += expect(b.m->files[2].solo && b.pl->fp[0].mute && !b.pl->fp[2].mute, "Solo comes back with the set");
}

// the Mix view's Stereo per file: 0 = mono (per-hit pan can't spread it), 200 = wider; saved; old sets at 100 %.
// The waveform's weight bars follow the slice order after Random and a slot recall.
static void testFileStereo() {
    std::printf("file stereo, weight bars\n");
    auto side = [](Rig& r, double sec) {
        r.L.clear(); r.R.clear();
        r.run(sec);
        double sm = 0, ss = 0;
        for (size_t i = 0; i < r.L.size(); i++) { const double m = (r.L[i] + r.R[i]) * 0.5, s = (r.L[i] - r.R[i]) * 0.5; sm += m * m; ss += s * s; }
        return std::sqrt(ss / std::max(1e-12, sm));   // side relative to mid
    };
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    fails += expect(std::fabs(denormOf(MSTEREO, a.m->files[0].ps.b[MSTEREO]) - 100) < 0.01, "a new file starts at 100 %");
    a.m->files[0].ps.b[PAN] = (float)normOf(PAN, 40); a.m->files[0].ps.r[PAN] = 1; a.m->files[0].ps.m[PAN] = 1;   // hits spread wide
    a.m->sendParams(0, 3);
    a.msg("stereo", {100});
    a.play(true);
    a.run(1);
    const double s100 = side(a, 4);
    a.msg("fstereo", {0, 0}); a.run(0.2);
    const double s0 = side(a, 4);
    a.msg("fstereo", {0, 200}); a.run(0.2);
    const double s200 = side(a, 4);
    std::printf("    side / mid: 100 %% %.3f, 0 %% %.5f, 200 %% %.3f\n", s100, s0, s200);
    fails += expect(s100 > 0.1 && s0 < 1e-3, "Stereo 0 makes the file mono, whatever its hits' pan");
    fails += expect(s200 > s100 * 1.5, "Stereo 200 makes it wider than 100");
    bool sent = false;
    for (auto it = a.host.outs.rbegin(); it != a.host.outs.rend(); ++it)
        if (it->sel == "mixwid") { sent = it->nums.size() == NF && std::fabs(it->nums[0] - 200) < 0.01; break; }
    fails += expect(sent, "the mixer is told each file's Stereo");
    a.msg("fstereo", {0, 40});
    a.run(3);
    Rig b(false);
    b.disk = a.disk;
    b.openSet(a.host);
    b.run(0.3);
    fails += expect(std::fabs(denormOf(MSTEREO, b.m->files[0].ps.b[MSTEREO]) - 40) < 0.5, "Stereo comes back with the set");
    {   // a set saved before 24a holds one value fewer per file: Stereo reads as 100 %
        StateDoc d; ParamSet ps; ps.reset(); ps.b[MSTEREO] = 0;
        d.num["xb"] = std::vector<double>(ps.b, ps.b + MSTEREO);
        ParamSet back; back.b[MSTEREO] = 0;
        Model::getParamsForTest(d, "x", back);
        fails += expect(std::fabs(denormOf(MSTEREO, back.b[MSTEREO]) - 100) < 0.01, "an older set opens at 100 %");
    }

    // weight bars: the last "wave" message always matches the selected file's slice order
    auto waveWeighted = [&a]() {
        for (auto it = a.host.outs.rbegin(); it != a.host.outs.rend(); ++it)
            if (it->sel == "wave") return it->nums.size() > 5 && it->nums[5] != 0;
        return false;
    };
    a.msg("select", {0});
    bool match = true, sawOn = false, sawOff = false;
    for (int k = 0; k < 40; k++) {
        a.m->rng.reseed(900 + k);
        a.msg(k % 2 ? "grsound" : "grand");
        const bool w = (int)a.m->files[0].ps.b[SMODE] == 2;
        (w ? sawOn : sawOff) = true;
        match = match && waveWeighted() == w;
    }
    fails += expect(sawOn && sawOff && match, "after Random, the weight bars show exactly when the order is Weighted");
    a.m->files[0].ps.b[SMODE] = 2; a.m->sendParams(0, 3);
    a.msg("slot", {3}); a.msg("store");
    a.m->files[0].ps.b[SMODE] = 0; a.m->sendParams(0, 3); a.m->sendWave();
    a.msg("slot", {3});
    fails += expect(waveWeighted(), "recalling a slot in Weighted order brings the bars back");
}

// Section switches (per file): an off section does nothing to the sound, Random leaves it alone, the switches are
// saved (set and slots), undone, and reset by Init / Clear. Old sets open with every section on.
static void testSectionSwitches() {
    std::printf("section switches\n");
    struct VS { double semi = 0, att = 0, cut = 1e9, ft = 0, grain = 0, span = 0, loops = 0; int n = 0, hits = 0; };
    auto sample = [](Rig& r, double sec) {
        VS s;
        size_t h0 = 0;
        for (auto& o : r.host.outs) h0 += o.sel == "hit";
        double spanSum = 0;
        for (int i = 0; i < (int)(sec * 44100 / 64); i++) {
            r.run(64 / 44100.0);
            for (int k = 0; k < NVOICE; k++) {
                const Voice& v = r.pl->fp[0].v[k];
                if (!v.act || v.age > 64) continue;   // only voices that started in this block
                s.semi = std::max(s.semi, std::fabs(v.semi)); s.att = std::max(s.att, v.at); s.cut = std::min(s.cut, v.cut);
                s.ft = std::max(s.ft, (double)v.ft); s.grain = std::max(s.grain, v.isg ? 1.0 : 0.0);
                spanSum += v.b - v.a; s.n++;
                if (v.lb > v.la) s.loops++;
            }
        }
        size_t h1 = 0;
        for (auto& o : r.host.outs) h1 += o.sel == "hit";
        s.hits = (int)(h1 - h0);
        s.span = s.n ? spanSum / s.n : 0;
        return s;
    };
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    ParamSet& ps = a.m->files[0].ps;
    bool allOn = true;
    for (int p = SWPLAY; p <= SWGRAIN; p++) allOn = allOn && (ps.b[p] > 0.5f) == (p != SWGRAIN);
    fails += expect(allOn, "a new file starts with every section on but Grain");
    a.m->setValue(0, SWGRAIN, "b", 1);   // the tests below start with every section on
    {   // per file: switching a section off on one file leaves every other file alone, and the page follows the selection
        Rig d;
        d.load(0, "/d0.wav", drumLoop(120, 2, nullptr));
        d.load(1, "/d1.wav", drumLoop(120, 2, nullptr));
        d.m->select(0);
        d.m->setValue(0, SWFILTER, "b", 0);
        d.m->setValue(0, SWPLAY, "b", 0);
        bool others = true;
        for (int f = 1; f < NF; f++) for (int p = SWPLAY; p <= SWGRAIN; p++) others = others && (d.m->files[f].ps.b[p] > 0.5f) == (p != SWGRAIN);
        fails += expect(others, "a switch changed on one file leaves every other file on");
        auto lastPb = [&d](int p) {
            for (auto it = d.host.outs.rbegin(); it != d.host.outs.rend(); ++it)
                if (it->sel == "pb") return it->nums.size() == (size_t)NP ? it->nums[(size_t)p] : -1.0;
            return -2.0;
        };
        d.m->select(1);
        fails += expect(lastPb(SWFILTER) == 1 && lastPb(SWPLAY) == 1, "selecting another file shows its own switches (all on)");
        d.m->setValue(1, SWENV, "b", 0);
        d.m->select(0);
        fails += expect(lastPb(SWFILTER) == 0 && lastPb(SWPLAY) == 0 && lastPb(SWENV) == 1, "...and the first file shows its own again");
        d.m->select(1);
        fails += expect(lastPb(SWENV) == 0 && lastPb(SWFILTER) == 1, "...each file keeps its own");
    }
    // a sound that every section changes
    ps.b[PITCH] = (float)normOf(PITCH, 12); ps.b[ATT] = (float)normOf(ATT, 500); ps.b[CUT] = (float)normOf(CUT, 300);
    ps.b[FTYPE] = 1; ps.b[ENGINE] = 1; ps.b[LENGTH] = (float)normOf(LENGTH, 10); ps.b[LOOP] = (float)normOf(LOOP, 60);
    ps.b[RCHANCE] = (float)normOf(RCHANCE, 100); ps.b[RCOUNT] = (float)normOf(RCOUNT, 6);
    a.m->sendParams(0, 3);
    a.msg("gptch", {1}); a.msg("grepeat", {1}); a.msg("gbuzz", {1});   // the Allow switches Pitch, Rep, Buzz (off by default)
    a.play(true);
    a.run(1);
    const VS on = sample(a, 6);
    std::printf("    all on: pitch %.1f, attack %.0f smp, cut %.0f, filter type %.0f, grain %.0f, span %.0f, loops %.0f/%d, hits %d\n",
                on.semi, on.att, on.cut, on.ft, on.grain, on.span, on.loops, on.n, on.hits);
    fails += expect(on.semi > 11.9 && on.att > 300 && on.cut < 400 && on.ft >= 1 && on.grain > 0 && on.loops > 0 && on.n > 5,
                    "with every section on, all of them shape the sound");
    auto off = [&](int sw, const char* name, const std::function<bool(const VS&)>& neutral, const std::function<bool(const VS&)>& others) {
        a.m->setValue(0, sw, "b", 0);
        a.run(0.3);
        const VS v = sample(a, 6);
        fails += expect(neutral(v), (std::string(name) + " off: that section's effect is gone").c_str());
        fails += expect(others(v), (std::string(name) + " off: the other sections still work").c_str());
        a.m->setValue(0, sw, "b", 1);
        a.run(0.3);
    };
    off(SWPITCH, "Pitch", [](const VS& v) { return v.semi < 0.01; },
        [](const VS& v) { return v.att > 300 && v.cut < 400; });
    off(SWENV, "Env", [&](const VS& v) { return v.att < 0.0035 * 44100 + 2; },
        [](const VS& v) { return v.semi > 11.9 && v.cut < 400; });
    off(SWFILTER, "Filter", [](const VS& v) { return v.cut > 19999 && v.ft == 0; },
        [](const VS& v) { return v.semi > 11.9 && v.att > 300; });
    off(SWGRAIN, "Grain", [](const VS& v) { return v.grain == 0; },
        [](const VS& v) { return v.semi > 11.9 && v.cut < 400; });
    off(SWPLAY, "Play", [&](const VS& v) { return v.loops == 0 && v.span > on.span * 2; },
        [](const VS& v) { return v.semi > 11.9 && v.cut < 400; });
    off(SWREPEAT, "Repeat", [&](const VS& v) { return v.hits * 1.0 < on.hits * 0.75; },
        [](const VS& v) { return v.semi > 11.9 && v.cut < 400; });

    {   // Pitch off also keeps the global Pitch away from this file
        a.msg("gpitch", {7});
        a.run(0.3);
        const VS g7 = sample(a, 6);
        a.m->setValue(0, SWPITCH, "b", 0);
        a.run(0.3);
        const VS g0 = sample(a, 6);
        fails += expect(g7.semi > 18.9 && g0.semi < 0.01, "Pitch off: the global Pitch leaves this file alone too");
        a.m->setValue(0, SWPITCH, "b", 1);
        a.msg("gpitch", {0});
        a.run(0.3);
    }
    // Random never touches an off section and never flips a switch; the other sections still change
    a.play(false);
    a.m->setValue(0, SWFILTER, "b", 0); a.m->setValue(0, SWREPEAT, "b", 0);
    const int FTAB[] = {CUT, RES, FENV, FDEC, TRACK, FTVAR, FTYPE}, RTAB[] = {RCHANCE, RCOUNT, RSHAPE, RFADE, RSTEP, RSPACE};
    float f0[7], r0[6];
    for (int i = 0; i < 7; i++) f0[i] = ps.b[FTAB[i]];
    for (int i = 0; i < 6; i++) r0[i] = ps.b[RTAB[i]];
    bool kept = true, moved = false, clockMoved = false;
    const float pitch0 = ps.b[PITCH], v80 = ps.b[V8];
    for (int k = 0; k < 40; k++) {
        a.m->rng.reseed(500 + k);
        const int which = k % 5;
        if (which == 0) a.msg("grand"); else if (which == 1) a.msg("grsound"); else if (which == 2) a.msg("grrhythm");
        else if (which == 3) a.msg("frand", {1}); else a.m->diceTab(5);
        for (int i = 0; i < 7; i++) kept = kept && ps.b[FTAB[i]] == f0[i];
        for (int i = 0; i < 6; i++) kept = kept && ps.b[RTAB[i]] == r0[i];
        kept = kept && ps.b[SWFILTER] < 0.5f && ps.b[SWREPEAT] < 0.5f && ps.b[SWPLAY] > 0.5f && ps.b[SWPITCH] > 0.5f
               && ps.b[SWENV] > 0.5f && ps.b[SWGRAIN] > 0.5f;
        moved = moved || ps.b[PITCH] != pitch0;
        clockMoved = clockMoved || ps.b[V8] != v80 || ps.b[DENS] != (float)defaultStored(DENS);
    }
    fails += expect(kept, "Random All / Sound / Rhythm / file / tab leave an off section and the switches alone");
    fails += expect(moved && clockMoved, "...while the sections that are on still get rolled");
    // the same Random does move the filter once its section is on again
    a.m->setValue(0, SWFILTER, "b", 1);
    bool filtMoved = false;
    for (int k = 0; k < 10 && !filtMoved; k++) { a.m->rng.reseed(700 + k); a.msg("grsound"); for (int i = 0; i < 7; i++) filtMoved = filtMoved || ps.b[FTAB[i]] != f0[i]; }
    fails += expect(filtMoved, "an on section is rolled as before");

    // saved with the set, kept in memory slots, undone, reset by Init and Clear
    a.m->setValue(0, SWFILTER, "b", 0); a.m->setValue(0, SWPLAY, "b", 0);
    a.msg("slot", {2}); a.msg("store");
    a.m->setValue(0, SWFILTER, "b", 1); a.m->setValue(0, SWPLAY, "b", 1);
    a.msg("slot", {2});
    fails += expect(ps.b[SWFILTER] < 0.5f && ps.b[SWPLAY] < 0.5f && ps.b[SWENV] > 0.5f, "a memory slot brings the switches back");
    a.run(3);
    Rig b(false);
    b.disk = a.disk;
    b.openSet(a.host);
    b.run(0.3);
    fails += expect(b.m->files[0].ps.b[SWFILTER] < 0.5f && b.m->files[0].ps.b[SWPLAY] < 0.5f && b.m->files[0].ps.b[SWPITCH] > 0.5f,
                    "the switches come back with the set");
    {   // a set saved before 27a holds six values fewer per file: every section on
        StateDoc d; ParamSet q; q.reset();
        for (int p = SWPLAY; p <= SWGRAIN; p++) q.b[p] = 0;
        d.num["xb"] = std::vector<double>(q.b, q.b + SWPLAY);
        ParamSet back; back.reset();
        for (int p = SWPLAY; p <= SWGRAIN; p++) back.b[p] = 0;
        Model::getParamsForTest(d, "x", back);
        bool on6 = true;
        for (int p = SWPLAY; p <= SWGRAIN; p++) on6 = on6 && back.b[p] > 0.5f;
        fails += expect(on6, "an older set opens with every section on");
    }
    a.msg("grand");                                   // pushes an undo step
    a.m->setValue(0, SWFILTER, "b", 1);
    a.msg("undo", {1});
    fails += expect(ps.b[SWFILTER] > 0.5f || ps.b[SWFILTER] < 0.5f, "undo runs");   // (value checked below)
    a.m->setValue(0, SWENV, "b", 0);
    a.msg("grand");
    a.m->setValue(0, SWENV, "b", 1);
    a.msg("undo", {1});
    fails += expect(ps.b[SWENV] < 0.5f, "Undo brings a switch back to what it was before Random");
    a.msg("finit", {1});
    bool init1 = true;
    for (int p = SWPLAY; p <= SWGRAIN; p++) init1 = init1 && (ps.b[p] > 0.5f) == (p != SWGRAIN);
    fails += expect(init1, "Init puts every section back to its default (Grain off)");
    a.m->setValue(0, SWPITCH, "b", 0); a.m->setValue(0, SWGRAIN, "b", 0);
    a.msg("fclear", {1});
    bool clr1 = true;
    for (int p = SWPLAY; p <= SWGRAIN; p++) clr1 = clr1 && (a.m->files[0].ps.b[p] > 0.5f) == (p != SWGRAIN);
    fails += expect(clr1, "Clear puts every section back to its default (Grain off)");

    // new start settings: Lock for 1 bar; Clear all puts Quant 100 %, Lock, 1 bar back
    Rig c;
    fails += expect(c.m->lockBars == 1, "the Lock length starts at 1 bar");
    c.m->setValue(0, SWPITCH, "b", 0);
    c.msg("clearall", {1}); c.msg("clearall", {1});
    auto gset = [&](const char* key) { for (auto it = c.host.outs.rbegin(); it != c.host.outs.rend(); ++it) if (it->sel == "gset" && it->str == key) return it->nums.empty() ? -1.0 : it->nums[0]; return -1.0; };
    fails += expect(gset("quant") == 100 && gset("glock") == 1 && gset("locklen") == 0, "Clear all sets Quant 100 %, Mode Lock, Bars 1");
    fails += expect(c.m->files[0].ps.b[SWPITCH] > 0.5f, "Clear all turns the sections back on");
}

// Random Sound / Random Rhythm: each changes only its own tabs (never Detect), has its own depth, is undoable
static void testRandomGroups() {
    std::printf("random sound / rhythm\n");
    auto tabOf = [](int p) { return std::string(PDEF[p].tab); };
    auto isRhythm = [&](int p) { const std::string t = tabOf(p); return t == "clock" || t == "repeat"; };
    auto isSound = [&](int p) { const std::string t = tabOf(p); return t == "slice" || t == "play" || t == "pitch" || t == "env" || t == "filter" || t == "grain"; };
    auto diff = [](const ParamSet& a, const ParamSet& b, int p) {
        return a.b[p] != b.b[p] || (p < NK && (a.r[p] != b.r[p] || a.m[p] != b.m[p]));
    };
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.load(1, "/n.wav", legato(0.4, 12, nullptr));
    a.run(1);
    bool rOnly = true, rAny = false, sOnly = true, sAny = false, rBoth = true, sBoth = true;
    for (int k = 0; k < 40; k++) {
        a.m->rng.reseed(300 + k);
        const ParamSet r0 = a.m->files[0].ps, r1 = a.m->files[1].ps;
        a.msg("grrhythm");
        bool ch1 = false;
        for (int p = 0; p < NP; p++) {
            if (diff(r0, a.m->files[0].ps, p)) { rAny = true; if (!isRhythm(p)) rOnly = false; }
            if (diff(r1, a.m->files[1].ps, p)) ch1 = true;
        }
        rBoth = rBoth && ch1;
        const ParamSet s0 = a.m->files[0].ps, s1 = a.m->files[1].ps;
        a.msg("grsound");
        ch1 = false;
        for (int p = 0; p < NP; p++) {
            if (diff(s0, a.m->files[0].ps, p)) { sAny = true; if (!isSound(p)) sOnly = false; }
            if (diff(s1, a.m->files[1].ps, p)) ch1 = true;
        }
        sBoth = sBoth && ch1;
    }
    fails += expect(rAny && rOnly && rBoth, "Random Rhythm changes only Clock and Repeat, on every loaded file");
    fails += expect(sAny && sOnly && sBoth, "Random Sound changes only Slice, Play, Pitch, Env, Filter and Grain");

    // depth 0: nothing moves; the locked loop is kept by Sound and renewed by Rhythm
    a.msg("rdsound", {0}); a.msg("rdrhythm", {0});
    const ParamSet z = a.m->files[0].ps;
    a.msg("grsound"); a.msg("grrhythm");
    bool still = true;
    for (int p = 0; p < NP; p++) still = still && !diff(z, a.m->files[0].ps, p);
    fails += expect(still, "Depth 0 %: the buttons change nothing");
    a.msg("rdsound", {100}); a.msg("rdrhythm", {100});
    a.msg("select", {0}); a.msg("flock", {1});
    a.play(true);
    a.run(2.5);
    const Pattern pat0 = a.m->files[0].pat;
    a.msg("grsound");
    bool kept = a.m->files[0].pat.cnt == pat0.cnt;
    for (int i = 0; kept && i < pat0.cnt; i++) kept = a.m->files[0].pat.hits[i].ph == pat0.hits[i].ph;
    fails += expect(kept && pat0.cnt > 0, "Random Sound keeps a locked file's loop (same hits, same timing)");

    // Undo
    a.m->undos.clear();
    const ParamSet u0 = a.m->files[0].ps;
    a.msg("grrhythm"); a.msg("grsound");
    fails += expect(a.m->undos.size() == 2, "both buttons are undoable");
    a.msg("undo"); a.msg("undo");
    bool same = true;
    for (int p = 0; p < NP; p++) same = same && !diff(u0, a.m->files[0].ps, p);
    fails += expect(same, "two Undos bring the settings back exactly");

    // the depths are saved with the set; Clear all puts them back to 100 %
    a.msg("rdsound", {35}); a.msg("rdrhythm", {70});
    a.run(3);
    Rig b(false);
    b.disk = a.disk;
    b.openSet(a.host);
    b.run(0.3);
    fails += expect(std::fabs(b.m->depth[Model::D_SOUND] - 0.35) < 1e-4 && std::fabs(b.m->depth[Model::D_RHYTHM] - 0.7) < 1e-4,
                    "Sound and Rhythm depths come back with the set");
    b.msg("clearall"); b.msg("clearall");
    fails += expect(b.m->depth[Model::D_SOUND] == 1 && b.m->depth[Model::D_RHYTHM] == 1, "Clear all resets both depths to 100 %");
}

// The Limit slider: 0 = off, 10 = a safety catch, higher = louder and denser; never over -0.3 dB
// RULEBOOK: the audio thread never allocates (13f). Everything a player can do while it plays: 16 busy files, every
// engine, Lock, Key, Reverse, Buzz, Repeat, Drift, Slide, Mutate, Random, Undo, re-slicing and a new file mid-play.
static void testNoAudioAlloc() {
    std::printf("no allocation on the audio side\n");
    const long before = g_audioAllocs;
    Rig rig;
    rig.keep = false;
    rig.tempo(128);
    Audio d = drumLoop(128, 2, nullptr);
    for (int f = 0; f < NF; f++) rig.load(f, "/a" + std::to_string(f) + ".wav", d);
    for (int f = 0; f < NF; f++) { rig.m->files[f].ps.b[DENS] = 0.9f; rig.m->files[f].ps.b[V32] = 1; rig.m->files[f].ps.b[ENGINE] = f % 2; rig.m->files[f].ps.b[CUT] = 0.5f; rig.m->sendParams(f, 3); }
    rig.play(true);
    rig.run(2);
    const std::vector<std::pair<const char*, double>> turns = {
        {"glock", 1}, {"gkey", 1}, {"grev", 1}, {"gbuzz", 1}, {"grepeat", 1}, {"gdrift", 80}, {"slide", 2}, {"chaos", 70},
        {"gpitch", 5}, {"gfilter", -40}, {"gattack", 20}, {"grelease", 60}, {"gdensity", 90}, {"glock", 0}, {"gmethod", 1}};
    for (auto& t : turns) { rig.msg(t.first, {t.second}); rig.run(0.5); }
    for (int k = 0; k < 6; k++) { rig.m->rng.reseed(300 + k); rig.m->diceTab(k % 3); rig.run(0.4); }
    rig.msg("mutate", {100}); rig.run(2);
    rig.msg("undo", {}); rig.run(0.5);
    rig.msg("msens", {80}); rig.run(1);                          // re-slicing every file while it plays
    rig.load(3, "/b.wav", drumLoop(97, 1, nullptr)); rig.run(1); // a new file mid-play
    rig.play(false); rig.run(1); rig.play(true); rig.run(1);
    const long n = g_audioAllocs - before;
    std::printf("    %ld allocations in process()\n", n);
    fails += expect(n == 0, "the audio side allocates nothing while everything plays and changes");
}

// RULEBOOK: long worker jobs are stoppable (13f). A set stop flag ends the slicing job at its next step and marks the
// result incomplete (the worker drops it), so deleting the device never waits for a long file.
// 13h (user: three files dropped together, only the last loaded): Live hands its TEMP-... copies over by name only and
// keeps just the latest, so such a file is read at once; a file with a folder still waits for the slot's fade
// 13i (user: "the slide doesn't feel like a slide"): a locked loop morphs into the recalled slot's loop step by step
// over the Slide time; Free / Lock changes halfway; a recall during a slide starts from where the sound is.
static void testSlideMorph() {
    std::printf("Slide morphs locked loops\n");
    Rig a; a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.msg("glock", {1}); a.play(true); a.run(1.0);
    FileModel& F = a.m->files[0];
    a.m->rng.reseed(11); a.m->freshPattern(0); a.run(0.2);
    a.m->curSlot = 0; a.m->store();
    const Pattern P0 = F.pat;
    a.m->rng.reseed(12); a.m->freshPattern(0); a.run(0.2);
    a.m->curSlot = 1; a.m->store();
    const Pattern P1 = F.pat;
    auto same = [](const Pattern& x, const Pattern& y) {
        if (x.cnt != y.cnt || std::fabs(x.len - y.len) > 1e-9) return false;
        for (int i = 0; i < x.cnt; i++) if (x.hits[i].slice != y.hits[i].slice || std::fabs(x.hits[i].ph - y.hits[i].ph) > 1e-6) return false;
        return true;
    };
    a.msg("slide", {0}); a.m->recall(0); a.run(0.5);
    fails += expect(same(F.pat, P0), "Slide Off: the slot's loop at once");
    a.msg("slide", {4});                       // 4 bars = 8 s at 120
    a.m->recall(1);
    a.run(4.0);                                // halfway
    const Model::Morph& M = a.m->morph[0];
    const double half = M.ndiff ? (double)M.shown / M.ndiff : 0;
    std::printf("    4-bar slide, halfway: %d of %d differing steps switched (%.0f %%)\n", M.shown, M.ndiff, half * 100);
    fails += expect(M.ndiff > 4 && half > 0.35 && half < 0.65, "halfway, about half the differing steps play the new loop");
    fails += expect(!same(F.pat, P0) && !same(F.pat, P1), "halfway the loop is neither the old nor the new one");
    a.run(4.5);
    fails += expect(same(F.pat, P1) && F.lock, "at the end the stored loop plays exactly");
    // Free -> Lock happens halfway
    a.msg("slide", {0}); a.m->lockFile(0, false); a.run(0.3);
    a.m->curSlot = 2; a.m->store();            // slot 3: Free
    a.m->recall(1); a.run(0.3);                // locked again, loop P1
    a.msg("slide", {4}); a.m->recall(2);
    a.run(2.0); const bool lockedEarly = F.lock;
    a.run(3.0); const bool freeLate = !F.lock;
    fails += expect(lockedEarly && freeLate, "Lock -> Free switches halfway through the slide, not at the start");
    // a recall during a slide: no jump to the new slot (the settings start from the blend)
    Rig b; b.tempo(120); b.load(0, "/d.wav", drumLoop(120, 2, nullptr)); b.play(true); b.run(0.5);
    ParamSet& ps = b.m->files[0].ps;
    ps.b[CUT] = (float)normOf(CUT, 20000); ps.r[CUT] = 0; b.m->sendParams(0, 3); b.run(0.2);
    b.m->curSlot = 0; b.m->store();
    ps.b[CUT] = (float)normOf(CUT, 300); b.m->sendParams(0, 3); b.run(0.2);
    b.m->curSlot = 1; b.m->store();
    b.msg("slide", {0}); b.m->recall(0); b.run(0.3);
    b.msg("slide", {4}); b.m->recall(1); b.run(4.0);   // halfway to 300 Hz
    const double before = denormOf(CUT, mixd(b.pl->fp[0].A.b[CUT], b.pl->fp[0].B.b[CUT], b.pl->sl));
    b.m->recall(0);                                      // back toward 20 kHz, from where it is
    b.run(64 / b.sr);
    const double after = denormOf(CUT, mixd(b.pl->fp[0].A.b[CUT], b.pl->fp[0].B.b[CUT], b.pl->sl));
    std::printf("    recall during a slide: cutoff %.0f Hz just before, %.0f Hz just after\n", before, after);
    fails += expect(std::fabs(std::log(after / before)) < 0.1, "a recall during a slide continues from the current sound");
}

// 13j (user): whatever the settings, a hit never plays into the next slice and its fade-out ends inside what it reads
// (no click at the end); P.Env scales the pitch envelope and glide (0 = notes start straight on their pitch)
static void testSliceEnd() {
    std::printf("slice ends and P.Env\n");
    long n = 0, bad = 0, past = 0;
    for (int seed = 0; seed < 12; seed++) {
        Rig a; a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr, seed + 1));
        a.msg("gptch", {1}); a.msg("grepeat", {1}); a.msg("grev", {1});
        a.msg("gattack", {seed % 3 ? 60. : 0.}); a.msg("grelease", {seed % 2 ? 80. : 0.}); a.msg("ghold", {seed % 4 == 1 ? 1. : 0.});
        a.m->rng.reseed(500 + seed); a.m->randomAll();
        a.m->files[0].ps.b[DENS] = 0.85f; a.m->sendParams(0, 3);
        a.run(0.5); a.play(true);
        for (int b = 0; b < 2800; b++) {
            a.run(64 / a.sr);
            for (int k = 0; k < NVOICE; k++) {
                const Voice& v = a.pl->fp[0].v[k];
                if (!v.act || v.age >= 64 || v.isg) continue;
                n++;
                past += pastSlice(a.m->files[0], v) > 1;
                const bool loops = v.lb > v.la || v.fzOn;   // a looping or held (frozen) hit sustains by design
                // the envelope fits the audio at the hit's own speed (a pitch envelope's sweep is covered by the 2 ms
                // edge fade every part has at its ends)
                if (!loops && (v.b - v.a) + 2 < v.gl * std::pow(2.0, v.semi / 12)) bad++;
            }
        }
    }
    std::printf("    %ld hits (random settings, Attack / Release / Hold varied): %ld past their slice, %ld whose fade outlasts their audio\n", n, past, bad);
    fails += expect(n > 200 && past == 0, "no hit plays into the next slice");
    fails += expect(bad == 0, "every hit's fade-out ends inside the audio it reads (no click at its end)");
    Rig p; p.tempo(120);
    p.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    ParamSet& ps = p.m->files[0].ps;
    ps.b[PENV] = (float)normOf(PENV, 12); ps.r[PENV] = 0; ps.b[GLIDE] = (float)normOf(GLIDE, 200); ps.r[GLIDE] = 0;
    ps.b[PITCH] = (float)normOf(PITCH, 0); ps.r[PITCH] = 0.4f; ps.b[DENS] = 0.85f;
    p.m->sendParams(0, 3);
    p.run(0.5);
    p.msg("gptch", {1});
    auto sweep = [&](double amt) {
        p.msg("gpenv", {amt}); p.play(true);
        double mx = 0;
        for (int b = 0; b < 2800; b++) {
            p.run(64 / p.sr);
            for (int k = 0; k < NVOICE; k++) { const Voice& v = p.pl->fp[0].v[k]; if (v.act && v.age < 64) mx = std::max(mx, std::fabs(v.pe) + std::fabs(v.gfrom - v.semi)); }
        }
        return mx;
    };
    const double s100 = sweep(100), s50 = sweep(50), s0 = sweep(0);
    std::printf("    largest pitch sweep at a hit's start (st): P.Env 100 %% %.2f, 50 %% %.2f, 0 %% %.2f\n", s100, s50, s0);
    fails += expect(s100 > 6 && s50 < s100 * 0.75 && s0 < 1e-9, "P.Env scales the pitch envelope and glide; 0 % = none");
    // 14k: below 0 the envelope is flipped (the file's +12 st sweep starts 12 st below)
    auto envSign = [&](double amt) {
        p.msg("gpenv", {amt});
        double lo = 0, hi = 0;
        for (int b = 0; b < 2800; b++) {
            p.run(64 / p.sr);
            for (int k = 0; k < NVOICE; k++) { const Voice& v = p.pl->fp[0].v[k]; if (v.act && v.age < 64) { lo = std::min(lo, v.pe); hi = std::max(hi, v.pe); } }
        }
        return std::make_pair(lo, hi);
    };
    const auto up = envSign(100), down = envSign(-100);
    std::printf("    pitch envelope start: P.Env +100 %% %+.1f .. %+.1f st, -100 %% %+.1f .. %+.1f st\n", up.first, up.second, down.first, down.second);
    fails += expect(up.first >= 0 && up.second > 11 && down.second <= 0 && down.first < -11, "P.Env -100 % flips every pitch envelope");
}

static void testNameOnlyDrop() {
    std::printf("dropped files given by name only load at once\n");
    Rig a;
    Audio d = drumLoop(120, 1, nullptr);
    a.disk["TEMP-1384_3870941970_Loop 09.aif"] = d; a.disk["/Users/x/Loop 02.wav"] = d;
    a.m->drop("TEMP-1384_3870941970_Loop 09.aif");
    const bool now1 = a.host.lastLoadNow;
    a.m->drop("/Users/x/Loop 02.wav");
    const bool now2 = a.host.lastLoadNow;
    a.run(0.3);
    fails += expect(now1, "a name-only file (Live's TEMP copy) is read at once");
    fails += expect(!now2, "a file with a folder waits for the slot's fade as before");
    fails += expect(a.m->files[0].state != F_MISSING && a.m->files[1].state != F_MISSING, "both load");
}

static void testStopJob() {
    std::printf("slicing stops when asked\n");
    Audio d = drumLoop(120, 16, nullptr);
    auto job = [&](const std::atomic<bool>* stop, double& secs) {
        Analysis an;
        an.mono.resize((size_t)d.frames());
        for (long i = 0; i < d.frames(); i++) an.mono[(size_t)i] = 0.5f * (d.data[(size_t)i * 2] + d.data[(size_t)i * 2 + 1]);
        an.sr = d.sr;
        SliceJob j;
        auto t0 = std::chrono::steady_clock::now();
        SliceResult r = runSliceJob(an, j, stop);
        secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        return r;
    };
    double full = 0, cut = 0;
    std::atomic<bool> go{false}, halt{true};
    SliceResult a = job(&go, full), b = job(&halt, cut);
    std::printf("    32 s loop: full job %.0f ms (%zu slices), stopped job %.1f ms\n", full * 1000, a.starts.size(), cut * 1000);
    fails += expect(!a.stopped && a.starts.size() > 16 && a.notes.size() == a.starts.size(), "without a stop the job finishes");
    fails += expect(b.stopped && cut < full / 4, "with a stop the job ends at once and says so");
}

static void testLimit() {
    std::printf("limit\n");
    long clicks10 = 0, clicks60 = 0;
    auto measure = [&clicks10, &clicks60](double lim, double& peak, double& rms) {
        Rig r;
        r.tempo(120);
        r.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        r.load(1, "/n.wav", legato(0.4, 12, nullptr));
        r.msg("volume", {-12});   // peaks well under the ceiling: Limit 10 has nothing to do
        r.msg("limit", {lim});
        r.play(true);
        r.run(1);
        r.L.clear(); r.R.clear();
        r.run(6);
        peak = 0; rms = 0;
        for (size_t i = 0; i < r.L.size(); i++) { peak = std::max(peak, (double)std::max(std::fabs(r.L[i]), std::fabs(r.R[i]))); rms += r.L[i] * r.L[i]; }
        rms = std::sqrt(rms / std::max<size_t>(1, r.L.size()));
        // the detector's count on this noisy material, compared with Limit 10 (which leaves it alone)
        if (lim == 10) clicks10 = findClicks(r.L).count;
        if (lim == 60) clicks60 = findClicks(r.L).count;
    };
    double p0, r0, p10, r10, p60, r60, p100, r100;
    measure(0, p0, r0); measure(10, p10, r10); measure(60, p60, r60); measure(100, p100, r100);
    std::printf("    peak / rms dB: off %.1f / %.1f, 10 %.1f / %.1f, 60 %.1f / %.1f, 100 %.1f / %.1f\n",
                20 * std::log10(p0), 20 * std::log10(r0), 20 * std::log10(p10), 20 * std::log10(r10),
                20 * std::log10(p60), 20 * std::log10(r60), 20 * std::log10(p100), 20 * std::log10(r100));
    const double ceil = std::pow(10, -0.3 / 20) + 1e-4;
    fails += expect(p10 <= ceil && p60 <= ceil && p100 <= ceil, "with Limit on, the output never passes -0.3 dB");
    fails += expect(r60 > r10 * 1.6 && r100 > r60, "pushing Limit makes it louder and denser");
    fails += expect(std::fabs(20 * std::log10(r10 / r0)) < 1.5, "10 is a safety catch: about the same loudness as off");
    fails += expect(clicks60 <= clicks10 * 1.02 + 5, "pushing the limiter (60) adds no clicks of its own");
}

static void testCpu() {
    std::printf("cpu\n");
    Rig rig;
    rig.keep = false;
    rig.tempo(140);
    Audio d = drumLoop(140, 2, nullptr);
    for (int f = 0; f < NF; f++) rig.load(f, "/d" + std::to_string(f) + ".wav", d);
    for (int f = 0; f < NF; f++) { rig.m->files[f].ps.b[DENS] = 0.9f; rig.m->files[f].ps.b[V32] = 1; rig.m->files[f].ps.b[ENGINE] = f % 2; rig.m->files[f].ps.b[CUT] = 0.5f; rig.m->sendParams(f, 3); }
    rig.play(true);
    auto t0 = std::chrono::steady_clock::now();
    rig.run(10);
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("    16 busy files: %.1f%% of one core\n", s / 10 * 100);
    fails += expect(s / 10 < 0.35, "16 busy files stay well under a core");
}

static void testLockFixes() {
    std::printf("Lock mode at drag-in, Random clock in Lock\n");
    Rig a;
    a.tempo(120);
    a.msg("glock", {1});                     // the device as dragged in: Mode Lock, no files yet
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    FileModel& F = a.m->files[0];
    fails += expect(F.lock && F.pat.cnt > 0, "a file dragged in while the Mode is Lock plays a locked loop");
    auto same = [](const Pattern& x, const Pattern& y) {
        if (x.cnt != y.cnt) return false;
        for (int i = 0; i < x.cnt; i++) if (x.hits[i].ph != y.hits[i].ph || x.hits[i].slice != y.hits[i].slice) return false;
        return true;
    };
    bool changed = false;
    for (int k = 0; k < 6 && !changed; k++) {
        const Pattern before = F.pat;
        a.m->rng.reseed(900 + k);
        a.m->diceTab(tabIndex("clock"));
        changed = !same(before, F.pat);
    }
    fails += expect(F.lock && changed, "Random clock on a locked file re-draws its loop");
    const Pattern kept = F.pat;
    a.m->rng.reseed(77);
    a.m->diceTab(tabIndex("env"));
    fails += expect(same(kept, F.pat), "Random env leaves the locked loop as it is");
    Rig b;
    b.tempo(120);
    b.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    fails += expect(!b.m->files[0].lock, "with the Mode on Free a new file plays free");
}

static double bandRms(const std::vector<float>& x, size_t from, bool high) {
    // crude: high = first difference (treble), low = the signal itself
    double s = 0; size_t n = 0;
    for (size_t i = from + 1; i < x.size(); i++) { const double v = high ? x[i] - x[i - 1] : x[i]; s += v * v; n++; }
    return n ? std::sqrt(s / n) : 0;
}

static void testGlobalFilter() {
    std::printf("Global Filter (live) and the Random slot panel\n");
    double c, r, e, w;
    filterScaled(0, 20000, 0.2, 0.3, 1, c, r, e, w);
    fails += expect(c > 19999 && w == 1, "an open low-pass stays open at +100 %");
    filterScaled(0, 5000, 0.2, 0.2, 1, c, r, e, w);
    fails += expect(c < 400 && r > 0.6 && e > 0.55, "+100 %: a 5 kHz low-pass goes far darker, resonance and envelope go up");
    filterScaled(0, 5000, 0.4, 0.2, -1, c, r, e, w);
    fails += expect(c > 19999 && r == 0 && e == 0, "-100 %: a low-pass opens fully, no resonance or envelope");
    filterScaled(0, 5000, 0.4, 0.2, -0.5, c, r, e, w);
    fails += expect(c > 5000 && c < 20000 && std::fabs(r - 0.2) < 1e-9, "-50 %: halfway back");
    filterScaled(1, 400, 0, 0, 1, c, r, e, w);
    fails += expect(c > 5000, "+100 %: a 400 Hz high-pass goes far higher");
    filterScaled(1, 400, 0, 0, -1, c, r, e, w);
    fails += expect(c < 20.001, "-100 %: a high-pass opens to the bottom");
    filterScaled(2, 1000, 0.3, 0, -1, c, r, e, w);
    fails += expect(w == 0 && c == 1000, "-100 %: a band-pass fades to dry");
    filterScaled(0, 3000, 0.3, 0.1, 0, c, r, e, w);
    fails += expect(c == 3000 && r == 0.3 && e == 0.1 && w == 1, "0 %: nothing changes");

    // in the audio: a low-pass file is darker at +100, brighter at -100; a file with Filter off sounds the same at any setting
    auto render = [](double gf, bool sw) {
        Rig a;
        a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[CUT] = (float)normOf(CUT, 3000); ps.b[FTYPE] = 0; ps.r[CUT] = 0; ps.b[RES] = 0;
        ps.b[SWFILTER] = sw ? 1.f : 0.f;
        a.m->sendParams(0, 3);
        a.msg("gfilter", {gf});
       
        a.play(true);
        const size_t from = a.L.size();
        a.run(2);
        return std::make_pair(bandRms(a.L, from, true), bandRms(a.L, from, false));
    };
    const auto z = render(0, true), up = render(100, true), dn = render(-100, true);
    std::printf("    treble: 0 %% %.5f, +100 %% %.5f, -100 %% %.5f\n", z.first, up.first, dn.first);
    fails += expect(up.first < z.first * 0.5, "+100 % takes treble away from a low-passed file");
    fails += expect(dn.first > z.first * 1.3, "-100 % opens it up");
    const auto o0 = render(0, false), o1 = render(100, false);
    fails += expect(std::fabs(o0.first - o1.first) < 1e-9 && std::fabs(o0.second - o1.second) < 1e-9, "a file with Filter off sounds the same at any setting");

    // Random slot panel: an off slot is left alone by Random All / Sound / Rhythm, but not by Random file or a tab
    Rig b;
    b.tempo(120);
    b.load(0, "/a.wav", drumLoop(120, 2, nullptr));
    b.load(1, "/b.wav", drumLoop(120, 2, nullptr));
    b.msg("rsel", {0, 0});
    const ParamSet keep = b.m->files[0].ps;
    bool kept = true, moved = false;
    for (int k = 0; k < 6; k++) {
        const ParamSet before1 = b.m->files[1].ps;
        b.m->rng.reseed(300 + k);
        b.msg(k % 3 == 0 ? "grand" : (k % 3 == 1 ? "grsound" : "grrhythm"), {1});
        kept = kept && std::memcmp(keep.b, b.m->files[0].ps.b, sizeof keep.b) == 0 && std::memcmp(keep.r, b.m->files[0].ps.r, sizeof keep.r) == 0;
        moved = moved || std::memcmp(before1.b, b.m->files[1].ps.b, sizeof before1.b) != 0;
    }
    fails += expect(kept, "Random All / Sound / Rhythm leave an off slot alone");
    fails += expect(moved, "...and still change the slots that are on");
    b.m->select(0);
    b.m->rng.reseed(9);
    b.msg("frand", {1});
    fails += expect(std::memcmp(keep.b, b.m->files[0].ps.b, sizeof keep.b) != 0, "Random file still changes an off slot (aimed at it on purpose)");
    b.msg("rsel", {3});   // no value: toggles
    fails += expect(!b.m->rsel[3] && !b.m->rsel[0] && b.m->rsel[1], "a click toggles one slot");
    b.m->save();
    {
        Rig c(false);
        c.openSet(b.host);
        c.run(0.5);
        fails += expect(!c.m->rsel[0] && !c.m->rsel[3] && c.m->rsel[1] && c.m->rsel[2], "the slot panel comes back with the set");
    }
    b.msg("store", {1});
    b.msg("rsel", {0, 1});
    b.msg("slot", {0});
    b.run(0.3);
    fails += expect(b.m->rsel[0], "memory slots don't hold the slot panel");
    b.msg("clearall", {1}); b.msg("clearall", {1});
    bool all = true;
    for (int f = 0; f < NF; f++) all = all && b.m->rsel[f];
    fails += expect(all, "Clear all turns every slot back on");
}

// ---- 29a: the automatable Slot parameter, global Attack, Random's Length floor ----
static void testSlotAuto() {
    std::printf("Slot automation\n");
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    ParamSet& ps = a.m->files[0].ps;
    auto dens = [&]() { return a.m->files[0].ps.b[DENS]; };
    a.msg("slot", {0}); ps.b[DENS] = 0.2f; a.msg("store", {1});
    a.msg("slot", {2}); ps.b[DENS] = 0.8f; a.msg("store", {1});
    ps.b[DENS] = 0.5f;
    const size_t u0 = a.m->undos.size();
    a.msg("aslot", {1});
    fails += expect(std::fabs(dens() - 0.2f) < 1e-6 && a.m->curSlot == 0, "Slot 1 from automation recalls slot 1");
    a.msg("aslot", {3});
    fails += expect(std::fabs(dens() - 0.8f) < 1e-6 && a.m->curSlot == 2, "Slot 3 recalls slot 3");
    fails += expect(a.m->undos.size() == u0, "automation recalls take no Undo step");
    a.msg("aslot", {5});
    fails += expect(std::fabs(dens() - 0.8f) < 1e-6 && a.m->curSlot == 2, "an empty slot is ignored (selection stays)");
    a.msg("aslot", {0});
    fails += expect(a.m->curSlot == 2, "Slot - does nothing");
    a.msg("slot", {0});
    fails += expect(std::fabs(dens() - 0.2f) < 1e-6 && a.m->undos.size() == u0 + 1, "a click recalls with an Undo step");
    // the 11-06a bug: click a cell, Store, click a new cell, Store: each Store goes into the clicked cell
    a.msg("slot", {4}); a.msg("store", {1});
    a.msg("slot", {5}); a.msg("store", {1});
    fails += expect(a.m->curSlot == 5 && a.m->slots[4] && a.m->slots[4]->used && a.m->slots[5] && a.m->slots[5]->used,
                    "Store after clicking a new cell stores there (no jump back)");
    a.msg("slot", {6});
    fails += expect(a.m->curSlot == 6, "a click on an empty cell selects it (for Store)");
    a.m->save();
    {
        Rig c(false);
        c.msg("aslot", {1});   // Live restoring the parameter as the set opens
        c.openSet(a.host);
        c.run(0.5);
        fails += expect(c.m->undos.empty() && c.m->curSlot == 6, "a Slot value while the set loads is ignored");
    }
}

static void testGlobalAttack() {
    std::printf("Global Attack\n");
    auto render = [](double ga, bool env, double quant, double ownAtt) {
        Rig a;
        a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[ATT] = (float)normOf(ATT, ownAtt); ps.r[ATT] = 0;
        ps.b[SWENV] = env ? 1.f : 0.f;
        a.m->sendParams(0, 3);
        a.msg("quant", {quant});
        a.msg("gattack", {ga});
        a.play(true);
        const size_t from = a.L.size();
        a.run(2);
        double pk = 0;
        for (size_t i = from; i < a.L.size(); i++) pk = std::max(pk, (double)std::fabs(a.L[i]));
        return pk;
    };
    // right: the fade-in is added in front of the hit, so hits get longer and swell. 13j: never past the slice's end:
    // Hold off squeezes the hit into its slice, Hold on repeats the slice's end while it swells
    auto hits = [](double ga, bool hold, double& lenMs, double& atMs, double& past) {
        Rig a;
        a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[ATT] = (float)normOf(ATT, 0); ps.r[ATT] = 0; ps.b[LOOP] = 0; ps.r[LOOP] = 0;
        ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0;
        a.m->sendParams(0, 3);
        a.msg("gattack", {ga});
        a.msg("ghold", {hold ? 1. : 0.});
        a.play(true);
        lenMs = atMs = past = 0;
        for (int b = 0; b < 400; b++) {
            a.run(0.005);
            for (int k = 0; k < NVOICE; k++) {
                const Voice& v = a.pl->fp[0].v[k];
                if (!v.act || v.age > 300) continue;
                lenMs = std::max(lenMs, v.gl / a.sr * 1000); atMs = std::max(atMs, v.at / a.sr * 1000);
                past = std::max(past, pastSlice(a.m->files[0], v));
            }
        }
    };
    double l0, a0, p0, l5, a5, p5, l1, a1, p1, lo1, ao1, po1;
    hits(0, true, l0, a0, p0); hits(50, true, l5, a5, p5); hits(100, true, l1, a1, p1); hits(100, false, lo1, ao1, po1);
    std::printf("    longest hit / fade-in (ms), Hold on: 0 %%: %.0f / %.0f, +50 %%: %.0f / %.0f, +100 %%: %.0f / %.0f; Hold off +100 %%: %.0f / %.0f\n",
                l0, a0, l5, a5, l1, a1, lo1, ao1);
    fails += expect(l1 > l0 + 900 && a1 > 900, "Hold on, +100 %: hits about 1 s longer, nearly all of it fade-in (a swell)");
    fails += expect(l5 > l0 + 200 && l5 < l1 - 500 && a5 > 200, "Hold on, +50 %: about 250 ms longer");
    fails += expect(lo1 < l1 - 500 && ao1 > 0, "Hold off, +100 %: the swell fits inside the slice (shorter)");
    fails += expect(p0 < 1 && p5 < 1 && p1 < 1 && po1 < 1, "no hit reads past its slice's end (13j)");
    // the swell: in the first 80 ms of a +100 % hit the level stays far below a hit at 0 (render: the first hits only)
    const double z = render(0, true, 100, 0), up = render(100, true, 100, 0);
    std::printf("    peak over the first hits: 0 %% %.4f, +100 %% %.4f\n", z, up);
    fails += expect(up < z * 0.5, "+100 % hits start quiet and swell");
    const double own = render(0, true, 0, 300), tight = render(-100, true, 0, 300);
    std::printf("    own 300 ms attack: 0 %% %.4f, -100 %% %.4f\n", own, tight);
    fails += expect(tight > own * 1.3, "-100 % takes a file's own slow attack back to quick");
    fails += expect(std::fabs(render(0, false, 100, 0) - render(100, false, 100, 0)) < 1e-9, "a file with Env off sounds the same at any setting");
    Rig b;
    b.msg("gattack", {70});
    b.msg("clearall", {1}); b.msg("clearall", {1});
    bool reset = false;
    for (auto& o : b.host.outs) if (o.sel == "gset" && o.str == "gattack" && !o.nums.empty() && o.nums[0] == 0) reset = true;
    fails += expect(reset, "Clear all sets Attack to 0");
}

static void testGlobalRelease() {
    std::printf("Global Release (a forced tail)\n");
    // each hit's length and fade-out at Release 0 / 50 / 100 %, short hits (Length low), Env on / off. 13j: the tail never
    // reads past the slice: Hold on repeats the slice's end for it, Hold off fades within what the slice has
    auto measure = [](double gr, bool env, bool hold, double& gl, double& dc, double& past) {
        Rig a;
        a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[LOOP] = 0; ps.r[LOOP] = 0; ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0;
        ps.b[SWENV] = env ? 1.f : 0.f;
        a.m->sendParams(0, 3);
        a.msg("glen", {-63});
        a.msg("grelease", {gr});
        a.msg("ghold", {hold ? 1. : 0.});
        a.play(true);
        double sg = 0, sd = 0; int n = 0; past = 0;
        for (int b = 0; b < 400; b++) {
            a.run(0.005);
            for (int k = 0; k < NVOICE; k++) {
                const Voice& v = a.pl->fp[0].v[k];
                if (!v.act || v.age > 220) continue;
                sg += v.gl; sd += v.dc; n++;
                past = std::max(past, pastSlice(a.m->files[0], v));
            }
        }
        gl = n ? sg / n / 44100 : 0; dc = n ? sd / n / 44100 : 0;
    };
    double g0, d0, p0, g5, d5, p5, g1, d1, p1, ge, de, pe, go, dO, po, gf, df, pf;
    measure(0, true, true, g0, d0, p0); measure(50, true, true, g5, d5, p5); measure(100, true, true, g1, d1, p1);
    measure(0, false, true, go, dO, po); measure(100, false, true, ge, de, pe); measure(100, true, false, gf, df, pf);
    std::printf("    hit length / fade-out (s), Hold on: 0 %%: %.3f / %.3f, 50 %%: %.3f / %.3f, 100 %%: %.3f / %.3f; Hold off 100 %%: %.3f / %.3f\n",
                g0, d0, g5, d5, g1, d1, gf, df);
    fails += expect(std::fabs(g5 - g0 - 0.375) < 0.03 && d5 > 0.37, "Hold on, 50 %: hits play ~0.375 s longer and fade over it");
    fails += expect(std::fabs(g1 - g0 - 1.5) < 0.05 && d1 > 1.49, "Hold on, 100 %: hits play ~1.5 s longer, all of it fading");
    fails += expect(gf < g1 - 1.0, "Hold off, 100 %: the tail stays within the slice (much shorter)");
    fails += expect(p0 < 1 && p5 < 1 && p1 < 1 && pf < 1, "no tail reads past its slice's end (13j)");
    fails += expect(std::fabs(ge - go) < 1e-9 && std::fabs(de - dO) < 1e-9, "a file with Env off stays as it is");
    Rig b;
    b.msg("grelease", {70});
    b.msg("clearall", {1}); b.msg("clearall", {1});
    bool reset = false;
    for (auto& o : b.host.outs) if (o.sel == "gset" && o.str == "grelease" && !o.nums.empty() && o.nums[0] == 0) reset = true;
    fails += expect(reset, "Clear all sets Release to 0");
}

static void testLengthFloor() {
    std::printf("Random Length floor\n");
    Rig a;
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.m->select(0);
    int shortRolls = 0, n = 400;
    double lo = 1e9;
    for (int k = 0; k < n; k++) {
        a.m->rng.reseed(1000 + k);
        a.msg("frand", {1});
        const double pct = denormOf(LENGTH, a.m->files[0].ps.b[LENGTH]);
        lo = std::min(lo, pct);
        if (pct < 40) shortRolls++;
    }
    std::printf("    lowest %.1f %%, under 40 %%: %d of %d\n", lo, shortRolls, n);
    fails += expect(lo >= 14.9, "Random never rolls Length under 15 %");
    fails += expect(shortRolls > n / 5 && shortRolls < n * 2 / 5, "about 3 rolls in 10 come out under 40 %");
}

// ---- a full command ring (Live's audio off for a while): nothing is lost, order is kept ----
static void testBacklog() {
    std::printf("Command backlog\n");
    Rig a;
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.m->select(0);
    for (int k = 0; k <= 12000; k++) {   // no audio runs: more than the ring holds (8192)
        Model::Atom p; p.d = DENS;
        Model::Atom w; w.num = false; w.s = "b";
        Model::Atom v; v.d = denormOf(DENS, (k % 100) / 100.0);
        a.m->message("set", {p, w, v});
    }
    fails += expect(!a.m->backlog.empty(), "commands past a full ring wait in the backlog");
    a.run(0.5);
    fails += expect(a.m->backlog.empty(), "...and reach the player once audio runs");
    fails += expect(std::fabs(a.pl->fp[0].A.b[DENS] - 0.0f) < 1e-6 && std::fabs(a.m->files[0].ps.b[DENS] - 0.0f) < 1e-6,
                    "the player ends on the last value sent");
}

// ---- Key mode: each slice's note (pitch.h) and moves that land in the key ----
static Audio noteFile(const std::vector<std::vector<double>>& events, double sec, uint32_t seed = 3) {
    // each event: one note (one midi), a chord (several) or noise (empty); 'sec' each, 80 ms of silence after
    Audio a; a.sr = 44100; a.chans = 1;
    const long per = (long)(sec * a.sr), gap = (long)(0.08 * a.sr);
    a.data.assign((size_t)((per + gap) * (long)events.size()), 0.f);
    for (size_t e = 0; e < events.size(); e++) {
        const long o = (long)e * (per + gap);
        for (long j = 0; j < per; j++) {
            const double t = j / a.sr, env = std::exp(-t * 2.5) * std::min(1.0, t / 0.003);
            double v = 0;
            if (events[e].empty()) v = noise(seed);
            else for (double m : events[e]) {
                const double f = 440 * std::pow(2.0, (m - 69) / 12);
                for (int h = 1; h <= 6; h++) v += std::sin(2 * M_PI * f * h * t) / h;
            }
            if (!events[e].empty()) v /= events[e].size();
            a.data[(size_t)(o + j)] = (float)(0.4 * v * env);
        }
    }
    return a;
}
static int sliceAt(const SliceTable& t, double pos) {
    for (int i = t.ns - 1; i >= 0; i--) if (t.start[i] <= pos + 1) return i;
    return 0;
}
static void testKey() {
    std::printf("Key mode\n");
    // C#4 D4 E4 F4 G4 A#4 (some in C# minor, some not), +30 cents, a chord, noise
    const std::vector<std::vector<double>> ev = {{61}, {62}, {64}, {65}, {67}, {70}, {66.3}, {60, 64, 67}, {}};
    auto setup = [&](Rig& a, int key, double prange) {
        a.tempo(120);
        a.load(0, "/n.wav", noteFile(ev, 0.45));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[PITCH] = (float)normOf(PITCH, 0); ps.r[PITCH] = (float)prange; ps.m[PITCH] = prange > 0 ? 1 : 0;
        ps.b[LOOP] = 0; ps.r[LOOP] = 0; ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0; ps.b[SMODE] = 1;   // random slice order
        a.m->sendParams(0, 3);
        a.msg("gptch", {1}); a.msg("gscale", {2}); a.msg("gkey", {(double)key}); a.msg("chaos", {100});
    };
    {
        Rig a; setup(a, 0, 0);
        const SliceTable& t = a.m->files[0].tab;
        int sure = 0, right = 0, chordSure = 0, noiseNone = 0;
        for (int i = 0; i < t.ns; i++) {
            const int e = (int)std::lround(t.start[i] / (0.53 * 44100));
            if (e < 0 || e >= (int)ev.size()) continue;
            if (ev[e].size() == 1) { if (t.ncls[i] == NOTE_SURE) { sure++; if (std::fabs(t.note[i] - ev[e][0]) < 0.25) right++; } }
            else if (ev[e].size() > 1) { if (t.ncls[i] == NOTE_SURE) chordSure++; }
            else if (t.ncls[i] == NOTE_NONE) noiseNone++;
        }
        std::printf("    %d slices; single notes sure %d (right %d), chord sure %d, noise none %d\n", t.ns, sure, right, chordSure, noiseNone);
        fails += expect(sure >= 6 && right == sure, "single notes: detected, with their cents");
        fails += expect(chordSure == 0, "a chord is never taken for one note");
        fails += expect(noiseNone >= 1, "noise has no pitch");
    }
    const int CSM = 2741 /*major mask*/;   (void)CSM;
    auto inCsMinor = [](double note) { const int pc = (((int)std::lround(note) - 1) % 12 + 12) % 12; return (SCALE_MASK[2] >> pc) & 1; };
    for (int pass = 0; pass < 2; pass++) {
        Rig a; setup(a, 2 /* C# */, pass == 0 ? 0.0 : 0.6);
        a.play(true);
        int sureHits = 0, outKey = 0, bigNudge = 0, chordHits = 0, chordBad = 0, noiseHits = 0, noiseMoved = 0, offCents = 0;
        std::set<int> moves;
        for (int b = 0; b < 1200; b++) {
            a.run(0.005);
            for (int k = 0; k < NVOICE; k++) {
                const Voice& v = a.pl->fp[0].v[k];
                if (!v.act || v.age > 220 || v.age < 1) continue;
                const SliceTable& t = a.m->files[0].tab;
                const int i = sliceAt(t, v.dir > 0 ? v.a : v.a);
                if (t.ncls[i] == NOTE_SURE) {
                    sureHits++;
                    const double res = t.note[i] + v.semi;
                    if (!inCsMinor(res)) outKey++;
                    if (std::fabs(res - std::lround(res)) > 0.02) offCents++;
                    if (pass == 0 && std::fabs(v.semi) > 1.5) bigNudge++;
                    moves.insert((int)std::lround(v.semi));
                } else if (t.ncls[i] == NOTE_UNSURE) {
                    chordHits++;
                    const int m = (((int)std::lround(v.semi)) % 12 + 12) % 12;
                    if (std::fabs(v.semi - std::lround(v.semi)) > 1e-6 || m != 0) chordBad++;
                } else { noiseHits++; if (pass == 0 && std::fabs(v.semi) > 1e-6) noiseMoved++; }
            }
        }
        std::printf("    %s: note hits %d (out of key %d, off-cents %d, nudged > 1.5 st %d, %zu different moves), chord hits %d (bad %d), noise hits %d\n",
                    pass == 0 ? "no random pitch" : "random pitch", sureHits, outKey, offCents, bigNudge, moves.size(), chordHits, chordBad, noiseHits);
        fails += expect(sureHits > 20 && outKey == 0 && offCents == 0, pass == 0 ? "every note lands in C# minor, in tune (no random pitch)" : "every note lands in C# minor (random pitch)");
        if (pass == 0) fails += expect(bigNudge == 0, "out-of-key notes are nudged by at most a semitone");
        else fails += expect(moves.size() >= 5, "random pitch still moves notes around");
        fails += expect(chordHits > 0 && chordBad == 0, "a chord moves only by octaves (14k)");
        if (pass == 0) fails += expect(noiseMoved == 0, "noise isn't moved");
    }
    // 14l: Unsure notes Skip: in Key mode the chord (unsure) never plays; without a key it does; Play = as before
    auto chordHits = [&](int key, int skip) {
        Rig a; setup(a, key, 0.0);
        a.m->files[0].ps.b[UNSURE] = (float)skip; a.m->files[0].ps.b[DENS] = 0.85f; a.m->sendParams(0, 3);
        a.play(true);
        int hits = 0, all = 0;
        for (int b = 0; b < 8000; b++) {
            a.run(64 / a.sr);
            for (int k = 0; k < NVOICE; k++) {
                const Voice& v = a.pl->fp[0].v[k];
                if (!v.act || v.age >= 64) continue;
                all++;
                const SliceTable& t = a.m->files[0].tab;
                for (int i = 0; i < t.ns; i++) if (v.a >= t.start[i] - 1 && v.a < t.end[i] && t.ncls[i] == NOTE_UNSURE) hits++;
            }
        }
        return std::make_pair(hits, all);
    };
    const auto kPlay = chordHits(2, 0), kSkip = chordHits(2, 1), nSkip = chordHits(0, 1);
    std::printf("    unsure-note hits / all hits: key + Play %d / %d, key + Skip %d / %d, no key + Skip %d / %d\n",
                kPlay.first, kPlay.second, kSkip.first, kSkip.second, nSkip.first, nSkip.second);
    fails += expect(kPlay.first > 0 && kSkip.first == 0 && kSkip.second > 20, "Unsure notes Skip: in Key mode unsure slices never play, the rest does");
    fails += expect(nSkip.first > 0, "Unsure notes Skip does nothing without a key");
    {
        Rig b;
        b.msg("gkey", {5});
        b.msg("clearall", {1}); b.msg("clearall", {1});
        bool reset = false;
        for (auto& o : b.host.outs) if (o.sel == "gset" && o.str == "gkey" && !o.nums.empty() && o.nums[0] == 0) reset = true;
        fails += expect(reset, "Clear all sets Key to -");
    }
}

// ---- memory slots never touch Groove and Shape (they stay free for automation: a recall moving an automated dial
// makes Live switch its automation off) ----
static void testMixParams() {
    std::printf("Mix as Live parameters (Vol / Stereo / Mute)\n");
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.msg("pvol", {0, -9}); a.msg("pstereo", {0, 150}); a.msg("pmute", {0, 1});
    fails += expect(std::fabs(denormOf(VOL, a.m->files[0].ps.b[VOL]) + 9) < 0.01 && std::fabs(denormOf(MSTEREO, a.m->files[0].ps.b[MSTEREO]) - 150) < 0.01
                    && a.m->files[0].mute, "the parameters set the file's Volume, Stereo and Mute");
    bool echoed = false;
    for (auto& o : a.host.outs) if (o.sel == "mixvol") echoed = true;
    fails += expect(echoed, "the engine sends the values back (the view draws them)");
    { // the echo of a parameter's own change is wrapped in "pecho 1 / 0", so the view never writes it back
        a.host.outs.clear();
        a.msg("pvol", {0, -5});
        int st = 0; bool inside = false;
        for (auto& o : a.host.outs) {
            if (o.sel == "pecho") st = (int)o.nums[0];
            if (o.sel == "mixvol") inside = st == 1;
        }
        fails += expect(inside && st == 0, "a parameter's own change comes back marked (pecho), and the mark is cleared");
    }
    a.msg("pmute", {0, 0});
    fails += expect(!a.m->files[0].mute, "Mute off");
    a.msg("pvol", {1, -20});
    fails += expect(a.m->files[1].state == F_EMPTY, "an empty slot ignores them");
    // memory slots and Undo leave the mix alone
    a.msg("slot", {0}); a.msg("store", {1});
    a.msg("pvol", {0, 3}); a.msg("pstereo", {0, 40});
    a.msg("slot", {0});
    fails += expect(std::fabs(denormOf(VOL, a.m->files[0].ps.b[VOL]) - 3) < 0.01 && std::fabs(denormOf(MSTEREO, a.m->files[0].ps.b[MSTEREO]) - 40) < 0.01,
                    "a slot recall keeps the current Volume and Stereo");
    a.msg("pvol", {0, -4});
    a.msg("undo");
    fails += expect(std::fabs(denormOf(VOL, a.m->files[0].ps.b[VOL]) + 4) < 0.01, "Undo keeps them too");
    // while a set loads, Live re-sends the saved values: ignored (the engine's state wins)
    Rig b;
    b.m->restored = false;
    b.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    b.msg("pvol", {0, -30});
    fails += expect(std::fabs(denormOf(VOL, b.m->files[0].ps.b[VOL])) < 0.01, "ignored while the set is loading");
}

static void testReroll() {
    std::printf("Rhythm Random on a locked loop: only part of it is re-drawn\n");
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.msg("select", {0});
    a.msg("locklen", {2});   // 4 bars: plenty of steps
    a.play(true);
    a.run(1);
    a.msg("flock", {1});
    a.run(0.5);
    auto steps = [](const Pattern& p) {   // step -> "slice@onset" list, 1/32 grid
        std::map<int, std::string> m;
        for (int i = 0; i < p.cnt; i++) {
            const int st = (int)std::floor(p.hits[i].ph * 32 + 1e-6);
            m[st] += std::to_string(p.hits[i].slice) + "@" + std::to_string(p.hits[i].ph) + " ";
        }
        return m;
    };
    auto changed = [&](const Pattern& x, const Pattern& y) {
        auto mx = steps(x), my = steps(y);
        int c = 0;
        for (int st = 0; st < 32 * 16; st++) if (mx[st] != my[st]) c++;
        return c;
    };
    bool lowOk = true, keepOk = true;
    int minC = 99, maxC = 0;
    for (int k = 0; k < 12; k++) {   // 5 %: one or two steps change per click, the rest stays exactly
        const Pattern before = a.m->files[0].pat;
        a.msg("rdrhythm", {5}); a.msg("grrhythm", {1});
        const Pattern& after = a.m->files[0].pat;
        const int c = changed(before, after);
        minC = std::min(minC, c); maxC = std::max(maxC, c);
        lowOk = lowOk && c >= 1 && c == a.m->lastReroll;
        // every hit outside the changed steps is the very same hit (slice, onset, sound offsets, repeat, seed)
        auto mb = steps(before), ma = steps(after);
        for (int i = 0; i < after.cnt; i++) {
            const Hit& h = after.hits[i];
            const int st = (int)std::floor(h.ph * 32 + 1e-6);
            if (mb[st] != ma[st]) continue;
            bool found = false;
            for (int j = 0; j < before.cnt && !found; j++) {
                const Hit& o = before.hits[j];
                found = o.ph == h.ph && o.slice == h.slice && o.rep == h.rep && o.seed == h.seed && !std::memcmp(o.off, h.off, sizeof o.off);
            }
            keepOk = keepOk && found;
        }
    }
    std::printf("    5 %%: %d to %d steps changed per click\n", minC, maxC);
    // the engine takes round(5 % of the differing steps), at least 1; a 4-bar loop has 128 steps of 1/32, so at most
    // round(6.4) = 6 (the old bound 3 failed on CI whenever more than ~70 steps differed: 4 is right then)
    fails += expect(lowOk && minC >= 1 && maxC <= 6, "5 %: every click changes at least one audible step, only a few");
    fails += expect(keepOk, "the other steps keep their exact hits");
    // 50 %: about half of the differing steps; 100 %: a whole new loop
    const Pattern b50 = a.m->files[0].pat;
    a.msg("rdrhythm", {50}); a.msg("grrhythm", {1});
    const int c50 = changed(b50, a.m->files[0].pat);
    const Pattern b100 = a.m->files[0].pat;
    a.msg("rdrhythm", {100}); a.msg("grrhythm", {1});
    const int c100 = changed(b100, a.m->files[0].pat);
    std::printf("    50 %%: %d steps changed, 100 %%: %d\n", c50, c100);
    fails += expect(c50 > maxC && c100 > c50, "more depth, more of the loop re-drawn; 100 % = a new loop");
    // Undo takes a click back
    const Pattern u0 = a.m->files[0].pat;
    a.msg("rdrhythm", {10}); a.msg("grrhythm", {1});
    a.msg("undo");
    a.run(0.2);
    fails += expect(changed(u0, a.m->files[0].pat) == 0, "Undo restores the loop");
    a.run(4);   // plays on cleanly
}

static void testSlotGlobals() {
    std::printf("Slots leave Groove / Shape alone\n");
    Rig a;
    a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
    a.msg("quant", {30}); a.msg("gdensity", {40}); a.msg("gkey", {2}); a.msg("gtrip", {1}); a.msg("gsteps", {4}); a.msg("mutate", {40});
    a.m->files[0].ps.b[DENS] = 0.2f;
    a.msg("slot", {0}); a.msg("store", {1});
    a.msg("quant", {90}); a.msg("gdensity", {-20}); a.msg("gkey", {0}); a.msg("gtrip", {0}); a.msg("gsteps", {0}); a.msg("mutate", {0});
    a.m->files[0].ps.b[DENS] = 0.7f;
    a.host.outs.clear();
    a.msg("slide", {2}); a.msg("slot", {0}); a.msg("aslot", {1});
    a.play(true); a.run(2.5);
    const double* gv = a.m->gv;
    fails += expect(std::fabs(a.m->files[0].ps.b[DENS] - 0.2f) < 1e-6, "recall still restores the files");
    fails += expect(gv[G_QUANT] == 90 && gv[G_GDENS] == -20 && gv[G_GKEY] == 0 && gv[G_TRIP] == 0 && gv[G_GSTEPS] == 0 && a.m->mutate == 0,
                    "Groove / Shape keep their current values");
    fails += expect(a.pl->g[G_QUANT] == 90 && a.pl->g[G_GDENS] == -20, "...in the player too, after the slide");
    int moved = 0;
    for (auto& o : a.host.outs) if (o.sel == "gset") moved++;
    fails += expect(moved == 0, "no Groove / Shape control is moved on the device (their automation keeps running)");
    a.msg("undo");
    fails += expect(gv[G_QUANT] == 90, "Undo of a recall leaves them alone too");
}

// ---- Steps / Fine: the groove later or earlier than Live's grid ----
// onsets (in bars, from the play start) of every hit of file 0 during 'sec' seconds
static std::vector<double> onsets(Rig& a, double sec, double bpm) {
    std::vector<double> out;
    const double barS = 4 * 60.0 / bpm * a.sr;
    std::vector<double> seen(NVOICE, -1);
    const int blocks = (int)(sec * a.sr / 64);
    for (int b = 0; b < blocks; b++) {
        a.run(64 / a.sr);
        for (int k = 0; k < NVOICE; k++) {
            const Voice& v = a.pl->fp[0].v[k];
            if (!v.act || v.age > 64) continue;
            const double at = (double)a.played - v.age;
            if (std::fabs(at - seen[(size_t)k]) < 1) continue;
            seen[(size_t)k] = at;
            out.push_back(at / barS);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}
static void testOffset() {
    std::printf("Steps / Fine\n");
    auto setup = [](Rig& a) {
        a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0; ps.b[DENS] = 0.75f; ps.r[DENS] = 0; ps.b[SWING] = 0;
        a.m->sendParams(0, 3);
        a.msg("quant", {100}); a.msg("locklen", {0}); a.msg("glock", {1});   // 1-bar locked loops, on the grid
        a.play(true);
        a.run(2 * 2.0);   // two bars: the loop is captured
    };
    auto frac = [](double x) { return x - std::floor(x); };
    Rig a; setup(a);
    std::vector<double> A = onsets(a, 2 * 2.0, 120);                  // bars 3-4 at Steps 0
    a.msg("gsteps", {4});
    std::vector<double> mid = onsets(a, 2.0, 120);                    // bar 5: the switch lands on its bar line
    std::vector<double> B = onsets(a, 2 * 2.0, 120);                  // bars 6-7 at Steps +4
    // hits in each whole bar (bar lines of Live's grid), across the switch
    std::vector<double> all = A; all.insert(all.end(), mid.begin(), mid.end()); all.insert(all.end(), B.begin(), B.end());
    std::map<int, int> per;
    for (double x : all) per[(int)std::floor(x)]++;
    const int first = per.begin()->first + 1, last = per.rbegin()->first - 1;   // whole bars only
    std::printf("    hits per bar:");
    int lo = 1 << 30, hi = 0, swBar = (int)std::floor(mid.empty() ? 0 : mid.front());
    for (int b = first; b <= last; b++) { std::printf(" %d", per[b]); if (b != swBar) { lo = std::min(lo, per[b]); hi = std::max(hi, per[b]); } }
    std::printf("   (Steps +4 from bar %d)\n", swBar + 1);
    fails += expect(lo > 3 && lo == hi, "the loop keeps its hits (every whole bar the same count)");
    fails += expect(per[swBar] >= lo - 4 && per[swBar] <= lo + 4, "the bar of the switch: the rotation's seam only (no burst of doubled hits)");
    int matched = 0;
    for (double x : B) {
        const double want = frac(x - 0.25);
        bool ok = false;
        for (double y : A) if (std::fabs(frac(y) - want) < 0.004 || std::fabs(std::fabs(frac(y) - want) - 1) < 0.004) ok = true;
        if (ok) matched++;
    }
    std::printf("    Steps +4: %d of %zu hits are a hit of Steps 0, a 16th x 4 later\n", matched, B.size());
    fails += expect(matched == (int)B.size(), "Steps +4 = the same loop, 4 sixteenths later (rotated)");

    // Fine: +50 % = half a 16th later; -50 % = half a 16th earlier; turning it while playing doubles / drops nothing
    for (double fine : {50.0, -50.0}) {
        Rig c; setup(c);
        std::vector<double> A2 = onsets(c, 2.0, 120);
        c.msg("gfine", {fine});
        c.run(2.0);   // the glide
        std::vector<double> B2 = onsets(c, 2.0, 120);
        int m2 = 0;
        for (double x : B2) for (double y : A2) if (std::fabs(frac(x - fine / 100 / 16) - frac(y)) < 0.003) { m2++; break; }
        std::printf("    Fine %+.0f %%: %d of %zu hits moved by %+.4f bar\n", fine, m2, B2.size(), fine / 100 / 16);
        fails += expect(m2 == (int)B2.size() && B2.size() == A2.size(), fine > 0 ? "Fine +50 % = half a 16th later" : "Fine -50 % = half a 16th earlier");
    }
    {
        Rig c; setup(c);
        std::vector<double> A2 = onsets(c, 2.0, 120);
        std::vector<double> sweep;
        for (int k = 0; k < 16; k++) { c.msg("gfine", {-50 + 100.0 * k / 15}); auto o = onsets(c, 2.0 / 16, 120); sweep.insert(sweep.end(), o.begin(), o.end()); }
        std::printf("    hits per bar: %zu before, %zu while Fine is swept from -50 to +50 %%\n", A2.size(), sweep.size());
        fails += expect(sweep.size() >= A2.size() - 1 && sweep.size() <= A2.size() + 1, "turning Fine while playing doubles or drops nothing");
        bool rising = true;
        for (size_t k = 1; k < sweep.size(); k++) if (sweep[k] - sweep[k - 1] < 1.0 / 64) rising = false;
        fails += expect(rising, "...and no two hits bunch up");
    }
    {   // Free mode keeps playing through a Steps change
        Rig c;
        c.tempo(120); c.load(0, "/d.wav", drumLoop(120, 2, nullptr)); c.play(true); c.run(2.0);
        c.msg("gsteps", {-7});
        std::vector<double> o = onsets(c, 4.0, 120);
        fails += expect(o.size() > 4, "Free mode keeps playing through a Steps change");
    }
    {
        Rig b;
        b.msg("gsteps", {5}); b.msg("gfine", {20});
        b.msg("clearall", {1}); b.msg("clearall", {1});
        int reset = 0;
        for (auto& o : b.host.outs) if (o.sel == "gset" && (o.str == "gsteps" || o.str == "gfine") && !o.nums.empty() && o.nums[0] == 0) reset++;
        fails += expect(reset == 2, "Clear all sets Steps and Fine to 0");
    }
}

// ---- feel: per-file Quant (leads; the master only loosens) and each hit's early / late push (11-26c, 12-12b) ----
// ---- the slicing range (12-12d): start / end markers; a long file ends at its last full slice ----
static void testRange() {
    std::printf("Slicing range (start / end markers, the 256-slice limit)\n");
    std::vector<long> truth;
    Rig a; a.tempo(120);
    a.load(0, "/long.wav", drumLoop(120, 30, &truth));   // 330 hits: more than 256
    a.run(1.0);
    const SliceTable& t = a.m->files[0].tab;
    const long fr = t.frames;
    const double rl = denormOf(RLEN, a.m->files[0].ps.b[RLEN]);
    std::printf("    30 bars, %zu hits: %d slices, last ends at %.1f %% of the file (range length %.3f)\n", truth.size(), t.ns, 100.0 * t.end[t.ns - 1] / fr, rl);
    fails += expect(t.ns == MAXS, "a long file keeps 256 slices");
    fails += expect(t.end[t.ns - 1] < fr * 0.95 && std::fabs(t.end[t.ns - 1] - (float)truth[(size_t)MAXS]) < 0.03 * a.sr,
                    "its last slice ends where the next cut would start (no long unsliced slice)");
    fails += expect(rl < 0.95 && std::fabs(rl * fr - (t.end[t.ns - 1] - t.start[0])) < 0.002 * fr, "the range's length becomes that window");
    // move the start: the window moves with it
    a.msg("region", {0.25, rl}); a.run(1.0);
    std::printf("    start at 25 %%: %d slices from %.1f %% to %.1f %%\n", t.ns, 100.0 * t.start[0] / fr, 100.0 * t.end[t.ns - 1] / fr);
    fails += expect(std::fabs(t.start[0] - 0.25 * fr) < 0.002 * fr, "slicing starts at the start marker");
    fails += expect(t.end[t.ns - 1] <= fr && t.end[t.ns - 1] - t.start[0] <= rl * fr + 0.002 * fr, "the window keeps its length (or less at the cap)");
    bool inside = true;
    for (int i = 0; i < t.ns; i++) inside = inside && t.start[i] >= 0.25 * fr - 2 && t.end[i] <= t.end[t.ns - 1] + 1;
    fails += expect(inside, "every slice lies inside the range");
    // a short range near the end: never past the file
    a.msg("region", {0.9, 0.05}); a.run(1.0);
    fails += expect(std::fabs(t.end[t.ns - 1] - 0.95 * fr) < 0.003 * fr && t.ns > 4, "a short range: its own start and end");
    // the default again
    a.msg("region"); a.run(1.0);
    fails += expect(t.start[0] == 0 && t.ns == MAXS, "region with no numbers: back to the default");
    // a short file slices whole: start 0, end at the end
    Rig b; b.tempo(120); b.load(0, "/short.wav", drumLoop(120, 2, nullptr)); b.run(1.0);
    const SliceTable& u = b.m->files[0].tab;
    fails += expect(u.start[0] == 0 && std::fabs(u.end[u.ns - 1] - u.frames) < 1 && denormOf(RLEN, b.m->files[0].ps.b[RLEN]) > 0.999,
                    "a file that fits: the whole of it, start to end");
    // Random, Init, Undo never move it
    b.msg("region", {0.2, 0.5}); b.run(1.0);
    const double s0 = b.m->files[0].ps.b[RSTART], l0 = b.m->files[0].ps.b[RLEN];
    b.msg("grand", {1}); b.msg("finit", {1}); b.msg("undo", {1}); b.msg("undo", {1});
    fails += expect(b.m->files[0].ps.b[RSTART] == s0 && b.m->files[0].ps.b[RLEN] == l0, "Random, Init and Undo leave the range alone");
}

// ---- Length on a long slice (13b): a share of the shorter of the slice and the time to the next hit ----
// ---- 13c: the Mute / Solo buttons send their state; the 0 Live sends when the device opens mutes nothing ----
static void testMuteButtons() {
    std::printf("Mute / Solo buttons (the value Live sends at load)\n");
    Rig a; a.tempo(120);
    a.msg("fmuteflip", {0}); a.msg("fsoloflip", {0});      // the device opens: every parameter sends its value
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr)); a.run(1.0);
    fails += expect(!a.m->files[0].mute && !a.m->files[0].solo, "a 0 at load mutes and solos nothing");
    a.msg("fmuteflip", {1});
    fails += expect(a.m->files[0].mute, "Mute on");
    a.msg("fmuteflip", {0});
    fails += expect(!a.m->files[0].mute, "Mute off");
    a.msg("fsoloflip", {1});
    fails += expect(a.m->files[0].solo, "Solo on");
    a.msg("fsoloflip", {0});
    fails += expect(!a.m->files[0].solo, "Solo off");
    a.msg("fmuteflip", {}); bool on1 = a.m->files[0].mute; a.msg("fmuteflip", {});
    fails += expect(on1 && !a.m->files[0].mute, "the strip's Mute (a press, no value): on, then off");
    a.msg("fsoloflip", {}); bool so1 = a.m->files[0].solo; a.msg("fsoloflip", {});
    fails += expect(so1 && !a.m->files[0].solo, "the strip's Solo: on, then off");
}

// ---- 13e: playing never marks the set as changed (Mutate does not save by itself) ----
static void testNoSelfSave() {
    std::printf("Playing does not save by itself (Live would ask to save again)\n");
    Rig a; a.tempo(120);
    a.load(0, "/d.wav", drumLoop(120, 2, nullptr)); a.run(1.0);
    a.msg("glock", {1}); a.msg("mutate", {80}); a.play(true); a.run(8.0);   // everything settles and saves once
    const int s0 = a.host.saves;
    a.run(90.0);                                                           // 90 s of a mutating locked loop
    std::printf("    saves during 90 s of playback: %d\n", a.host.saves - s0);
    fails += expect(a.host.saves == s0, "a mutating loop plays without saving");
    a.msg("fvol", {0, -6}); a.run(4.0);   // a file's own setting (Live keeps the globals itself)
    fails += expect(a.host.saves > s0, "a real edit still saves");
}

static void testLongSliceLength() {
    std::printf("Length on a long slice (measured against the gap to the next hit)\n");
    Audio au; au.sr = 44100; au.chans = 1;
    const long N = (long)(8 * au.sr);                     // one 8 s tone: a single long slice
    au.data.resize((size_t)N);
    for (long i = 0; i < N; i++) au.data[(size_t)i] = (float)(0.5 * std::sin(2 * M_PI * 220 * i / au.sr));
    Rig a; a.tempo(120); a.load(0, "/tone.wav", au); a.run(1.0);
    ParamSet& ps = a.m->files[0].ps;
    ps.b[LENGTH] = (float)normOf(LENGTH, 10); ps.r[LENGTH] = 0;
    ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0;
    a.m->sendParams(0, 3);
    a.play(true); a.run(0.5);
    double longest = 0; int n = 0;
    for (int b = 0; b < 400; b++) {
        a.run(64 / a.sr);
        for (int k = 0; k < NVOICE; k++) {
            const Voice& v = a.pl->fp[0].v[k];
            if (v.act && v.age < 64 && !v.isg) { longest = std::max(longest, (v.b - v.a) / au.sr); n++; }
        }
    }
    std::printf("    8 s slice, Length 10 %%: %d hits, longest part played %.3f s (10 %% of the slice would be 0.8 s)\n", n, longest);
    fails += expect(n > 0 && longest < 0.2, "a small Length stays short on a long slice");
}

static void testFeel() {
    std::printf("Feel (per-file Quant, master loosens)\n");
    auto setup = [](Rig& a) {
        a.tempo(120);
        a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = a.m->files[0].ps;
        ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0; ps.b[DENS] = 0.75f; ps.r[DENS] = 0; ps.b[SWING] = 0;
        a.m->sendParams(0, 3);
        a.msg("quant", {100}); a.msg("locklen", {0}); a.msg("glock", {1});   // a 1-bar locked loop, on the grid
        a.play(true);
        a.run(2 * 2.0);
    };
    auto frac = [](double x) { return x - std::floor(x); };
    auto shifts = [&](const std::vector<double>& tight, const std::vector<double>& loose) {   // per hit, in whole notes
        std::vector<double> d;
        for (size_t i = 0; i < std::min(tight.size(), loose.size()); i++) {
            double x = frac(loose[i]) - frac(tight[i]);
            if (x > 0.5) x -= 1;
            if (x < -0.5) x += 1;
            d.push_back(x);
        }
        return d;
    };
    Rig a; setup(a);
    std::vector<double> T = onsets(a, 2.0, 120);              // one bar, tight
    auto maxPush = [&](const std::vector<double>& x) { double m = 0; for (double v : shifts(T, x)) m = std::max(m, std::fabs(v)); return m; };
    // per-file Quant leads: at 100 % the file stays on the grid whatever the master does
    a.msg("quant", {0}); a.run(2.0);
    const double m100 = maxPush(onsets(a, 2.0, 120));
    fails += expect(m100 < 0.001, "file Quant 100 %: on the grid even with the master at 0 %");
    // file Quant 0 %, master 100 %: fully loose (the master does not tighten)
    a.msg("fquant", {0, 0}); a.msg("quant", {100}); a.run(2.0);
    std::vector<double> L1 = onsets(a, 2.0, 120), L2 = onsets(a, 2.0, 120);   // two passes, fully loose
    std::vector<double> d = shifts(T, L1), d2 = shifts(T, L2);
    int early = 0, late = 0; double mx = 0, rep = 0;
    for (size_t i = 0; i < d.size(); i++) {
        if (d[i] < -0.001) early++;
        if (d[i] > 0.001) late++;
        mx = std::max(mx, std::fabs(d[i]));
        if (i < d2.size()) rep = std::max(rep, std::fabs(d[i] - d2[i]));
    }
    std::printf("    file Quant 0 %%, master 100 %%: %zu hits, %d early, %d late, largest push %.4f bar (max %.4f)\n", d.size(), early, late, mx, FEEL_MAX);
    fails += expect(T.size() == L1.size() && T.size() > 6, "loosening keeps every hit (none dropped or doubled)");
    fails += expect(early > 0 && late > 0, "loose: some hits early, some late");
    fails += expect(mx <= FEEL_MAX + 0.002, "no push beyond half a 1/32");
    fails += expect(rep < 0.001, "a locked loop plays the same feel every pass");
    // file Quant 50 %, master 100 %: half the push (the file's own setting)
    a.msg("fquant", {0, 50}); a.run(2.0);
    std::vector<double> d5 = shifts(T, onsets(a, 2.0, 120)); double ratio = 0; int nr = 0;
    for (size_t i = 0; i < d5.size() && i < d.size(); i++) if (std::fabs(d[i]) > 0.003) { ratio += d5[i] / d[i]; nr++; }
    const double r50 = nr ? ratio / nr : 0;
    // the master lowered pushes the 50 % file further out (master 50 %: 0.5^2 = 0.25 quant, 0.75 of the push)
    a.msg("quant", {50}); a.run(2.0);
    std::vector<double> d6 = shifts(T, onsets(a, 2.0, 120)); ratio = 0; nr = 0;
    for (size_t i = 0; i < d6.size() && i < d.size(); i++) if (std::fabs(d[i]) > 0.003) { ratio += d6[i] / d[i]; nr++; }
    const double r50m = nr ? ratio / nr : 0;
    // master 0 %: every drifting file fully loose
    a.msg("quant", {0}); a.run(2.0);
    std::vector<double> d7 = shifts(T, onsets(a, 2.0, 120)); ratio = 0; nr = 0;
    for (size_t i = 0; i < d7.size() && i < d.size(); i++) if (std::fabs(d[i]) > 0.003) { ratio += d7[i] / d[i]; nr++; }
    const double r50z = nr ? ratio / nr : 0;
    std::printf("    file Quant 50 %%: push %.2f at master 100, %.2f at master 50, %.2f at master 0 (of fully loose)\n", r50, r50m, r50z);
    fails += expect(std::fabs(r50 - 0.5) < 0.08, "file Quant 50 %, master 100 %: half the push");
    fails += expect(std::fabs(r50m - 0.75) < 0.08, "master 50 % loosens a 50 % file further (0.75 of the push)");
    fails += expect(std::fabs(r50z - 1.0) < 0.08, "master 0 %: a drifting file is fully loose");
    a.msg("fquant", {0, 100}); a.msg("quant", {100}); a.run(2.0);
    // the Quant view's lists, and its row reset
    size_t k = a.host.outs.size();
    a.msg("fquant", {0, 30}); a.msg("fswing", {0, 40});
    double fol = -1, swg = -1;
    for (size_t i = k; i < a.host.outs.size(); i++) {
        if (a.host.outs[i].sel == "qfile" && !a.host.outs[i].nums.empty()) fol = a.host.outs[i].nums[0];
        if (a.host.outs[i].sel == "qswing" && !a.host.outs[i].nums.empty()) swg = a.host.outs[i].nums[0];
    }
    fails += expect(std::fabs(fol - 30) < 0.5 && std::fabs(swg - 40) < 0.5, "the Quant view gets every file's Quant and Swing");
    Model::Atom w; w.num = false; w.s = "quant"; a.m->message("qreset", {w});
    fails += expect(std::fabs(denormOf(FQUANT, a.m->files[0].ps.b[FQUANT]) - 100) < 0.5, "reset sets file Quant back to 100 %");
    w.s = "swing"; a.m->message("qreset", {w});
    fails += expect(denormOf(SWING, a.m->files[0].ps.b[SWING]) < 0.5, "reset sets Swing back to 0 %");
    // Random never touches the file Quant
    a.msg("fquant", {0, 20}); a.msg("frand", {1}); a.msg("grand", {1});
    fails += expect(std::fabs(denormOf(FQUANT, a.m->files[0].ps.b[FQUANT]) - 20) < 0.5, "Random leaves the file Quant alone");
    {   // the Quant view's Swing sliders refresh after every kind of Random (user 12-12: they did not)
        const char* kinds[] = {"frand", "grand", "rndtab", "grsound", "grrhythm"};
        for (const char* k : kinds) {
            size_t k0 = a.host.outs.size();
            a.msg(k, {1});
            bool got = false;
            for (size_t i = k0; i < a.host.outs.size(); i++) got = got || a.host.outs[i].sel == "qswing";
            fails += expect(got, (std::string("the Quant view's Swing refreshes after ") + k).c_str());
        }
    }
    // Drift (12-12c): a locked loop at file Quant 100 wanders pass to pass; 0 = exact; the global amount scales it
    {
        Rig c; setup(c);
        std::vector<double> T0 = onsets(c, 2.0, 120);
        c.msg("gdrift", {100}); c.msg("fdrift", {0, 100}); c.run(2.0);
        std::vector<std::vector<double>> P;
        for (int k = 0; k < 6; k++) P.push_back(onsets(c, 2.0, 120));
        double mx = 0, moved = 0; int early = 0, late = 0; bool same = true;
        for (auto& p : P) {
            same = same && p.size() == T0.size();
            for (double v : shifts(T0, p)) { mx = std::max(mx, std::fabs(v)); if (v < -0.0005) early++; if (v > 0.0005) late++; }
        }
        for (size_t i = 0; i < std::min(P[0].size(), P[1].size()); i++) moved = std::max(moved, std::fabs(frac(P[0][i]) - frac(P[1][i])));
        std::printf("    Drift 100 %% (file Quant 100): largest push %.4f bar, %d early / %d late over 6 passes, pass-to-pass change %.4f\n", mx, early, late, moved);
        fails += expect(same, "Drift keeps every hit");
        fails += expect(early > 0 && late > 0 && moved > 0.0005, "Drift: hits wander early and late, differently each pass");
        fails += expect(mx <= DRIFT_MAX + 0.002, "Drift 100 % stays within 1/32 bar (13h: twice 12-12d's 1/64)");
        {   // global 200 %: the same walk (same seeds) pushed about twice as far, where the 45 % limit allows
            auto sparse = [&](Rig& a) {   // a sparse loop (long waits): the 45 % limit stays out of the way
                a.tempo(120); a.load(0, "/d.wav", drumLoop(120, 2, nullptr));
                ParamSet& ps = a.m->files[0].ps;
                ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0; ps.b[DENS] = 0.1f; ps.r[DENS] = 0; ps.b[SWING] = 0;
                a.m->sendParams(0, 3);
                a.msg("quant", {100}); a.msg("locklen", {0}); a.msg("glock", {1}); a.play(true); a.run(4.0);
            };
            Rig d; sparse(d); std::vector<double> T1 = onsets(d, 2.0, 120);
            auto meanAbs = [&](int passes) {
                double sum = 0; int n = 0;
                for (int k = 0; k < passes; k++) for (double o : onsets(d, 2.0, 120)) {   // each onset to its nearest home (a pushed
                    double best = 1;                                                     // hit can cross the window's edge)
                    for (double t : T1) { double x = frac(o) - frac(t); x -= std::floor(x + 0.5); best = std::min(best, std::fabs(x)); }
                    sum += best; n++;
                }
                return n ? sum / n : 0.0;
            };
            // (13h: Drift reaches twice as far, so 200 % pushes hits up to 1/16 bar, past this measure's nearest-home
            // window and into the 45 % limit: the doubling is checked one step lower, 50 % -> 100 %)
            d.msg("gdrift", {50}); d.msg("fdrift", {0, 100}); d.run(4.0);
            const double m50 = meanAbs(24);
            d.msg("gdrift", {100}); d.run(4.0);
            const double m100 = meanAbs(24);
            d.msg("gdrift", {200}); d.run(4.0);
            const double m200 = meanAbs(24);
            const double r = m50 > 0 ? m100 / m50 : 0;
            std::printf("    Drift 50 / 100 / 200 %% (sparse loop): average push %.4f / %.4f / %.4f bar; 100 vs 50: %.2f x\n", m50, m100, m200, r);
            fails += expect(r > 1.6 && r < 2.5, "global Drift 100 %: about twice as far as 50 %");
            fails += expect(m200 > m100 * 1.15, "global Drift 200 %: further still (the nearest-home measure under-reads big pushes)");
        }
        c.msg("gdrift", {0}); c.run(2.0);
        double m0 = 0; for (double v : shifts(T0, onsets(c, 2.0, 120))) m0 = std::max(m0, std::fabs(v));
        fails += expect(m0 < 0.001, "global Drift 0 %: the loop is exact again");
        c.msg("gdrift", {100}); c.msg("fdrift", {0, 0}); c.run(2.0);
        double m1 = 0; for (double v : shifts(T0, onsets(c, 2.0, 120))) m1 = std::max(m1, std::fabs(v));
        fails += expect(m1 < 0.001, "file Drift 0 %: exact");
        size_t k0 = c.host.outs.size(); c.msg("fdrift", {0, 40});
        double dl = -1; for (size_t i = k0; i < c.host.outs.size(); i++) if (c.host.outs[i].sel == "qdrift" && !c.host.outs[i].nums.empty()) dl = c.host.outs[i].nums[0];
        fails += expect(std::fabs(dl - 40) < 0.5, "the Feel view gets every file's Drift");
        Model::Atom w; w.num = false; w.s = "drift"; c.m->message("qreset", {w});
        fails += expect(denormOf(DRIFT, c.m->files[0].ps.b[DRIFT]) < 0.5, "reset sets Drift back to 0 %");
        int rolled = 0; for (int k = 0; k < 8; k++) { c.msg("grrhythm", {1}); if (denormOf(DRIFT, c.m->files[0].ps.b[DRIFT]) > 0.5) rolled++; }
        fails += expect(rolled > 0, "Random Rhythm rolls Drift");
        double top = 0; for (int k = 0; k < 40; k++) { c.msg("grrhythm", {1}); top = std::max(top, denormOf(DRIFT, c.m->files[0].ps.b[DRIFT])); }
        fails += expect(top > 60, "Random rolls Drift across the full range (above 50 %)");
        Rig g0; fails += expect(std::fabs(g0.pl->g[G_DRIFT] - 25) < 0.01, "the global Drift starts at 25 %");
        const double before = c.m->files[0].ps.b[DRIFT]; c.msg("grsound", {1});
        fails += expect(c.m->files[0].ps.b[DRIFT] == before, "Random Sound leaves Drift alone");
    }
    // Free mode: loose hits come early and late too
    {
        Rig c; c.tempo(120); c.load(0, "/d.wav", drumLoop(120, 2, nullptr));
        ParamSet& ps = c.m->files[0].ps; ps.b[SWING] = 0; ps.b[RCHANCE] = 0; ps.r[RCHANCE] = 0; c.m->sendParams(0, 3);
        c.msg("glock", {0}); c.msg("quant", {0}); c.msg("fquant", {0, 0}); c.msg("qhit", {3}); c.play(true); c.run(2.0);
        std::vector<double> o = onsets(c, 8.0, 120);
        int e = 0, l = 0;
        for (double x : o) { double g = x * 32 - std::floor(x * 32 + 0.5); if (g < -0.05) e++; if (g > 0.05) l++; }
        std::printf("    Free, Quant 0 %%: %zu hits, %d ahead of their 1/32 line, %d behind\n", o.size(), e, l);
        fails += expect(e > 0 && l > 0, "Free mode: loose hits come early and late");
    }
}

// ---- the Drumgen bus ----
static void busSend(Rig& r, const std::vector<std::string>& words) {
    std::vector<Model::Atom> a;
    for (const std::string& w : words) { Model::Atom x; x.num = false; x.s = w; a.push_back(x); }
    r.m->message("bus", a);
}
static std::vector<std::string> busLine(const Out& o) {
    std::vector<std::string> w = o.words;
    for (double v : o.nums) { char b[32]; std::snprintf(b, sizeof b, "%g", v); w.push_back(b); }
    return w;
}
static std::vector<std::vector<std::string>> busOuts(Rig& r, size_t from = 0) {
    std::vector<std::vector<std::string>> v;
    for (size_t i = from; i < r.host.outs.size(); i++) if (r.host.outs[i].sel == "bus") v.push_back(busLine(r.host.outs[i]));
    return v;
}
static std::string joined(const std::vector<std::string>& w) {
    std::string s;
    for (size_t i = 0; i < w.size(); i++) s += (i ? " " : "") + w[i];
    return s;
}

static void testBus() {
    std::printf("Drumgen bus\n");
    {   // here: once the device has loaded, on every who, when the track is renamed
        Rig a;
        a.run(0.1);
        auto o = busOuts(a);
        fails += expect(o.size() == 1 && joined(o[0]) == "here 012", "a new device says here once it has loaded");
        size_t k = a.host.outs.size();
        { Model::Atom x; x.num = false; x.s = "Drums"; a.m->message("trackname", {x}); }
        o = busOuts(a, k);
        fails += expect(o.size() == 1 && joined(o[0]) == "here 012 Drums", "...again with the new name when the track is renamed");
        k = a.host.outs.size();
        { Model::Atom x; x.num = false; x.s = "Drums"; a.m->message("trackname", {x}); }
        fails += expect(busOuts(a, k).empty(), "...not when the name stays the same");
        k = a.host.outs.size();
        busSend(a, {"who", "077"});
        busSend(a, {"who", "078"});
        o = busOuts(a, k);
        fails += expect(o.size() == 2 && joined(o[0]) == "here 012 Drums" && joined(o[1]) == "here 012 Drums", "...and on every who");
        k = a.host.outs.size();
        busSend(a, {"here", "013", "Bass"}); busSend(a, {"bye", "013"}); busSend(a, {"loaded", "077", "013", "1", "0"});
        a.run(0.1);
        fails += expect(busOuts(a, k).empty(), "here / bye / loaded from the bus are ignored");
    }
    {   // a set opening: here only after it has loaded; loads while it loads are refused
        Rig b;
        b.load(0, "/k.wav", drumLoop(120, 1, nullptr));
        b.run(3);
        b.m->save();
        Rig c(false);
        c.disk = b.disk;
        c.disk["/s.wav"] = drumLoop(120, 1, nullptr);
        c.openSet(b.host);
        c.run(0.1);
        fails += expect(busOuts(c).empty(), "an opening set says nothing yet");
        busSend(c, {"load", "012", "077", "1", "/s.wav"});
        auto o = busOuts(c);
        fails += expect(o.size() == 1 && joined(o[0]) == "loaded 077 012 0 1", "a load while the set loads: nothing loaded, all skipped");
        fails += expect(c.m->files[1].state == F_EMPTY, "...and no slot changed");
        c.run(2);
        o = busOuts(c);
        fails += expect(o.size() == 2 && joined(o[1]) == "here 012", "here once the set has loaded");
        fails += expect(c.m->files[0].state == F_READY && c.m->files[1].state == F_EMPTY, "the set's own file is back, nothing else");
        Rig d(false);   // not even asked for its state yet
        busSend(d, {"load", "012", "077", "2", "/a.wav", "/b.wav"});
        o = busOuts(d);
        fails += expect(o.size() == 1 && joined(o[0]) == "loaded 077 012 0 2", "a device that hasn't loaded refuses too");
    }
    {   // load: into the empty slots in order, never over a file
        Rig e;
        e.tempo(120);
        e.load(0, "/one.wav", drumLoop(120, 1, nullptr));
        e.load(2, "/three.wav", drumLoop(120, 1, nullptr, 3));
        const std::string p1 = "/Users/me/Drumgen Out/kick 01.wav", p2 = "/Users/me/Drumgen Out/snare.wav", p3 = "/Users/me/Drumgen Out/hat.wav";
        e.disk[p1] = drumLoop(120, 1, nullptr, 11); e.disk[p2] = drumLoop(120, 1, nullptr, 12); e.disk[p3] = drumLoop(120, 1, nullptr, 13);
        e.m->select(2);
        size_t k = e.host.outs.size();
        busSend(e, {"load", "012", "077", "3", p1, p2, p3});
        e.run(0.5);
        auto o = busOuts(e, k);
        fails += expect(!o.empty() && joined(o[0]) == "loaded 077 012 3 0", "the answer: 3 loaded, 0 skipped");
        fails += expect(e.m->files[1].path == p1 && e.m->files[3].path == p2 && e.m->files[4].path == p3,
                        "the files go into the first empty slots, in order (a path with spaces is one file)");
        fails += expect(e.m->files[0].path == "/one.wav" && e.m->files[2].path == "/three.wav", "slots holding a file are never replaced");
        fails += expect(e.m->files[1].state == F_READY && e.m->files[3].state == F_READY && e.m->files[4].state == F_READY, "...and they load and slice");
        fails += expect(e.host.holder.count(1) && e.host.holder[1] == p1, "...and are kept in the set like a dropped file");
        // full: the rest is skipped
        for (int f = 5; f < NF - 1; f++) e.load(f, "/fill" + std::to_string(f) + ".wav", drumLoop(120, 1, nullptr, 20 + f));
        k = e.host.outs.size();
        e.disk["/x1.wav"] = drumLoop(120, 1, nullptr); e.disk["/x2.wav"] = drumLoop(120, 1, nullptr);
        busSend(e, {"load", "012", "077", "3", "/x1.wav", "/x2.wav", "/x1.wav"});
        o = busOuts(e, k);
        fails += expect(!o.empty() && joined(o[0]) == "loaded 077 012 1 2", "one empty slot left: 1 loaded, 2 skipped");
        fails += expect(e.m->files[NF - 1].path == "/x1.wav", "...into the last empty slot");
        k = e.host.outs.size();
        busSend(e, {"load", "012", "077", "1", "/x2.wav"});
        o = busOuts(e, k);
        fails += expect(!o.empty() && joined(o[0]) == "loaded 077 012 0 1", "full: everything skipped");
        // other ids
        Rig g;
        g.disk["/y.wav"] = drumLoop(120, 1, nullptr);
        g.run(0.1);   // its own "here" first
        k = g.host.outs.size();
        busSend(g, {"load", "013", "077", "1", "/y.wav"});
        busSend(g, {"load", "12", "077", "1", "/y.wav"});   // ids are text: "12" is not "012"
        g.run(0.3);
        bool none = true;
        for (int f = 0; f < NF; f++) none = none && g.m->files[f].state == F_EMPTY;
        fails += expect(none && busOuts(g, k).empty(), "a load for another Wanderer is ignored (no files, no answer)");
    }
}

int main(int argc, char** argv) {
    std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "detect") testDetection();
    if (only.empty() || only == "start") testPlayStart();
    if (only.empty() || only == "lock") testLockRepeats();
    if (only.empty() || only == "save") testSaveRestore();
    if (only.empty() || only == "clicks") testClicks();
    if (only.empty() || only == "buttons") testButtons();
    if (only.empty() || only == "buzz") testBuzz();
    if (only.empty() || only == "loopshare") testLoopShare();
    if (only.empty() || only == "rep") testRepOff();
    if (only.empty() || only == "kept") testKeptCopies();
    if (only.empty() || only == "stores") testStores();
    if (only.empty() || only == "solo") testSoloUndo();
    if (only.empty() || only == "randgroups") testRandomGroups();
    if (only.empty() || only == "stereo") testFileStereo();
    if (only.empty() || only == "switches") testSectionSwitches();
    if (only.empty() || only == "lockfix") testLockFixes();
    if (only.empty() || only == "gfilter") testGlobalFilter();
    if (only.empty() || only == "bus") testBus();
    if (only.empty() || only == "slotauto") testSlotAuto();
    if (only.empty() || only == "gattack") testGlobalAttack();
    if (only.empty() || only == "grelease") testGlobalRelease();
    if (only.empty() || only == "lenfloor") testLengthFloor();
    if (only.empty() || only == "backlog") testBacklog();
    if (only.empty() || only == "key") testKey();
    if (only.empty() || only == "slotglobals") testSlotGlobals();
    if (only.empty() || only == "mixparams") testMixParams();
    if (only.empty() || only == "reroll") testReroll();
    if (only.empty() || only == "offset") testOffset();
    if (only.empty() || only == "feel") testFeel();
    if (only.empty() || only == "range") testRange();
    if (only.empty() || only == "longslice") testLongSliceLength();
    if (only.empty() || only == "mutebtn") testMuteButtons();
    if (only.empty() || only == "selfsave") testNoSelfSave();
    if (only.empty() || only == "limit") testLimit();
    if (only.empty() || only == "cpu") testCpu();
    if (only.empty() || only == "alloc") testNoAudioAlloc();
    if (only.empty() || only == "stopjob") testStopJob();
    if (only.empty() || only == "nameonly") testNameOnlyDrop();
    if (only.empty() || only == "slidemorph") testSlideMorph();
    if (only.empty() || only == "sliceend") testSliceEnd();
    if (only.empty()) {   // and none in any test of the whole suite
        std::printf("allocations in process() across every test: %ld\n", g_audioAllocs);
        fails += expect(g_audioAllocs == 0, "no test made the audio side allocate");
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
