// render_hash.cpp — renders three fixed scenes (8 files, Random, Comp, Limit, Attack, Filter) and prints one hash of
// every output sample. Run it before and after a change that must not alter the sound: the hash must not move.
//   g++ -std=c++17 -O2 -o render_hash render_hash.cpp -lpthread && ./render_hash
#include <cstring>
#include "harness.h"
using namespace test; using namespace wnd;
int fails = 0;   // (harness.h expects it)
int main() {
    uint64_t h = 1469598103934665603ULL;
    for (int scene = 0; scene < 3; scene++) {
        Rig a; a.keep = true; a.tempo(100 + 20 * scene);
        for (int f = 0; f < 8; f++) a.load(f, "/d" + std::to_string(f) + ".wav", f % 2 ? sine(60 + 30 * f, 3, 0.5) : drumLoop(120, 2, nullptr));
        a.m->rng.reseed(11 + scene); a.msg("grand");
        a.msg("limit", {scene == 0 ? 0.0 : scene == 1 ? 10.0 : 85.0});
        a.msg("comp", {40.0 * scene}); a.msg("gattack", {scene == 2 ? 60.0 : 0.0}); a.msg("gfilter", {scene == 1 ? -40.0 : 0.0});
        a.play(true); a.run(6); a.msg("grand"); a.run(4); a.play(false); a.run(0.5);
        for (size_t i = 0; i < a.L.size(); i++) { float x = a.L[i], y = a.R[i]; uint32_t u, w; std::memcpy(&u, &x, 4); std::memcpy(&w, &y, 4); h = (h ^ u) * 1099511628211ULL; h = (h ^ w) * 1099511628211ULL; }
        std::printf("scene %d: %zu samples\n", scene, a.L.size());
    }
    std::printf("hash %016llx\n", (unsigned long long)h);
}
