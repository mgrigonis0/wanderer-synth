# Wanderer — Handoff

_Last updated: 2026-11-06_

## What it does
A Max for Live instrument (Live 11 / Max 8, Intel Mac). Up to 16 audio files are sliced (Hits or Notes detection);
each file's stochastic clock plays its slices in time with Live (Free) or repeats a captured/generated loop (Lock).
Per-file settings have a value, a per-hit range (outer ring, scaled by Chaos) and a mode (fixed / rnd / walk), and
per-section switches. Random (All / Sound / Rhythm, a slot panel choosing which files they touch), Macro, Mutate,
8 memory slots with Slide (automatable), Quant, Allow switches, Solo/Mute, Undo, a Mix view, live global Length /
Attack / Filter, an output chain (Even, Comp, Stereo, Volume, Limit), two fold tabs, and the Drumgen bus.

## Current state
- Build **2026-11-06a** (Max window: `wanderer~ 2026-11-06a (engine) ready`, `wanderer: patch 2026-11-06a`). Offline
  tests all pass, 0 warnings. Device 169 px tall: 1270 px as dragged in (slot panel folded), 1331 open, 1024 both folded.
  11-06a: global **Attack** knob (Groove, 4th of 5 columns; approved mockup `design/ui-29-mockup.html`), automatable
  **Slot** parameter, Random rolls Length 15–100 % on its own, Quant no longer shortens fade-ins, two click fixes
  (loop crossfade at the file's edges, 10 ms minimum read region).
- **The user reports everything up to 2026-10-28a working in Live.** Not yet tested in Live: 11-06a; 28a against a
  real Drumgen if not done. Very long sessions (hours).

## Structure
- `source/engine/` (header-only C++17, no Max deps): `params.h` (`PDEF`, `TABS`), `types.h` (slice table, loops,
  rings, globals `G_*`), `player.h` (audio thread: clock, Lock, bursts, 6 voices × tape/grain, SVF, comp, limiter),
  `analysis.h` (Hits/Notes), `model.h` (main thread: files, Random, patterns, memory, Mutate, Solo, Undo, load/save,
  bus), `state.h`, `version.h`.
- `source/projects/wanderer_tilde/wanderer_tilde.cpp`: Max wrapper (buffers `---w1..16`, slicing worker thread,
  `persistFile`, info outlet 2, store outlet 3). CMake + `.github/workflows/wanderer.yml`: tests, universal Mac build,
  release zip `wanderer-latest`.
- `Wanderer/`: shipped folder. Views `wanderer.page.js`, `.wave.js`, `.files.js`, `.memory.js`, `.gr.js`, `.rsel.js`;
  `wanderer.collapse.js` (both folds), `wanderer.drop.js`. `Wanderer.amxd/.maxpat` come from `tools/build_device.py`
  (never hand-edit; reads `version.h`; layout constants at "layout (1x)", panel order `ORDER`, Clear-all list `GSET`).
- `tools/tests/` (`harness.h`, `engine_test.cpp`): `g++ -std=c++17 -O2 -o engine_test engine_test.cpp -lpthread`;
  `./engine_test <group>` (e.g. `clicks`, `slotauto`, `gattack`, `lenfloor`, `gfilter`, `bus`), none runs all.
- `design/`: approved mockups, newest `ui-29-mockup.html` (Attack). Fold tabs are not drawn (14 px strips, `<` / `>`).
- Flow: `phasor~ 1n @lock 1` → `wanderer~ ---wnd` → `plugout~`. Controls → `prepend <name>` → wanderer~.
  Outlet 2 → every view, `[route fstate cleararm gset relink undo]` and `[route bus]`.
- Saving: outlet 3 → `[route getstate st0 … st8]`; 9 hidden `[pattr st<k>]`; store 0 = `writeState`, 1–8 = one
  memory slot each (`writeSlot`).

## Parameters
Per file: tabs clock, slice, play, pitch, env, filter, repeat, grain, detect (`PDEF`; page layout `PAGES` in
`wanderer.page.js`), Mix VOL / MSTEREO, switches SWPLAY…SWGRAIN. Global Live parameters: Quant, Density, Length,
Attack, Filter, Quant To, Lock Mode, Lock Bars, Macro, Chaos, Mutate, Pitch, Scale, Allow ×6, Random all / Sound /
Rhythm + Depths, Clear all, Undo, Slide, Store, Clear Slot, **Slot** (– / 1–8, not drawn), Detect Sens / Min Len /
Method, Even, Comp, Stereo, Volume, Limiter, Drop, Page Folded, Random Slots Folded, State and Mem 1–8 (hidden blobs).

## Decisions (and why)
- C++ engine, not gen~ (gen~ compiled silently to zero; C++ is tested offline). One object for all 16 files.
- Model on the main thread, player on the audio thread, rings between; no allocation on the audio thread.
- Saving = 9 stores (a full session ~67 000 numbers, one Max message 32 767). Load asks at 0/300/800 ms, "new device"
  at 1.5 s; own echo skipped; nothing saved or loaded (drops, bus loads, Slot) while `settling()`.
- Slot automation: memory cell click → "slotclick i" (recall with Undo) → `live.menu` "Slot" gets i+1 (so armed
  automation records clicks) → its echo "aslot" is skipped → "slotclickdone" clears the skip (Live may send no echo
  for an unchanged value). "aslot" from Live = `recall(i, fromAuto)`: no Undo step (a clip can't flush the user's
  Undo), empty slot ignored (selection stays). Slot is not in `bang_at_init`. Clicking during playback of an
  envelope overrides it (Live's normal Re-enable Automation).
- Global Attack (`G_GATT`, "gattack" −100..100): per hit in `startVoice` after the file's own Attack + range; right:
  `nat += (1 s − nat)·g²` (+10 % ≈ 10 ms, +50 % ≈ 250 ms), left: scaled toward 3 ms; the existing squeeze keeps it
  inside the hit. Env switched off = untouched (like Filter). Clear all → 0.
- Quant only decides where hits start (grid, swing out, start snapped to the transient); it does not touch fade-ins
  (the user's rule; it used to cap attacks at 15 ms).
- Random: Start and Gate share one "how much is heard" budget (rarely both short); Length is rolled on its own,
  evenly 15–100 % (`PDEF[LENGTH].rlo`), about 3 in 10 under 40 %. Loop on in ~1 roll of 5. Detect never rolled.
  Groups: Rhythm = clock + repeat, Sound = slice, play, pitch, env, filter, grain; All/Rhythm re-draw locked loops.
- Loops: the end crossfades into what precedes the loop start; a loop at the file's very start (reversed: very end)
  has nothing there, so it wraps first and fades the start in from where the end would have continued (`v.wrapped`).
- A hit reads at least 10 ms of the file (or the rest of its slice): shorter was a blip between the 2 ms edge fades.
- Global Filter / Length / Attack are live controls, never saved in slots; per-file Pitch off also blocks global Pitch.
- Section switches and MSTEREO are last in `PDEF` so older sets open with everything on / 100 %. Switches take no
  random draw in the player, so random streams stay put. Page view: a filled square = on, outline = off; a selected
  tab whose section is off is muted (colour at 35 %, coloured border) instead of filled, because on the filled tab the
  dark square vs dark outline couldn't be told apart (`design/ui-switch-mockup.html`).
- Undo (8 steps, not saved): before any Random, Init and a clicked slot recall; never files or slicing.
- Mute / Solo send "fmuteflip" / "fsoloflip"; the engine answers "fstate" (a switch sending its own on/off fell out
  of step in Live). Solo saved with the set, not in slots.
- Drumgen bus `drumgen_wanderer_bus` (the one CONVENTIONS exception): `[r] → [prepend bus] → wanderer~`, outlet 2
  `[route bus] → [s]`; `who` → `here <id> <track name>`; `load` fills empty slots only, answers `loaded`; `bye` on free.
- Dropped names: `live.drop` hands a TEMP name; `wanderer.drop.js` resolves it; copied to `~/Music/Wanderer Samples/`.
- Limit: 0 off; ≤ 10 a −0.3 dB catch; up to +18 dB drive, tanh from 75; 2 ms lookahead. Named "Limiter".
- Fades S-shaped (≥ 3 ms attack, 4 ms release, 5 ms cut). Hits = plain + brightened energy; Notes = spectral flux.
- UI: section panels only (`background 1`). Cells: Files/Detect 44, Groove/Shape 36 (`MC`), Out/Memory 34; Groove
  five columns (Quant, Density, Length, Attack, Filter) over three full-width selector rows.
- Folds: `wanderer.collapse.js` finds boxes by position (no renaming), moves them and sends `setwidth` to
  `live.thisdevice` (the only thing that resizes a device in Live). The patch file is always the expanded layout.

## Rejected approaches
- A dict (or its name) in the pattr, box-level-only `parameter_enable` on a pattr: Live saves an empty blob / a name.
- One store for everything: over Max's message limit. FluCoMa: extra install, queue stuck in long sessions.
- 16 hidden `live.drop` holders fed with `set`; resolving drops in the external: neither worked in Live.
- A full-size background panel (drawn over every control). Random buttons inside Groove/Shape (no room at 169 px).
- Collapsing by `devicewidth` (Live ignores it); renaming boxes to script them (risks parameter names).
- Lowering only Random's Length floor inside the shared Start/Length/Gate budget: Length stayed long (2 in 400 rolls
  under 40 %).

## Known issues
- Old sets (15k/15l, legacy device) open as a new device. Live's undo of a save step is not followed.
- Random file (strip under the waveform): Info says it uses Random All's depth, but `randomFile` uses `depth[1]`,
  which no control sets (always 100 %). Fix the text or wire it to All's depth (ask first).

## Next step
Live test 11-06a: drag in a fresh copy (1270 px wide). Attack: +30 % softens a kick, +100 % swells, −100 % on a file
with a slow Attack makes it snap, a file with Env off doesn't change, Clear all → 0. Slot: store slots 1 and 3, draw
the Slot envelope in a clip (1 → 3 → –), play: settings follow, with Slide; Undo stays greyed / unchanged; arm
automation and click cells: the clicks are recorded; reopen the set: nothing is recalled on load. Random a few times:
some files come out short as a whole. Listen for clicks on looped hits. Switch off the selected tab's section: the tab turns muted with an outline. Then whatever the user wants next.
