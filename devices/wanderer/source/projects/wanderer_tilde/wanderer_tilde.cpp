// wanderer~ — Max wrapper around the Wanderer engine (one object per device: all 16 files live inside it).
//
// Argument: the device prefix (the patch writes "wanderer~ ---", Live turns --- into a per-device number).
//   Every name the object uses starts with it, so two Wanderers never share anything.
// Inlet: signal = bar phase (phasor~ 1n @lock 1); messages = every control (see Model::message), plus
//   init                     the device finished loading (live.thisdevice): pull the saved state
//   loaded <slot 0..15>      a buffer~ finished reading
//   statelist <k> <numbers>  what hidden store k ([pattr st<k>]) holds: its answer to getstate, or its echo
// Outlets: 0 left audio, 1 right audio, 2 info for the patch and the views:
//   files/flocks/fmutes/sel/fstate, wave/wstarts/wen/ww, tab/pb/pr/pm/pv, slots, misc, status, hit, meter,
//   cleararm, gset <name> <value>, relink
// 3 the stores (Saving in the Live set): getstate (bang every store), st<k> <numbers> (put this list into store k)
// The Drumgen bus (Max name "drumgen_wanderer_bus", shared by every Drumgen and Wanderer on purpose):
//   in  "bus <message>" ([r drumgen_wanderer_bus] -> [prepend bus]): who / load, see Model::busMessage
//   out "bus here|loaded ..." on outlet 2 -> [route bus] -> [s drumgen_wanderer_bus]; "bye <id>" straight to the
//   receivers when the object is freed. Our id is the prefix below (what Live put in place of "---").
#include "ext.h"
#include "ext_obex.h"
#include "ext_buffer.h"
#include "ext_path.h"
#include "z_dsp.h"

#include "../../engine/model.h"
#include "../../engine/version.h"

#include <condition_variable>
#include <cstdlib>
#include <sys/stat.h>
#include <cstdio>
#include <deque>
#include <fstream>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace wnd;

struct t_wanderer;

struct Job { int f; int gen; SliceJob job; std::vector<float> mono; double sr; };
struct Done { int f; int gen; SliceResult res; };

struct Worker {
    std::thread th;
    std::mutex m;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::deque<Done> done;
    bool quit = false;
    int busyF = -1;                     // the slot being sliced now (-1: none)
    std::atomic<bool> stop{false};      // stops the running job (13f): device deleted, or a newer job for its slot
};

class Glue : public Host {
public:
    t_wanderer* x;
    explicit Glue(t_wanderer* o) : x(o) {}
    void ui(const Out& o) override;
    void loadBuffer(int f, const std::string& path, bool now) override;
    void clearBuffer(int f) override;
    void analyze(int f, int gen, const SliceJob& job) override;
    void askRelink(int f) override;
    void requestState() override;
    void storeState(int k, const std::vector<double>& v) override;
    bool fileExists(const std::string& path) override;
    void log(const std::string& t) override;
    std::string persistFile(int f, const std::string& name) override;
};

struct t_wanderer {
    t_pxobject ob;
    Player* pl;
    Model* model;
    Glue* glue;
    std::recursive_mutex* mx;
    Worker* wk;
    void* infoOut;
    void* storeOut;
    float* blk;                    // perform's work buffers (BLK each: phase, left, right), made once in new
    void* tickClock;
    t_symbol* prefix;
    t_symbol* bufName[NF];
    t_symbol* loadName[NF];
    t_buffer_ref* bref[NF];
    t_buffer_obj* locked[NF];
    std::string* pendingPath;      // NF entries: a load waiting for the voices to fade
    double* pendingAt;
    double* loadDeadline;
    double meterAt;
    long meterShown;   // the gain reduction last sent, in quarter dB (-1: none yet)
};

static const long BLK = 4096;   // perform works in blocks of at most this many samples (never allocates)

static t_class* s_class = nullptr;

static double now_ms() { return systimer_gettime(); }

// ---------------------------------------------------------------------------------------------------
static void worker_run(t_wanderer* x) {
    Worker* w = x->wk;
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> lk(w->m);
            w->cv.wait(lk, [w] { return w->quit || !w->jobs.empty(); });
            if (w->quit) return;
            j = std::move(w->jobs.front());
            w->jobs.pop_front();
            w->busyF = j.f;
            w->stop.store(false);
        }
        Analysis an;
        an.mono.swap(j.mono);
        an.sr = j.sr;
        Done d;
        d.f = j.f; d.gen = j.gen;
        d.res = runSliceJob(an, j.job, &w->stop);
        std::lock_guard<std::mutex> lk(w->m);
        w->busyF = -1;
        if (d.res.stopped) continue;   // a newer job for this slot follows, or the device is going
        // a newer job for the same slot makes this result stale; the model checks the generation too
        w->done.push_back(std::move(d));
    }
}

// ---------------------------------------------------------------------------------------------------
void Glue::ui(const Out& o) {
    std::vector<t_atom> a;
    a.reserve(o.nums.size() + 1);
    t_atom t;
    if (o.sel == "gset") { atom_setsym(&t, gensym(o.str.c_str())); a.push_back(t); }
    for (const std::string& w : o.words) { atom_setsym(&t, gensym(w.c_str())); a.push_back(t); }   // ids stay text ("012")
    const bool counts = o.sel == "bus";
    for (double v : o.nums) { if (counts) atom_setlong(&t, (t_atom_long)v); else atom_setfloat(&t, v); a.push_back(t); }
    if (o.sel != "gset" && !o.str.empty()) { atom_setsym(&t, gensym(o.str.c_str())); a.push_back(t); }
    outlet_anything(x->infoOut, gensym(o.sel.c_str()), (short)a.size(), a.data());
}

static void start_load(t_wanderer* x, int f, double ms);

void Glue::loadBuffer(int f, const std::string& path, bool now) {
    // the player fades the slot's voices first (C_SILENCE); the buffer is replaced 30 ms later. A file Live hands over
    // by name only (a TEMP-... copy) is read at once: Live keeps only its latest copy (13h, three files dropped together)
    x->pendingPath[f] = path;
    x->pendingAt[f] = now_ms() + 30;
    if (now) start_load(x, f, now_ms());
}

void Glue::clearBuffer(int f) {
    x->pendingPath[f].clear();
    x->pendingAt[f] = -1;
    x->loadDeadline[f] = -1;
    t_object* r = (t_object*)x->loadName[f]->s_thing;
    if (r) { t_atom a; atom_setlong(&a, 1); typedmess(r, gensym("sizeinsamps"), 1, &a); }
}

void Glue::analyze(int f, int gen, const SliceJob& job) {
    Job j;
    j.f = f; j.gen = gen; j.job = job;
    t_buffer_obj* b = buffer_ref_getobject(x->bref[f]);
    if (!b) return;
    const long frames = (long)buffer_getframecount(b);
    const long ch = (long)buffer_getchannelcount(b);
    j.sr = buffer_getsamplerate(b);
    if (!(j.sr > 0)) j.sr = 44100;
    float* s = buffer_locksamples(b);
    if (!s || frames <= 0 || ch <= 0) { if (s) buffer_unlocksamples(b); return; }
    j.mono.resize((size_t)frames);
    for (long i = 0; i < frames; i++) {
        double m = 0;
        for (long c = 0; c < ch; c++) m += s[i * ch + c];
        j.mono[(size_t)i] = (float)(m / ch);
    }
    buffer_unlocksamples(b);
    {
        std::lock_guard<std::mutex> lk(x->wk->m);
        for (auto it = x->wk->jobs.begin(); it != x->wk->jobs.end();)   // an older job for this slot is obsolete
            it = it->f == f ? x->wk->jobs.erase(it) : it + 1;
        if (x->wk->busyF == f) x->wk->stop.store(true);   // and so is the one running now
        x->wk->jobs.push_back(std::move(j));
    }
    x->wk->cv.notify_one();
}

void Glue::askRelink(int f) {
    t_atom a; atom_setlong(&a, f);
    outlet_anything(x->infoOut, gensym("relink"), 1, &a);
}

void Glue::requestState() { outlet_anything(x->storeOut, gensym("getstate"), 0, nullptr); }

void Glue::storeState(int k, const std::vector<double>& v) {
    if (v.size() > STATE_MAX_NUMBERS) return;
    std::vector<t_atom> at(v.size());
    for (size_t i = 0; i < v.size(); i++) atom_setfloat(&at[i], v[i]);
    char sel[16];
    std::snprintf(sel, sizeof sel, "st%d", k);
    outlet_anything(x->storeOut, gensym(sel), (short)at.size(), at.data());
}

void Glue::log(const std::string& t) { object_post((t_object*)x, "%s", t.c_str()); }

// A file Max finds only by name (Live's TEMP-… copies) doesn't survive closing the set. Once it's in the buffer,
// the device keeps its own copy as a 32-bit float WAV in ~/Music/Wanderer Samples and uses that from then on.
static std::string sanitize(std::string n) {
    // Live's prefix "TEMP-655_3870941970_" is noise
    if (n.compare(0, 5, "TEMP-") == 0) {
        size_t a = n.find('_'), b = a == std::string::npos ? a : n.find('_', a + 1);
        if (b != std::string::npos) n = n.substr(b + 1);
    }
    const size_t dot = n.find_last_of('.');
    if (dot != std::string::npos) n.resize(dot);
    for (char& c : n) if (c == '/' || c == ':' || c == '\\') c = '-';
    return n.empty() ? std::string("sample") : n;
}

std::string Glue::persistFile(int f, const std::string& name) {
    const char* home = std::getenv("HOME");
    if (!home) return "";
    const std::string dir1 = std::string(home) + "/Music", dir = dir1 + "/Wanderer Samples";
    ::mkdir(dir1.c_str(), 0755);
    ::mkdir(dir.c_str(), 0755);
    t_buffer_obj* b = buffer_ref_getobject(x->bref[f]);
    if (!b) return "";
    const long frames = (long)buffer_getframecount(b), ch = (long)buffer_getchannelcount(b);
    const double sr = buffer_getsamplerate(b) > 0 ? buffer_getsamplerate(b) : 44100;
    if (frames <= 0 || ch <= 0) return "";
    const uint32_t dataBytes = (uint32_t)(frames * ch * 4);
    const std::string base = dir + "/" + sanitize(name);
    std::string path = base + ".wav";
    for (int k = 2; k < 1000; k++) {   // the same name and size already there: that's our copy from before
        struct stat st;
        if (::stat(path.c_str(), &st) != 0) break;
        if ((uint64_t)st.st_size == 44ull + dataBytes) { object_post((t_object*)x, "slot %d: using the kept copy %s", f + 1, path.c_str()); return path; }
        path = base + " " + std::to_string(k) + ".wav";
    }
    float* s = buffer_locksamples(b);
    if (!s) return "";
    std::ofstream o(path.c_str(), std::ios::binary);
    auto u32 = [&o](uint32_t v) { o.write((const char*)&v, 4); };
    auto u16 = [&o](uint16_t v) { o.write((const char*)&v, 2); };
    o.write("RIFF", 4); u32(36 + dataBytes); o.write("WAVE", 4);
    o.write("fmt ", 4); u32(16); u16(3); u16((uint16_t)ch); u32((uint32_t)sr); u32((uint32_t)(sr * ch * 4)); u16((uint16_t)(ch * 4)); u16(32);
    o.write("data", 4); u32(dataBytes);
    o.write((const char*)s, (std::streamsize)dataBytes);   // buffer~ is interleaved float32, as WAV wants it
    buffer_unlocksamples(b);
    o.close();
    if (!o) { object_error((t_object*)x, "slot %d: couldn't keep a copy at %s", f + 1, path.c_str()); return ""; }
    object_post((t_object*)x, "slot %d: kept a copy at %s", f + 1, path.c_str());
    return path;
}

// Live and Max give paths as "/Users/..." or "Macintosh HD:/Users/...": try the path, Max's native form,
// and the part after the volume name
bool Glue::fileExists(const std::string& path) {
    // a bare name (no folder) can only be judged by buffer~ itself: let it try (a failed load is reported then)
    if (path.find('/') == std::string::npos) return true;
    std::vector<std::string> tries{path};
    char native[MAX_PATH_CHARS];
    if (path_nameconform(path.c_str(), native, PATH_STYLE_NATIVE, PATH_TYPE_ABSOLUTE) == 0) tries.push_back(native);
    const size_t c = path.find(":/");
    if (c != std::string::npos) tries.push_back(path.substr(c + 1));
    for (const std::string& t : tries) {
        std::ifstream f(t.c_str(), std::ios::binary);
        if (f.good()) return true;
    }
    return false;
}

// the slot's buffer~ reads its file ("replace"); it reports through "loaded <slot>" (or the 8 s deadline)
static void start_load(t_wanderer* x, int f, double ms) {
    x->pendingAt[f] = -1;
    t_object* r = (t_object*)x->loadName[f]->s_thing;
    if (r) {
        t_atom a; atom_setsym(&a, gensym(x->pendingPath[f].c_str()));
        typedmess(r, gensym("replace"), 1, &a);
        x->loadDeadline[f] = ms + 8000;
    } else { object_error((t_object*)x, "buffer for slot %d is missing", f + 1); x->model->bufferLoaded(f, false, 0, 0); }
}

// ---------------------------------------------------------------------------------------------------
static void wnd_tick(t_wanderer* x) {
    const double ms = now_ms();
    {
        std::lock_guard<std::recursive_mutex> g(*x->mx);
        // buffer loads waiting for the voices to fade
        for (int f = 0; f < NF; f++) {
            if (x->pendingAt[f] >= 0 && ms >= x->pendingAt[f]) start_load(x, f, ms);
            if (x->loadDeadline[f] >= 0 && ms >= x->loadDeadline[f]) {   // the buffer never answered
                x->loadDeadline[f] = -1;
                x->model->bufferLoaded(f, false, 0, 0);
            }
        }
        // slicing results
        std::deque<Done> done;
        {
            std::lock_guard<std::mutex> lk(x->wk->m);
            done.swap(x->wk->done);
        }
        for (Done& d : done) x->model->analysisDone(d.f, d.gen, d.res);
        x->model->tick(ms);   // also: asking the stores again, "new device" after 1.5 s, saving
    }
    if (ms >= x->meterAt) {   // sent only when the bar would change (13f, RULEBOOK "send only what is visible")
        x->meterAt = ms + 40;
        const float g = x->pl->grNow.load();
        const long q = (long)std::lround((g > 0 ? g : 0) * 4.0);   // wanderer.gr.js redraws per quarter dB
        if (q != x->meterShown) {
            x->meterShown = q;
            t_atom m[4];
            atom_setfloat(m, g);
            atom_setfloat(m + 1, x->pl->lvlL.load());
            atom_setfloat(m + 2, x->pl->lvlR.load());
            atom_setfloat(m + 3, x->pl->tempoNow.load());
            outlet_anything(x->infoOut, gensym("meter"), 4, m);
        }
    }
    clock_fdelay(x->tickClock, 15.);
}

// ---------------------------------------------------------------------------------------------------
static std::string resolve_path(const std::string& in) {
    if (in.empty() || in == "none") return "";
    char name[MAX_PATH_CHARS], full[MAX_PATH_CHARS];
    if (in.find('/') != std::string::npos) {   // a path: Max style ("Macintosh HD:/...") or already native
        if (path_nameconform(in.c_str(), full, PATH_STYLE_NATIVE, PATH_TYPE_ABSOLUTE) == 0) return full;
        return in;
    }
    // a bare name: a full path if Max can tell one, else the name as it is (buffer~ finds it by name)
    std::snprintf(name, sizeof name, "%s", in.c_str());
    short vol = 0;
    t_fourcc type = 0;
    if (locatefile_extended(name, &vol, &type, nullptr, 0) == 0 && path_toabsolutesystempath(vol, name, full) == 0) return full;
    return in;
}

static void wnd_anything(t_wanderer* x, t_symbol* s, long argc, t_atom* argv) {
    std::vector<Model::Atom> a;
    for (long i = 0; i < argc; i++) {
        Model::Atom m;
        if (atom_gettype(argv + i) == A_SYM) { m.num = false; m.s = atom_getsym(argv + i)->s_name; }
        else m.d = atom_getfloat(argv + i);
        a.push_back(m);
    }
    // Live hands over a bare file name (a copy it keeps on Max's search path) or a Max-style path:
    // turn either into a full system path before the engine sees it
    if (s == gensym("slotfile") && a.size() > 1 && !a[1].num && a[1].s != "none")
        object_post((t_object*)x, "slot %d: Live returned %s", (int)a[0].d + 1, a[1].s.c_str());
    if ((s == gensym("drop") || s == gensym("relinkpath")) && !a.empty() && !a[0].num) {
        std::string full = resolve_path(a[0].s);
        if (full.empty()) {
            if (a[0].s != "none" && a[0].s != "bang") object_error((t_object*)x, "can't find the dropped file: %s", a[0].s.c_str());
            return;
        }
        object_post((t_object*)x, "loading %s", full.c_str());
        a[0].s = full;
    }
    // Drumgen: "bus load <wanderer id> <drumgen id> <n> <path 1> ... <path n>": each path as a drop's would be
    if (s == gensym("bus") && a.size() > 4 && !a[0].num && a[0].s == "load") {
        for (size_t i = 4; i < a.size(); i++) {
            if (a[i].num) continue;
            const std::string full = resolve_path(a[i].s);
            if (!full.empty()) a[i].s = full;
        }
    }
    std::lock_guard<std::recursive_mutex> g(*x->mx);
    x->model->message(s->s_name, a);
}

static void wnd_init(t_wanderer* x) {
    std::lock_guard<std::recursive_mutex> g(*x->mx);
    x->model->init(now_ms());   // asks the stores: each [pattr] answers through [prepend statelist <k>]
}

static void wnd_loaded(t_wanderer* x, long f) {
    if (f < 0 || f >= NF) return;
    { t_buffer_obj* bb = buffer_ref_getobject(x->bref[f]); object_post((t_object*)x, "slot %ld: %ld samples read", f + 1, bb ? (long)buffer_getframecount(bb) : 0L); }
    x->loadDeadline[f] = -1;
    t_buffer_obj* b = buffer_ref_getobject(x->bref[f]);
    long frames = b ? (long)buffer_getframecount(b) : 0;
    double sr = b ? buffer_getsamplerate(b) : 0;
    std::lock_guard<std::recursive_mutex> g(*x->mx);
    x->model->bufferLoaded((int)f, frames > 0, frames, sr);
}

static void wnd_int(t_wanderer* x, long v) { (void)x; (void)v; }      // pattr sends a bare 0 when nothing was saved
static void wnd_float(t_wanderer* x, double v) { (void)x; (void)v; }

// ---------------------------------------------------------------------------------------------------
static void wnd_perform64(t_wanderer* x, t_object*, double** ins, long numins, double** outs, long numouts, long n, long, void*) {
    if (numouts < 2) return;
    float* ph = x->blk;
    float* L = x->blk + BLK;
    float* R = x->blk + 2 * BLK;
    for (int f = 0; f < NF; f++) {
        x->locked[f] = nullptr;
        x->pl->src[f] = Source();
        t_buffer_obj* b = buffer_ref_getobject(x->bref[f]);
        if (!b) continue;
        float* s = buffer_locksamples(b);
        if (!s) continue;
        x->locked[f] = b;
        x->pl->src[f].data = s;
        x->pl->src[f].frames = (long)buffer_getframecount(b);
        x->pl->src[f].chans = (int)buffer_getchannelcount(b);
        x->pl->src[f].sr = buffer_getsamplerate(b);
        if (x->pl->src[f].chans < 1 || x->pl->src[f].frames < 2) x->pl->src[f].data = nullptr;
    }
    const double sr = sys_getsr();
    for (long o = 0; o < n; o += BLK) {
        const long m = n - o < BLK ? n - o : BLK;
        for (long i = 0; i < m; i++) ph[i] = numins > 0 ? (float)ins[0][o + i] : 0.f;
        x->pl->process(ph, L, R, (int)m, sr);
        for (long i = 0; i < m; i++) { outs[0][o + i] = L[i]; outs[1][o + i] = R[i]; }
    }
    for (int f = 0; f < NF; f++) if (x->locked[f]) buffer_unlocksamples(x->locked[f]);
}

static void wnd_dsp64(t_wanderer* x, t_object* dsp64, short*, double, long, long) {
    object_method(dsp64, gensym("dsp_add64"), x, wnd_perform64, 0, NULL);
}

static t_max_err wnd_notify(t_wanderer* x, t_symbol* s, t_symbol* msg, void* sender, void* data) {
    for (int f = 0; f < NF; f++) buffer_ref_notify(x->bref[f], s, msg, sender, data);
    return MAX_ERR_NONE;
}

static void wnd_assist(t_wanderer*, void*, long m, long a, char* s) {
    if (m == ASSIST_INLET) std::snprintf(s, 256, "(signal) bar phase, control messages");
    else {
        const char* t[4] = {"(signal) Left", "(signal) Right", "Info for the views and the patch", "To the hidden stores (saving)"};
        std::snprintf(s, 256, "%s", t[a < 0 ? 0 : (a > 3 ? 3 : a)]);
    }
}

static void* wnd_new(t_symbol*, long argc, t_atom* argv) {
    t_wanderer* x = (t_wanderer*)object_alloc(s_class);
    if (!x) return nullptr;
    dsp_setup((t_pxobject*)x, 1);
    x->storeOut = outlet_new((t_object*)x, NULL);   // outlets are made right to left: this one is outlet 3
    x->infoOut = outlet_new((t_object*)x, NULL);
    outlet_new((t_object*)x, "signal");
    outlet_new((t_object*)x, "signal");
    x->ob.z_misc |= Z_NO_INPLACE;

    // the patch writes "wanderer~ ---wnd": Live turns it into e.g. "012wnd"; the prefix is what replaced "---"
    // (kept as text, so "012" keeps its zeros and matches "buffer~ ---w1" -> "012w1")
    x->prefix = gensym("wnd");
    if (argc > 0 && atom_gettype(argv) == A_SYM) {
        std::string a = atom_getsym(argv)->s_name;
        if (a.size() >= 3 && a.compare(a.size() - 3, 3, "wnd") == 0) a.resize(a.size() - 3);
        x->prefix = gensym(a.c_str());
    }
    for (int f = 0; f < NF; f++) {
        char b[256];
        std::snprintf(b, sizeof b, "%sw%d", x->prefix->s_name, f + 1);
        x->bufName[f] = gensym(b);
        std::snprintf(b, sizeof b, "%sld%d", x->prefix->s_name, f + 1);
        x->loadName[f] = gensym(b);
        x->bref[f] = buffer_ref_new((t_object*)x, x->bufName[f]);
        x->locked[f] = nullptr;
    }
    x->pendingPath = new std::string[NF];
    x->pendingAt = new double[NF];
    x->loadDeadline = new double[NF];
    for (int f = 0; f < NF; f++) { x->pendingAt[f] = -1; x->loadDeadline[f] = -1; }
    x->mx = new std::recursive_mutex();
    x->pl = new Player();
    x->glue = new Glue(x);
    x->model = new Model(x->pl, x->glue);
    x->model->busId = x->prefix->s_name;   // our id on the Drumgen bus
    x->wk = new Worker();
    x->wk->th = std::thread(worker_run, x);
    x->meterAt = 0;
    x->meterShown = -1;
    x->blk = new float[3 * BLK]();
    x->tickClock = clock_new(x, (method)wnd_tick);
    clock_fdelay(x->tickClock, 50.);
    post("wanderer~ " WANDERER_VERSION " (engine) ready, device %s", x->prefix->s_name);
    return x;
}

static void wnd_free(t_wanderer* x) {
    {   // tell Drumgen this Wanderer is gone: straight to the bus's receivers (the patch may be half taken down by now)
        t_symbol* bus = gensym("drumgen_wanderer_bus");
        if (bus->s_thing && !NOGOOD(bus->s_thing)) {
            t_atom id;
            atom_setsym(&id, x->prefix);
            typedmess(bus->s_thing, gensym("bye"), 1, &id);
        }
    }
    dsp_free((t_pxobject*)x);
    clock_unset(x->tickClock);
    object_free(x->tickClock);
    {
        std::lock_guard<std::mutex> lk(x->wk->m);
        x->wk->quit = true;
        x->wk->stop.store(true);   // a long slicing job ends at its next step: deleting the device never waits for it
    }
    x->wk->cv.notify_one();
    if (x->wk->th.joinable()) x->wk->th.join();
    delete x->wk;
    for (int f = 0; f < NF; f++) object_free(x->bref[f]);
    x->pl->releaseAll();   // anything still queued between the threads, and what the player holds
    delete x->model;
    delete x->glue;
    delete x->pl;
    delete x->mx;
    delete[] x->pendingPath;
    delete[] x->pendingAt;
    delete[] x->loadDeadline;
    delete[] x->blk;
}

void ext_main(void*) {
    t_class* c = class_new("wanderer~", (method)wnd_new, (method)wnd_free, (long)sizeof(t_wanderer), 0L, A_GIMME, 0);
    class_addmethod(c, (method)wnd_dsp64, "dsp64", A_CANT, 0);
    class_addmethod(c, (method)wnd_assist, "assist", A_CANT, 0);
    class_addmethod(c, (method)wnd_notify, "notify", A_CANT, 0);
    class_addmethod(c, (method)wnd_init, "init", 0);
    class_addmethod(c, (method)wnd_loaded, "loaded", A_LONG, 0);
    class_addmethod(c, (method)wnd_int, "int", A_LONG, 0);
    class_addmethod(c, (method)wnd_float, "float", A_FLOAT, 0);
    class_addmethod(c, (method)wnd_anything, "anything", A_GIMME, 0);
    class_dspinit(c);
    class_register(CLASS_BOX, c);
    s_class = c;
}
