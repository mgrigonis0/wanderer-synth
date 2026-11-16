# Wanderer — Handoff

_Last updated: 2026-11-16_

## What it does
A Max for Live instrument (Live 11 / Max 8, Intel Mac). Up to 16 audio files are sliced (Hits or Notes detection);
each file's stochastic clock plays its slices in time with Live (Free) or repeats a captured/generated loop (Lock).
Per-file settings have a value, a per-hit range (outer ring, scaled by Chaos) and a mode (fixed / rnd / walk), and
per-section switches. Random (All / Sound / Rhythm, a slot panel choosing which files they touch), Macro, Mutate,
8 memory slots with Slide (automatable), Quant, Key mode (Key + Scale), Allow switches, Solo/Mute, Undo, a Mix
view, live global Length / Attack / Filter, an output chain (Even, Comp, Stereo, Volume, Limit), two fold tabs,
and the Drumgen bus.

## Current state
- Build **2026-11-16c** (Max window: `wanderer~ 2026-11-16c (engine) ready`, `wanderer: patch 2026-11-16c`). Offline
  tests all pass, 0 warnings; clean under AddressSanitizer + UBSan. Device 169 px tall: 1332 px as dragged in (slot
  panel folded), 1393 open, 1086 both folded.
- 11-16c: **SOURCE** panel (file list with names + Drop + Clear all, and a SLICING column; replaces Files and Detect),
  **Groove** restructured with global **Steps / Fine** (`design/ui-groove-mockup.html`), the waveform strip in
  groups, Random depths as slider bars, one line under MEMORY. Concept and drawings of each step: the design canvas
  "Wanderer UI redesign concept" (claude.ai). 11-16a/b: Slot menu, slots keep Groove / Shape. 11-12a: Key mode.
- **The user reports everything up to 2026-10-28a working in Live**, and 11-06a's Attack knob and tab look.
  Not yet tested in Live: 11-07a/b, 11-12a, 11-16c (11-16b's Slot menu works). Very long sessions.

## Structure
- `source/engine/` (header-only C++17, no Max deps): `params.h` (`PDEF`, `TABS`), `types.h` (slice table, loops,
  rings, globals `G_*`), `player.h` (audio thread: clock, Lock, bursts, 6 voices × tape/grain, SVF, comp, limiter),
  `analysis.h` (Hits/Notes), `pitch.h` (each slice's note for Key mode), `model.h` (main thread: files, Random,
  patterns, memory, Mutate, Solo, Undo, load/save, bus), `state.h`, `version.h`.
- `source/projects/wanderer_tilde/wanderer_tilde.cpp`: Max wrapper (buffers `---w1..16`, slicing worker thread,
  `persistFile`, info outlet 2, store outlet 3). CMake + `.github/workflows/wanderer.yml`: tests, universal Mac build,
  release zip `wanderer-latest`.
- `Wanderer/`: shipped folder. Views `wanderer.page.js`, `.wave.js`, `.files.js` (SOURCE list), `.memory.js`,
  `.gr.js`, `.rsel.js`; `wanderer.collapse.js` (both folds), `wanderer.drop.js`. `Wanderer.amxd/.maxpat` come from
  `tools/build_device.py` (never hand-edit; reads `version.h`; layout constants at "layout (1x)", panel order `ORDER`,
  Clear-all list `GSET`).
- `tools/tests/` (`harness.h`, `engine_test.cpp`): `g++ -std=c++17 -O2 -o engine_test engine_test.cpp -lpthread`;
  `./engine_test <group>` (e.g. `clicks`, `offset`, `key`, `slotglobals`, `slotauto`, `gattack`, `lenfloor`,
  `backlog`, `gfilter`, `bus`), none runs all. `pitch_proto.cpp`: the note detector's test bench (generated sounds;
  `--slice` on real .wav files). Sanitizer run: add `-O1 -g -fsanitize=address,undefined`.
- `design/`: approved mockups, newest `ui-groove-mockup.html` (Groove, Steps / Fine), `ui-slot-mockup.html` (Slot
  menu), `ui-key-mockup.html` (Key mode), `ui-29-mockup.html` (Attack). Fold tabs are not drawn (14 px strips, `<` /
  `>`).
- Flow: `phasor~ 1n @lock 1` → `wanderer~ ---wnd` → `plugout~`. Controls → `prepend <name>` → wanderer~.
  Outlet 2 → every view, `[route fstate cleararm gset relink undo]` and `[route bus]`.
- Saving: outlet 3 → `[route getstate st0 … st8]`; 9 hidden `[pattr st<k>]`; store 0 = `writeState`, 1–8 = one
  memory slot each (`writeSlot`).

## Parameters
Per file: tabs clock, slice, play, pitch, env, filter, repeat, grain, detect (`PDEF`; page layout `PAGES` in
`wanderer.page.js`), Mix VOL / MSTEREO, switches SWPLAY…SWGRAIN. Global Live parameters: Quant, Density, Length,
Attack, Filter, Steps (−32…32), Fine (−50…50), Quant To, Lock Mode, Lock Bars, Macro, Chaos, Mutate, Pitch, Key (– /
C–B), Scale, Allow ×6, Random all / Sound / Rhythm + Depths, Clear all, Undo, Slide, Store, Clear Slot, **Slot** (–
/ 1–8, a small menu right of "MEMORY"), Detect Sens / Min Len / Method, Even, Comp, Stereo, Volume, Limiter, Drop,
Page Folded, Random Slots Folded, State and Mem 1–8 (hidden blobs).

## Decisions (and why)
- C++ engine, not gen~ (gen~ compiled silently to zero; C++ is tested offline). One object for all 16 files.
- Model on the main thread, player on the audio thread, rings between; no allocation on the audio thread.
  A command that doesn't fit the ring waits in `Model::backlog` (flushed each tick, order kept): Live's audio off for
  a while used to drop commands. Hit reports are skipped when the report ring has < 1024 free, so garbage still fits.
  `Player::releaseAll()` frees everything at teardown (wrapper and test rig).
- Comp/Limit coefficients depend only on sr and the Limit knob: `blockDynamics()` once per block. The limiter's
  lookahead peak is a running max (rescanned only when it expires); `limGr` is computed once per block for the GR bar.
  `normOf`/`denormOf` skip `pow` for linear knobs. Changes that must not alter the sound are checked against a render
  hash of three scenes (`tools/tests/render_hash.cpp`; 11-07b: `d7dd2447a91877d5` with -O2 on x86-64 Linux).
- Saving = 9 stores (a full session ~67 000 numbers, one Max message 32 767). Load asks at 0/300/800 ms, "new device"
  at 1.5 s; own echo skipped; nothing saved or loaded (drops, bus loads, Slot) while `settling()`.
- Slot automation: the `live.menu` "Slot", a 24 × 11 menu right of "MEMORY". Nothing may overlap it: Live drew the
  memory jsui over it (11-16a), so the title is a `header()` like the other panels and the jsui holds only the cells
  (`HEAD = 0`, from Y0 + 14). It must be a
  visible Live control: clicking it is how Live shows its automation (the cells are a jsui, which Live can't point
  to). Live (clip envelope, automation) or picking in the menu moves it: "aslot" → `recall(i, fromAuto)`: no Undo
  step (a clip can't flush the user's Undo), empty slot ignored (selection stays). Cell clicks send "slot" and never
  touch the parameter: in 11-06a they did, Live sent an older value back, and the selection jumped (Store went into
  the wrong cell). Not in `bang_at_init`; ignored while `settling()`.
- Slots keep Groove and Shape (`SLOT_GLOBALS` in model.h, append only; saved as "g" in each slot's store): Quant,
  Density, Length, Attack, Filter, Quant to, Bars, Macro, Chaos, Mutate, Pitch, Key, Scale, Allow ×6. Not Mode: a slot
  restores each file's own Free/Lock and loop, and the global Mode menu would re-apply one mode to every file. Recall
  moves only the controls that differ (`gset`, one Live change each). With Slide, the dials (Quant, Density, Length,
  Attack, Filter, Macro, Chaos) glide in the player with the slide (`C_GLIDEG`, pending until its `C_SLIDE`), menus
  and switches change at once; the device's echo of a moved dial is skipped by `global()` (`echoVal`/`echoUntil`,
  3 s) so it can't stop the glide; turning a dial by hand (`C_GLOBAL`) ends its glide. Undo restores them only for a
  recall's step (`UndoStep::hasG`): Random never touches them. Slots stored before 11-16a have no "g": recall leaves
  them.
- Steps / Fine (`G_GSTEPS` "gsteps" −32…32 16ths, `G_GFINE` "gfine" −50…50 % of a 16th): one offset on the song
  position in `process` (`pos = rawPos − offSteps − offFine`, whole notes); everything that decides hits reads `pos`,
  so locked loops rotate (wrap at their length) and Free mode's grid moves. Steps switches only on a bar line of
  Live's grid (or while stopped / at the play start) and raises `offJump`: each file's clock re-aligns there like
  after a jump (Free: next 16th; Lock: seek), so nothing is doubled or skipped. Fine follows its dial at most half the
  song's speed, so the shifted position never runs backwards (sweeping it doubles / drops nothing); earlier needs no
  latency (the clock just reads ahead); a hit pushed before Play comes at the start. Both in `SLOT_GLOBALS` (Steps
  switches, Fine glides), `GSET` (Clear all → 0). Steps and Fine at 0 = bit-identical sound (render hash).
- SOURCE panel (`PX["files"]`, width 2·IP + FLW 104 + 7 + CELL): FILES title (header()) over the list jsui
  (`wanderer.files.js`, `HEAD = 0`: cells 1–8 left, 9–16 right, number + name cut with "…"; names from the engine's
  "fnames", one symbol each, "-" = empty; the view drops the folder and extension), Drop (20 px) and Clear all under
  it; SLICING title over Sens / Min len dials and Hits/Notes (the former Detect panel). `wanderer.rsel.js` uses the
  same 1–8 / 9–16 order.
- Global Attack (`G_GATT`, "gattack" −100..100), per hit in `startVoice`: right adds `natAdd = 1 s · g²` (+50 % ≈
  250 ms, +100 % ≈ 1 s) to both the fade-in and the hit length, and the hit reads on past its slice (reversed: starts
  further in) up to the file's end, so it swells instead of only losing its transient (squeezing the fade into an
  85 ms drum hit made +50 and +100 sound alike). Burst and Loop caps still apply after it (bursts stay clean; a
  looping hit already has its audio). At most 5 voices per file sound, so dense patterns cut the oldest swell short.
  Left: the file's own fade-in scaled toward 3 ms. Env switched off = untouched (like Filter). Clear all → 0.
- Key mode (`G_GKEY`, "gkey", 0 = –, 1–12 = C–B; Key – = Scale as before, relative to each slice's own pitch).
  `detectNote` (pitch.h) runs per slice in `runSliceJob` (also when a set opens: notes aren't saved, ~2 ms a slice)
  and fills `SliceTable::note` / `ncls`. In `trigger`, before `startVoice`: a sure slice plays its note + the asked
  move (global Pitch + file Pitch + per-hit offset) snapped to the key, so out-of-key notes are nudged and tuned
  even with no random pitch; repeats step through the key's degrees. Unsure (chords, mixes, glides, notes that change
  inside the slice): the asked move snapped to 0 / ±5 / ±7 / octaves. No pitch (noise, hats): as with Key –. Pitch
  section off: untouched. Detector states: sure = periodic, windows agree, harmonics 1–2 carry energy (not a chord's
  common fundamental), < 5 % energy off its harmonics (not a voice over a chord; one window up to 186 ms so low notes
  resolve); unsure = tonal (flatness < 0.1); else none. Checked on real recordings against pYIN: every sure note
  right, no chord sure. Waveform labels ("wnotes": note·4 + state; "key"): white sure, red "?" unsure, grey on an
  off slice (grey = off everywhere), none for no pitch; only while a key is set.
- Quant only decides where hits start (grid, swing out, start snapped to the transient); it does not touch fade-ins
  (the user's rule; it used to cap attacks at 15 ms).
- Random: Start and Gate share one "how much is heard" budget (rarely both short); Length is rolled on its own,
  evenly 15–100 % (`PDEF[LENGTH].rlo`), about 3 in 10 under 40 %. Loop on in ~1 roll of 5. Detect never rolled.
  Groups: Rhythm = clock + repeat, Sound = slice, play, pitch, env, filter, grain; All/Rhythm re-draw locked loops.
- Loops: the end crossfades into what precedes the loop start; a loop at the file's very start (reversed: very end)
  has nothing there, so it wraps first and fades the start in from where the end would have continued (`v.wrapped`).
- A hit reads at least 10 ms of the file (or the rest of its slice): shorter was a blip between the 2 ms edge fades.
- Per-file Pitch off also blocks global Pitch.
- Section switches and MSTEREO are last in `PDEF` so older sets open with everything on / 100 %. Switches take no
  random draw in the player, so random streams stay put. Page view: a filled square = on, outline = off; a selected
  tab whose section is off is muted (colour at 35 %, coloured border) instead of filled, because on the filled tab the
  dark square vs dark outline couldn't be told apart (`design/ui-switch-mockup.html`).
- Undo (8 steps, not saved): before any Random, Init and a clicked slot recall; never files or slicing.
- Mute / Solo send "fmuteflip" / "fsoloflip"; the engine answers "fstate" (a switch sending its own on/off fell out
  of step in Live). Solo saved with the set, not in slots.
- Drumgen bus `drumgen_wanderer_bus` (the one CONVENTIONS exception): `[r] → [prepend bus] → wanderer~`, outlet 2
  `[route bus] → [s]`; `who` → `here <id> <track name>`; `load` fills empty slots only, answers `loaded`; `bye` on
  free.
- Dropped names: `live.drop` hands a TEMP name; `wanderer.drop.js` resolves it; copied to `~/Music/Wanderer Samples/`.
- Limit: 0 off; ≤ 10 a −0.3 dB catch; up to +18 dB drive, tanh from 75; 2 ms lookahead. Named "Limiter".
- Fades S-shaped (≥ 3 ms attack, 4 ms release, 5 ms cut). Hits = plain + brightened energy; Notes = spectral flux.
- UI: section panels only (`background 1`). Cells: Slicing 44, Groove/Shape 36 (`MC`), Out/Memory 34. Groove (204):
  Length/Attack, Density/Filter | a line | Steps/Fine on a faint tile (rgb .138), Quant | Quant to (2×2), Mode,
  Bars (2×2) in a 44 px side column. Waveform strip: 7 buttons in groups (`WX`): Free|Lock · Mute|Solo · Init|Clear ·
  Random. Random: one "Depth" label, depths as `live.numbox` slider bars (same parameter names as the old dials).
  Every panel title is a `header()` (the Memory title's text is narrower than its line, for the Slot menu).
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
- Slot automation indicator (a dot while automation drives Slot) not built: Live doesn't tell a device whether
  automation is active.
- Random file (strip under the waveform): Info says it uses Random All's depth, but `randomFile` uses `depth[1]`,
  which no control sets (always 100 %). Fix the text or wire it to All's depth (ask first).

## Next step
Live test 11-16c (drag in a fresh copy): SOURCE shows names (drop a few files, a long name ends in "…"), Drop and
Clear all work, Sens / Min len / Hits-Notes re-slice. Groove: Steps +4 on a locked 1-bar loop → from the next bar the
loop is rotated by a quarter, no doubled hits at the bar line; Fine ± while playing pushes / drags smoothly, no
glitches; Free mode keeps playing; automate both. Random depth bars drag and keep their values in an older set.
Then the open checks from 11-16b (Slot automation, Groove / Shape in slots), 11-12a Key mode, 11-07 Attack swells.
