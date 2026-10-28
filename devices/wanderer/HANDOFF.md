# Wanderer — Handoff

_Last updated: 2026-10-27_

## What it does
A Max for Live instrument (Live 11 / Max 8, Intel Mac). Up to 16 audio files are sliced (Hits or Notes detection);
each file's stochastic clock plays its slices in time with Live (Free) or repeats a captured/generated loop (Lock).
Per-file settings have a value, a per-hit range (outer ring, scaled by Chaos) and a mode (fixed / rnd / walk).
Random (All / Sound / Rhythm), Macro, Mutate, 8 memory slots with Slide, Quant, Allow switches, Solo/Mute, Undo,
a Mix view (Volume, Stereo, M / S per file), an output chain (Even, Comp, Stereo, Volume, Limit) and a fold tab
that hides the per-file settings panel and shortens the device.

## Current state
- Build **2026-10-28a** (Max window: `wanderer~ 2026-10-28a (engine) ready`, `wanderer: patch 2026-10-28a`).
  Offline tests all pass, 0 warnings. Device 169 px tall: 1231 px wide as dragged in (slot panel folded), 1292 px with
  everything open, 985 px with both folds folded.
  28a: **Drumgen bus** (no UI change). Max name `drumgen_wanderer_bus`, shared by every Drumgen and Wanderer on purpose
  (CONVENTIONS exception); ids = each device's `---` prefix (wanderer~ already keeps it), compared as text. Patch:
  `[r drumgen_wanderer_bus] -> [prepend bus] -> wanderer~` (the prepend keeps the bus apart from wanderer~'s own
  messages: "loaded <slot>" is a buffer~ report); outlet 2 -> `[route bus] -> [s drumgen_wanderer_bus]`; track name
  from `live.path` "this_device canonical_parent" + `live.observer` "name" -> `prepend trackname`. Engine
  (`Model::busMessage`, `trackNamed`, `settling()`): `who` -> `here <id> <track name>`; also sent once loading finished
  (restored and the 1.5 s new-device window over, i.e. when loads are taken) and when the track is renamed; `load <id>
  <drumgen id> <n> <paths>`: only for our id; while the set loads -> `loaded <dg> <id> 0 <n>`; else each path into the
  first EMPTY slot exactly like a drop (`loadDropped`: fresh slicing, Live file holder), never over a file, full =
  skipped; answer `loaded <dg> <id> <loaded> <skipped>`; selection unchanged. `bye <id>` is sent by `wnd_free` straight
  to the bus symbol's receivers. Paths go through the same `resolve_path` as drops. Tests: group `bus`.
  27d (approved mockups `design/ui-28-mockup.html` for the fold-out idea, `ui-28b-` for Groove; the user then asked for
  the slot panel as just 16 buttons in two columns like Files, no All / None, no Filter bar there):
  live **Filter** knob in Groove (4th column, Groove 153 px; global `gfilter` -100..100, `G_GFILT`, applied at control
  rate in the voice via `filterScaled` in player.h: above 0 a low-pass / high-pass goes up to 3x as many octaves from open,
  more resonance and env; below 0 back to open, band-pass fades to dry at -100; an open filter or Filter switch off stays
  as is; Clear all -> 0). **Random slot panel**: fold tab "Random Slots Folded" (folded by default) between Shape and
  Random opens `wanderer.rsel.js` (16 toggles, 2 x 8 like Files); off slots are skipped by Random All / Sound / Rhythm
  (`Model::rsel`, message `rsel <f> [0/1]`), not by Random file or the tab Randoms; saved in store 0 (`rsel`), not in
  memory slots; Clear all turns all on; the tab turns filled blue while any slot is off. `wanderer.collapse.js` now
  handles both folds (`config <fullW> {x w rightX shift}...`, `fold <i> <0/1>`). Tests: group `gfilter`.
  27c fixes: a file dragged in while Mode is Lock now locks when its slicing is done (before, only files already
  loaded followed the Mode, so a fresh device showed Lock but played free); Random on the Clock or Repeat tab re-draws a
  locked file's loop (before it changed the knobs but the loop kept playing); per-file Pitch off also blocks the global
  Pitch and repeat pitch steps for that file; Grain's switch is off by default (new files, Init, Clear, Clear all; sets
  saved before 27a open with every section on). Tests: group `lockfix`, plus a global-Pitch check in `switches`.
  27b: the page view warns in the Max window when the engine (wanderer~) is older than the patch (fewer values than it expects)
  and shows the switches inert; two-file test for per-file switches.
  27a adds per-file section switches (Play, Pitch, Env, Filter, Repeat, Grain) and new start settings (Quant 100 %,
  Mode Lock, Bars 1); approved mockup `design/ui-27-mockup.html`.
- **Verified in Live:** 16a (drop, slicing, playback, buttons, Allow, Lock, Store/recall, Slide, Mutate, two Wanderers
  side by side, saving and reopening a set), 22a (narrower layout) and 23a (fold tab: panel hides, the right part slides
  left, device narrows).
- **Not yet tested in Live:** 16b (Solo, Undo, Mix view, Limit slider), 18a (Mute under the waveform), 18b (RANDOM panel,
  Clear all under Drop), 25a (per-file Stereo in Mix, name fit, weight bars), 27a (section switches, new start settings).
  Very long sessions (hours).

## Structure
- `source/engine/` (header-only C++17, no Max deps): `params.h` (`PDEF`, `TABS`, scales), `types.h` (slice table,
  loops, command/report rings, `chooseSlice`), `player.h` (audio thread: clock, Lock, bursts, 6 voices × tape/grain,
  SVF, comp, limiter), `analysis.h` (Hits/Notes, attacks), `model.h` (main thread: files, Random, capture, patterns,
  memory, Mutate, Solo, Undo, load/save), `state.h` (`StateDoc` ↔ number list, `putBig`/`getBig`), `version.h`.
- `source/projects/wanderer_tilde/wanderer_tilde.cpp`: Max wrapper (buffers `---w1..16`, slicing worker thread,
  `persistFile`, info outlet 2, store outlet 3). CMake + `.github/workflows/wanderer.yml`: tests, universal Mac build,
  release zip `wanderer-latest`.
- `Wanderer/`: shipped folder. Views `wanderer.page.js`, `.wave.js`, `.files.js`, `.memory.js`, `.gr.js`;
  `wanderer.rsel.js` (Random slot panel); `wanderer.collapse.js` folds the Page and Random slot panels; `wanderer.drop.js` resolves dropped names. `Wanderer.amxd/.maxpat` come
  from `tools/build_device.py` (never hand-edit; reads `version.h`; layout constants at "layout (1x)", panel order `ORDER`).
- `tools/tests/` (`harness.h` fake host, stores and audio; `engine_test.cpp`): `g++ -std=c++17 -O2 -o engine_test
  engine_test.cpp -lpthread`; `./engine_test <group>` runs one (e.g. `stores`, `randgroups`, `stereo`), none runs all.
- `design/`: approved mockups: `ui-mockup.dc.html` (base), `ui-16b-` (Solo, Undo, Mix, Limit), `ui-18b-` (RANDOM panel),
  `ui-19-` (22a layout), `ui-25a-` (Mix stereo, name fit), `ui-27-` (section switches, start settings), `ui-28-` / `ui-28b-` (Random slots, Groove Filter; see 27d for what changed after). The 23a fold tab is not drawn (a 14 px strip, `<` / `>`).
- Flow: `phasor~ 1n @lock 1` → `wanderer~ ---wnd` → `plugout~`. Controls → `prepend <name>` → wanderer~.
  Outlet 2 → every view and `[route fstate cleararm gset relink undo]`.
- Saving: outlet 3 → `[route getstate st0 … st8]`; `getstate` bangs all 9 `[pattr st<k>]`, `st<k> <numbers>` sets
  one; each → `[prepend statelist <k>]` → `Model::stateFrom`. Store 0 = `writeState` (files, slicing, settings,
  loops), stores 1–8 = `writeSlot` (one memory slot each).

## Parameters
Per file: tabs clock, slice, play, pitch, env, filter, repeat, grain, detect (`PDEF`; page layout `PAGES` in
`wanderer.page.js`), the Mix values VOL and MSTEREO, and the section switches SWPLAY / SWPITCH / SWENV / SWFILTER / SWREPEAT / SWGRAIN. Global Live parameters: Quant, Density, Length, Quant To,
Lock Mode, Lock Bars, Macro, Chaos, Mutate, Pitch, Scale, Allow Trip/Dot/Pitch/Rev/Buzz/Rep, Random all / Sound /
Rhythm, Random / Sound / Rhythm Depth, Clear all, Undo, Slide, Store, Clear Slot, Detect Sens / Min Len / Method, Even,
Comp, Stereo, Volume, Limiter (0–100, default 10), Drop (file, invisible 2), Page Folded (0/1, invisible 1), State and
Mem 1–8 (hidden blobs, Stored Only, no initial value).

## Decisions (and why)
- C++ engine, not gen~: gen~ compiled silently to zero and Live dropped writes inside `if`; C++ is tested offline.
- One object for all 16 files; every name derives from the `---` prefix (`wanderer~ ---wnd`).
- Model on the main thread, player on the audio thread, rings between; tables/loops handed over by pointer;
  perform works in blocks ≤ 4096 samples on buffers made in `new` (no allocation on the audio thread).
- Saving = 9 stores: a full session is ~67 000 numbers, one Max message holds 32 767 (biggest store ~12 400).
  A slot's store is rewritten only when it changes; identical lists are never re-sent (no undo steps).
  A store over 30 000 is saved without its loops, with a line in the Max window.
- Loops saved compactly (only varying knobs, two offsets per number); values rounded to float32; slice starts split
  in two (> 2^24).
- Load: asks at 0/300/800 ms; "new device" at 1.5 s; a valid state up to 10 s late still wins. Our own echo is
  skipped; a later different list (Live's undo) is not taken: the device re-saves what plays.
- Drops are ignored until the state is settled (the Drop strip re-sends its last file when a set opens).
- Dropped names: `live.drop` hands only a TEMP name; `wanderer.drop.js` (`new File`) finds it; once loaded it is
  copied to `~/Music/Wanderer Samples/<name>.wav` and that path is saved.
- Mute / Solo under the waveform send "fmuteflip" / "fsoloflip"; the engine flips its state and sets the button
  through "fstate". A switch sending its own on/off fell out of step in Live and never sent "off".
- Solo silences every file not soloed (`Model::applyMutes`, C_MUTE); saved with the set, not in memory slots.
- Random groups (`randomGroup`, masks `RHYTHM_TABS` = clock + repeat, `SOUND_TABS` = slice, play, pitch, env,
  filter, grain): Rhythm = when hits fall, Sound = what they sound like. Detect is never rolled (no re-slicing).
  All and Rhythm give locked files a fresh loop and start on the next 1/16; Sound keeps the loop's timing.
  Depths saved in `depth` (Sound/Rhythm appended last, so older sets keep 100 %); Clear all resets them.
- Random: Loop on in about 1 roll of 5, then with its range; off = range 0.
- Undo (`pushUndo/undo`, 8 steps, not saved): before any Random, Init and a slot recall; restores settings,
  Free/Lock + loop and weights, never files or slicing. "undo <steps>" greys the button.
- Mix view (`wanderer.wave.js`): faders = VOL ("fvol"), stereo cells = MSTEREO ("fstereo", drag, double-click 100 %),
  M / S ("mmute", "msolo"); the model answers "mixvol" / "mixwid". The view choice is not saved.
- MSTEREO ("mstereo", 0–200 %, default 100) is **last in `PDEF`** so sets saved before 25a load at 100 %. Applied in
  `Player::renderFile` on the file's summed output, after per-hit pan (mid/side, smoothed like Mute): 0 = mono and
  centred, which per-hit Pan and Env → Width can't undo. No range; Random and Macro never touch it; saved with the set
  and in slots, restored by Undo, reset by Init.
- Section switches (27a): per file, last in `PDEF` (tab "sw", TOGGLE, default 1) so older sets open with everything on.
  Off = that section's sound processing is bypassed in `Player::trigger` (values stay stored): Play start 0 / full length /
  no reverse / no loop; Pitch no transposition, envelope or glide; Env neutral attack, decay, gate, pan, width (Volume stays);
  Filter bypassed; Repeat no bursts; Grain Tape engine. `randomizeTabs` masks off sections out (`offTabs`), so no Random
  button touches them and the switches are never rolled; "Random <tab>" does nothing on an off tab. Saved in the state and
  in memory slots, restored by Undo, reset to on by Init, Clear and Clear all. The switches take no random draw in the
  player (`sl < 0.5 ? A : B`), so existing random streams and the click test stay as they were. Page view
  (`wanderer.page.js`): a square on each switchable tab (`SWITCH`), dimmed dials when off, tab column 50 px.
- Start settings (27a): Quant 100 %, Mode Lock, Lock Bars 1 are the Live parameter initial values (`build_device.py`) and
  what Clear all sets (`clearAllPress`); `lockBars` starts at 1. Saved sets keep what they stored.
- Weight bars follow the "wave" message's Weighted flag, so every path that can change the slice order calls
  `sendWave()`: `setValue(SMODE)`, `randomizeTabs`, `recall`, `undo`.
- Waveform header names are cut with "…" (`fit` in `wanderer.wave.js`) so they end before the values on the right.
- Limit (`Player::limit`): 0 off; ≤ 10 a catch at −0.3 dB; 10→100 drive 0→+18 dB, release 80→15 ms; tanh clipping
  blended in from 75. 2 ms lookahead. GR bar = Comp + Limit. Named "Limiter" so old sets don't read the old "on" as 1.
- Mutate re-draws a loop's hits after each pass; the player swaps it in place (keeps its position).
- Buttons send `bang`: the model reads any word as the default ("grand bang" = "grand 1").
- Allow (all off by default and after Clear all): Buzz off = bursts ≥ 30 ms apart, loops ≥ 50 ms, grains wobble
  ±25 %; Rep off = no bursts, no Loop (settings kept).
- Fades S-shaped (≥ 3 ms attack, 4 ms release, 5 ms cut); resonance fades out above ~10 kHz.
- Hits = plain + brightened energy (hats on kick tails); Notes = log spectral flux + local median.
- UI: section panels only (`background 1`, first in the box list). Page tab column 50 px (`TABW`, room for the switch squares). Cells: Files and Detect 44 px, Groove/Shape 36
  (`MC`), Out and Memory 34 (`OC`, padding 4), Random 38 + 34: as narrow as Live's labels allow. Random has its own
  87 px panel (Groove/Shape has no height for it). Clear all sits on the strip line under Drop. Groove: three
  full-width selector rows. Shape: Pitch under Macro, Scale and Allow (3x2) on the right. Out: Limit box on top of the
  level meter. Memory: slots 34 x 20, Slide label above a full-width menu.
- Fold tabs: a 14 px tab left of the Page panel (stored parameter "Page Folded") sends `fold 0 <0/1>` to
  `wanderer.collapse.js`, the one left of the Random slot panel ("Random Slots Folded") `fold 1 <0/1>`; shifts add up.
  It hides the Page boxes, moves every presentation box right of the Page panel left by panel width + 5 and sends
  `setwidth` to `live.thisdevice`. Boxes are found by position and grouped once from the expanded layout (nothing is
  renamed, so parameter names stay); the patch file is always the expanded layout and the saved state is re-applied at
  load. In Live only `setwidth` to `live.thisdevice` resizes a device; `devicewidth` to `thispatcher` and
  `patcher.devicewidth` from js do nothing. The Max window prints `wanderer: page folded (moved N, hidden M ...)`.

## Rejected approaches
- A dict (or its name) in the pattr, a box-level-only `parameter_enable` on a pattr: Live saves an empty blob / a name.
- One store for everything: over Max's message limit in a full session.
- FluCoMa: extra install; its analysis queue got stuck in long sessions.
- 16 hidden `live.drop` file holders fed with `set`: Live never handed anything back at load.
- A full-size background panel: drawn over every control in Live.
- Resolving dropped names in the external (`locatefile_extended`): can't find Live's TEMP copies.
- Random buttons inside Groove/Shape: no room for real dials at 169 px.
- Collapsing by `devicewidth` (thispatcher / js): Live ignores it. Renaming boxes (`varname`) to script them: would
  risk Live's parameter names.

## Known issues
- Old sets (15k/15l, legacy device) hold nothing usable: they open as a new device.
- Live's undo of a save step is not followed (the device keeps what plays and saves it again).
- Random file (strip under the waveform): its Info text says it uses Random All's depth, but `randomFile` uses
  `depth[1]`, which no control sets, so it is always 100 %. Fix the text or wire it to All's depth (ask first).

## Next step
Note: Random's own filter ranges stay as they were (LP ~3.3-20 kHz, HP ~87 Hz-1.5 kHz, BP ~0.56-3.9 kHz, resonance
0-40 %, env +-20 %); the user wanted a live control instead, which is the Groove Filter knob.
Live test, in one session, newest first: 28a (needs Drumgen: its "who" gets "here <id> <track name>"; rename the
track: a new "here"; Drumgen's load fills empty slots only, answer counts right, a full Wanderer skips; reopening a set:
no load taken in the first ~1.5 s; deleting the device sends "bye" — Live may keep a deleted device alive for its undo,
then "bye" comes later or not at all); 27d (Groove Filter knob: a low-passed file goes darker turning right, opens
turning left, a file with Filter switched off doesn't change; the slot tab opens / folds the 16 buttons and the device
width follows, together with the page fold too; switch the kick's slot off: Random All / Sound / Rhythm leave it alone,
the tab turns blue when folded; save and reopen; Clear all); 27c (drag a file into a fresh device: it plays a locked loop; Random clock on a
locked kick changes its rhythm; Pitch off on a file ignores the global Pitch; Grain square starts off); 27a (a fresh device starts at Quant 100 %, Lock, Bars 1; the squares on the Play / Pitch /
Env / Filter / Repeat / Grain tabs: off = hollow square, dimmed dials, the sound loses that section (kick with Filter off stays
unfiltered), Random All / Sound / Rhythm / file never changes an off section, save and reopen, memory slots, Undo, Init / Clear
turn them on; the page panel is 14 px wider and fold still works); 25a (Mix: a file's stereo cell at 0 = mono, 200 = wider, double-click = 100 %,
header shows "dB · %"; a long name ends in "…" before the values; Random until the order leaves Weighted: the violet
bars go; save, reopen: stereo values come back); 18b RANDOM panel (All / Sound / Rhythm each change only their part,
low depth = a nudge, Undo after each; Clear all under Drop asks twice); 18a Mute (press twice = sound back); 16b Solo
(strip and Mix, back after reopening), Undo (greyed when empty), Mix faders and M / S, Limit at 0 / 10 / 60 / 100
(clipping only from 75, no crackle). If saving fails: `state: …` lines in the Max window, INSTALL.md "Checking a set
file".
