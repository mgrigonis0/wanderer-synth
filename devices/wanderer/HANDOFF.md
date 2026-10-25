# Wanderer — Handoff

_Last updated: 2026-10-25_

## What it does
A Max for Live instrument (Live 11 / Max 8, Intel Mac). Up to 16 audio files are sliced (Hits or Notes detection);
each file's stochastic clock plays its slices in time with Live (Free) or repeats a captured/generated loop (Lock).
Per-file settings have a value, a per-hit range (outer ring, scaled by Chaos) and a mode (fixed / rnd / walk).
Random (All / Sound / Rhythm), Macro, Mutate, 8 memory slots with Slide, Quant, Allow switches, Solo/Mute, Undo,
a Mix view (Volume, Stereo, M / S per file) and an output chain (Even, Comp, Stereo, Volume, Limit).

## Current state
- Build **2026-10-25a** (Max window: `wanderer~ 2026-10-25a (engine) ready`, `wanderer: patch 2026-10-25a`). 25a adds a
  Stereo per file (Mix view), cuts long names with "…" in the waveform header, and fixes the weight bars staying after
  Random / a slot recall (approved mockup: `design/ui-25a-mockup.html`). Offline tests all pass, 0 warnings.
- **Verified in Live (16a):** drop, slicing, playback, layout, buttons, Allow switches, Lock, Store/recall, Slide,
  Mutate (no clicks), two Wanderers side by side (no crosstalk), saving and reopening a set.
- **Not yet tested in Live:** 16b (Solo, Undo, Mix view, Limit slider), 18a (Mute under the waveform),
  18b (RANDOM panel, Clear all under Drop), 22a (narrower layout, device 1140 px, was 1236), 23a (fold tab for the file settings: device 1159 px open, 927 px folded), 25a. Very long sessions (hours).

## Structure
- `source/engine/` (header-only C++17, no Max deps): `params.h` (`PDEF`, `TABS`, scales), `types.h` (slice table,
  loops, command/report rings, `chooseSlice`), `player.h` (audio thread: clock, Lock, bursts, 6 voices × tape/grain,
  SVF, comp, limiter), `analysis.h` (Hits/Notes, attacks), `model.h` (main thread: files, Random, capture, patterns,
  memory, Mutate, Solo, Undo, load/save), `state.h` (`StateDoc` ↔ number list, `putBig`/`getBig`), `version.h`.
- `source/projects/wanderer_tilde/wanderer_tilde.cpp`: Max wrapper (buffers `---w1..16`, slicing worker thread,
  `persistFile`, info outlet 2, store outlet 3). CMake + `.github/workflows/wanderer.yml`: tests, universal Mac build,
  release zip `wanderer-latest`.
- `Wanderer/`: shipped folder. Views `wanderer.page.js`, `.wave.js`, `.files.js`, `.memory.js`, `.gr.js`, `.collapse.js`;
  `wanderer.drop.js` resolves dropped names. `Wanderer.amxd/.maxpat` come from `tools/build_device.py` (never
  hand-edit; it reads `version.h`; layout constants at "layout (1x)", panel order `ORDER`).
- `tools/tests/` (`harness.h` fake host, stores and audio; `engine_test.cpp`): `g++ -std=c++17 -O2 -o engine_test
  engine_test.cpp -lpthread`; `./engine_test <group>` runs one (e.g. `stores`, `randgroups`, `stereo`), no name runs all.
- `design/`: approved mockups. `ui-mockup.dc.html` (base UI), `ui-16b-mockup.html` (Solo, Undo, Mix, Limit),
  `ui-18b-mockup.html` (RANDOM panel and Clear all, as built), `ui-19-mockup.html` (22a: narrower Groove/Shape, OUT, Memory, as built; the 23a fold tab is not drawn there),
  `ui-25a-mockup.html` (Mix stereo cells, name fit).
- Flow: `phasor~ 1n @lock 1` → `wanderer~ ---wnd` → `plugout~`. Controls → `prepend <name>` → wanderer~.
  Outlet 2 → every view and `[route fstate cleararm gset relink undo]`.
- Saving: outlet 3 → `[route getstate st0 … st8]`; `getstate` bangs all 9 `[pattr st<k>]`, `st<k> <numbers>` sets
  one; each → `[prepend statelist <k>]` → `Model::stateFrom`. Store 0 = `writeState` (files, slicing, settings,
  loops), stores 1–8 = `writeSlot` (one memory slot each).

## Parameters
Per file: tabs clock, slice, play, pitch, env, filter, repeat, grain, detect (`PDEF`; page layout `PAGES` in
`wanderer.page.js`). Global Live parameters: Quant, Density, Length, Quant To, Lock Mode, Lock Bars, Macro, Chaos,
Mutate, Pitch, Scale, Allow Trip/Dot/Pitch/Rev/Buzz/Rep, Random all / Sound / Rhythm, Random / Sound / Rhythm Depth,
Clear all, Undo, Slide, Store, Clear Slot, Detect Sens / Min Len / Method, Even, Comp, Stereo, Volume,
Limiter (0–100, default 10), Drop (file, invisible 2), State and Mem 1–8 (hidden blobs, Stored Only, no initial value).

## Decisions (and why)
- C++ engine, not gen~: gen~ compiled silently to zero and Live dropped writes inside `if`; C++ is tested offline.
- One object for all 16 files; every name derives from the `---` prefix (`wanderer~ ---wnd`).
- Model on the main thread, player on the audio thread, rings between; tables/loops handed over by pointer;
  perform works in blocks ≤ 4096 samples on buffers made in `new` (no allocation on the audio thread).
- Saving = 9 stores: a full session is ~67 000 numbers, one Max message holds 32 767 (biggest store ~12 400).
  A slot's store is rewritten only when it changes; identical lists are never re-sent (no undo steps).
  A store over 30 000 is saved without its loops, with a line in the Max window.
- Loops saved compactly (only varying knobs, two offsets per number); values rounded to float32 before saving;
  slice starts split in two (> 2^24).
- Load: asks at 0/300/800 ms; "new device" at 1.5 s; a valid state up to 10 s late still wins. Our own echo is
  skipped; a later different list (Live's undo) is not taken: the device re-saves what plays.
- Drops are ignored until the state is settled (the Drop strip re-sends its last file when a set opens).
- Mute / Solo under the waveform send "fmuteflip" / "fsoloflip"; the engine flips its state and sets the button
  through "fstate". A switch sending its own on/off fell out of step in Live and never sent "off".
- Solo silences every file not soloed (`Model::applyMutes`, C_MUTE); saved with the set, not in memory slots.
- Random groups (`randomGroup`, masks `RHYTHM_TABS` = clock + repeat, `SOUND_TABS` = slice, play, pitch, env,
  filter, grain): Rhythm = when hits fall, Sound = what they sound like. Detect is never rolled (no re-slicing).
  All and Rhythm give locked files a fresh loop and start on the next 1/16; Sound keeps the loop's timing.
  Depths saved in `depth` (Sound/Rhythm appended last, so older sets keep 100 %); Clear all resets them.
- Undo (`pushUndo/undo`, 8 steps, not saved): before any Random, Init and a slot recall; restores settings,
  Free/Lock + loop and weights, never files or slicing. "undo <steps>" greys the button.
- Fold tab (23a): a 14 px tab left of the Page panel (hidden stored parameter "Page Folded") sends 0 / 1 to `wanderer.collapse.js`.
  It hides the Page boxes, moves every presentation box right of the Page panel left by panel width + 5 and sends `setwidth` to
  `live.thisdevice`. Boxes are found by position (`firstobject` / `getboxattr("presentation_rect")`), grouped once from the expanded
  layout; nothing is renamed, so Live's parameter names stay. The patch file is always the expanded layout; the saved state is re-applied
  at load. Verified in Live with a test device: `setwidth` to `live.thisdevice` resizes the device (editor closed); `devicewidth` to
  `thispatcher` and `patcher.devicewidth` from js do nothing. Moving boxes with `setboxattr` and `hidden` is NOT yet verified in Live:
  the Max window prints `wanderer: page folded (moved N, hidden M ...)` with any errors.
- Mix view (`wanderer.wave.js`): faders = each file's VOL ("fvol"), stereo cells = MSTEREO ("fstereo", drag up / down,
  double-click 100 %), M / S ("mmute", "msolo"); the model answers "mixvol" / "mixwid". The view choice is not saved.
- Per-file Stereo = param `MSTEREO` ("mstereo", tab "mix", KNOB0 0–200 %, default 100), **last in `PDEF`** so sets
  saved before 25a (one value fewer per file) load at 100 %. Applied in `Player::renderFile` on the file's summed
  output, after per-hit pan (mid/side, smoothed like Mute; follows Slide): 0 = mono and centred, which per-hit Pan and
  Env → Width can't undo. Env → Width stays: per hit, with a range, rolled by Random. MSTEREO has no range, Random and
  Macro never touch it; saved with the set and in slots, restored by Undo, reset by Init (like Volume).
- The waveform shows weight bars from the "wave" message's Weighted flag, so every path that can change the slice
  order sends `sendWave()` for the selected file: `setValue(SMODE)`, Random touching the Slice tab (`randomizeTabs`),
  `recall`, `undo`.
- Waveform header: names are cut with "…" (`fit` in `wanderer.wave.js`) so they end before the values on the right
  (Mix: dB · stereo %; Wave: slice count, which keeps at most 60 % of the width).
- Limit (`Player::limit`): 0 off; ≤ 10 a catch at −0.3 dB; 10→100 drive 0→+18 dB, release 80→15 ms; tanh clipping
  blended in from 75. 2 ms lookahead in every setting. GR bar = Comp + Limit. Named "Limiter" so old sets don't
  read the old button's "on" as 1.
- Mutate re-draws a loop's hits after each pass; the player swaps it in place (keeps its position).
- Dropped names: `live.drop` hands only a TEMP name; `wanderer.drop.js` (`new File`) finds it; once loaded it is
  copied to `~/Music/Wanderer Samples/<name>.wav` and that path is saved.
- Buttons send `bang`: the model reads any word as the default ("grand bang" = "grand 1").
- Allow (all off by default and after Clear all): Buzz off = bursts ≥ 30 ms apart, loops ≥ 50 ms, grains wobble
  ±25 %; Rep off = no bursts, no Loop (settings kept).
- Random: Loop on in about 1 roll of 5, then with its range; off = range 0.
- Fades S-shaped (≥ 3 ms attack, 4 ms release, 5 ms cut); resonance fades out above ~10 kHz.
- Hits = plain + brightened energy (hats on kick tails); Notes = log spectral flux + local median.
- UI: section panels only (`background 1`, first in the box list). Cell widths: Files and Detect 44 px, Groove/Shape 36 (`MC`),
  Out and Memory 34 (`OC`, padding 4), Random 38 + 34: as narrow as Live's labels allow. Device 169 px tall, 1159 px open, 927 folded.
  Random has its own 87 px panel (Groove/Shape has no height for it). Clear all sits on the strip line under Drop.
  Groove: three full-width selector rows (Quant to, Mode, Bars). Shape: Pitch under Macro, Scale menu and Allow 3x2 on the right.
  Out: Limit box on top of the level meter. Memory: slots 34 x 20, Slide label above a full-width menu.
  Tight spots to check in Live: Allow buttons (25 px, 7.5 pt), Out/Memory labels at 34 px, "16 bar" in the Slide menu.
  The fold tab (see above) has no mockup; its look is a 14 px strip with < / >.

## Rejected approaches
- A dict (or its name) in the pattr, a box-level-only `parameter_enable` on a pattr: Live saves an empty blob / a name.
- One store for everything: over Max's message limit in a full session.
- FluCoMa: extra install; its analysis queue got stuck in long sessions.
- 16 hidden `live.drop` file holders fed with `set`: Live never handed anything back at load.
- A full-size background panel: drawn over every control in Live.
- Resolving dropped names in the external (`locatefile_extended`): can't find Live's TEMP copies.
- Random buttons inside Groove/Shape: no room for real dials at 169 px.

## Known issues
- Old sets (15k/15l, legacy device) hold nothing usable: they open as a new device.
- Live's undo of a save step is not followed (the device keeps what plays and saves it again).
- Random file (strip under the waveform): its Info text says it uses Random All's depth, but `randomFile` uses
  `depth[1]`, which no control sets, so it is always 100 %. Fix the text or wire it to All's depth (ask first).

## Next step
Live test, in one session: 25a first (Mix: a file's stereo cell at 0 = mono kick, 200 = wider, double-click = 100 %,
header shows "dB · %"; a long name ends in "…" before the values and the Wave / Mix buttons; Random until the order
leaves Weighted: the violet bars go; save, reopen: the stereo values come back), then 23a fold tab (click it: Page hides, everything right slides left, device shortens; click again; fold, save, reopen), then 22a layout (every label readable, nothing clipped in Groove / Shape / Out / Memory), then 18b RANDOM panel (All / Sound / Rhythm each change only their part, low depth = a nudge,
Undo after each; Clear all under Drop asks twice); 18a Mute under the waveform (press twice = sound back);
16b Solo (strip and Mix, several, back after reopening), Undo (greyed when empty), Mix faders and M / S,
Limit at 0 / 10 / 60 / 100 (clipping only from 75, no crackle). If saving fails: `state: …` lines in the Max
window, and INSTALL.md "Checking a set file".
