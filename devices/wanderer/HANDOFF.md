# Wanderer — Handoff

_Last updated: 2026-12-14 (build 2026-12-14l)_

## What it does
A Max for Live instrument (Live 11 / Max 8, Intel Mac). Up to 16 audio files are sliced (Hits or Notes detection,
inside a per-file slicing range); each file's stochastic clock plays its slices in time with Live (Free) or repeats a
captured / generated loop (Lock). Per-file settings have a value, a per-hit range (outer ring, scaled by Chaos), a mode
(fixed / rnd / walk) and per-section switches. Around that: Random (Rhythm / Sound / All, each with a depth, plus
Random file and Random <tab>; the RND panel picks which files they touch), Macro, Mutate, Undo, 8 memory slots with an
automatable Slot and Slide, Quant (per-file Quant + a master that loosens), Drift, Key mode (Key + Scale), Allow
switches, Solo / Mute, a Mix view (per-file Vol / Stereo / Mute as Live parameters), global Length / Attack / Release /
Filter / Pitch / Steps / Fine, an output chain (Even, Comp, Stereo, Volume, Limit), two fold tabs, and the Drumgen bus.

## Current state
- Build **2026-12-14l** (Max window: `wanderer~ 2026-12-14l (engine) ready`, `wanderer: patch 2026-12-14l`). The user
  reported 13h working in Live and tried 14j / 14k (Hold stuttered: fixed in 14l). 13i, 14k and 14l not yet tried in
  Live; 14j's layout was approved from the generator's render (`design/ui-sound-penv-hold-mockup.png`). Offline tests all
  pass, 0 warnings, 0 allocations in `process()` across the suite.
- Device 169 px tall, 1407 px wide with both folds open, 1100 with both folded (the default): the file settings page
  folds 246 px, the RND panel 61 px.
- 109 Live parameters (62 per-file engine values incl. `UNSURE`): 61 device parameters (9 of them hidden stores, 6 hidden / stored-only helpers: Drop, Init,
  Clear, Random file, Page Folded, Random Slots Folded) + 48 Mix parameters (`<n> Vol`, `<n> Stereo`, `<n> Mute`).
  Per-file Quant and Drift are engine values, not Live parameters.
- Last changes (13a-13h, 12-13), each confirmed by the user in Live:
  - Knobs follow the RULEBOOK knob standard (Carbon drawing under a see-through `live.dial`; see Decisions).
  - Knob keys (arrow keys, Delete, typed number + Enter) work: the `clear` loop into the drop strip was what blocked
    them (found by cutting the device down; the strip is see-through now).
  - Free / Lock / Mute / Solo under the waveform: drawn by `wanderer.fstrip.js`, clicked through transparent
    Button-mode live.text (not parameters); Mute / Solo switch on and off.
  - Live no longer asks to save after a save (Mutate stopped autosaving; the strip buttons stopped being parameters).
  - Three files dropped together all load (Live's TEMP copies are read at once).
  - Length on a long slice is a share of the time to the next hit (13b); Drift reaches 1/32 bar per 100 % (13h);
    Stereo starts at 25 %; the global Drift starts at 25 %; Random rolls each file's Drift over 0-100 %.
  - RULEBOOK adherence pass (13f): "meter" sent only on change, stoppable slicing, allocation test.
  - **Slide morphs locked loops (13i;** user: "the slide doesn't feel like a slide"; approved from rendered
    auditions): see Decisions "Slide".
  - **14j:** hits never play into the next slice and always fade out inside it; **Hold** (under Release) repeats the
    slice's end for long tails; **P.Env** (right of Pitch) scales every pitch envelope and glide; the TIME | SOUND |
    VARIATION panel on one cell size (see Decisions "One grid").
  - **14l:** the TIME section is titled **RHYTHM** (user: more intuitive; parameter names unchanged); **Hold** freezes
    the slice's end with grains (14j's loop stuttered); the Pitch page's **Unsure notes: Play | Skip** per file.
  - **14k:** P.Env -100..+100 % (below 0 every pitch envelope is flipped); Key mode moves unclear slices (chords,
    overlapping notes) by octaves only; Random sets a file's pitch range (ring) up to 50 % (was 25 %).

## Layout (left to right; `ORDER` in the generator)
- **Files + Slicing** (`files`): FILES list (`wanderer.files.js`: cells 1-8 left, 9-16 right, number + name, a 2 px
  status mark: accent locked, white soloed, grey muted; hit glow), the Drop strip (see-through `live.drop`, drawn by the
  panel view), Clear all; SLICING: Sens, Min len, Hits | Notes.
- **Waveform** (`wave`, `wanderer.wave.js`): tabs Wave | Mix | Feel. Wave: slices, weights, Key note bars, the slicing
  range markers (drag start / end, double-click = default, re-slices on release). Mix: per-file faders, Stereo, M, S,
  numbers, with 82 invisible Live controls laid over them (shown only in Mix). Feel: per-file Quant, Swing and Drift
  rows with resets. Strip under it: Free | Lock · Mute | Solo · Init | Clear · Random.
- **File settings page** (`ptab` fold tab + `page`, `wanderer.page.js`, folded by default): tabs clock, slice, play,
  pitch, env, filter, repeat, grain, detect, each with its section switch and Random <tab>; its knobs are drawn like
  Live's Vertical dial.
- **RHYTHM | SOUND | VARIATION** (`master`, one panel; RHYTHM was titled TIME until 14l): RHYTHM: Density (big), Length | Steps, Fine; Free | Lock + Bars,
  Quant, Drift; Random Rhythm + depth, Quant to. SOUND: three cell columns, each a stack: Attack over Pitch (big);
  Release, Hold, P.Env, Random Sound; Filter, Key, Scale, depth. VARIATION: Macro (big), Chaos, Mutate; Allow 3 x 2;
  Random all + depth; Undo on the title line.
- **RND** (`rtab` fold tab + `rsel`, `wanderer.rsel.js`, folded by default): which files the Random buttons change.
  The fold tab shows lit when Random is selective.
- **Memory** (`wanderer.memory.js`): 8 cells, the Slot menu right of the title, Store, Clear Slot, Slide.
- **Out**: Volume (big), Stereo | Even, Comp; the gain-reduction bar under Comp (`wanderer.gr.js`); Limit on the strip
  line; L | R level meters (`live.meter~`).
- Panel views (`wanderer.panel.js`, background jsui per viewed panel: files, master, memory, out) draw the panels,
  titles, dividers, labels, depth bars and the drop strip from `SPEC`, which the generator writes into the .js.

## Structure
- `source/engine/` (header-only C++17, no Max deps): `params.h` (`PDEF`, `TABS`, `FEEL_MAX`, `DRIFT_MAX`), `types.h`
  (slice table, loops, rings, globals `G_*`), `player.h` (audio thread: clock, Lock, Drift, bursts, voices x
  tape / grain, SVF, Comp, limiter), `analysis.h` (Hits / Notes), `pitch.h` (each slice's note), `model.h` (main
  thread: files, `runSliceJob`, Random, patterns, memory, Mutate, Solo, Undo, load / save, bus), `state.h`,
  `version.h`.
- `source/projects/wanderer_tilde/wanderer_tilde.cpp`: the Max wrapper (buffers `---w1..16`, slicing worker thread
  with a stop flag, `start_load`, `persistFile`, the 15 ms tick, info outlet 2, store outlet 3).
- `Wanderer/`: the shipped folder. Views `wanderer.page.js`, `.wave.js`, `.files.js`, `.memory.js`, `.rsel.js`,
  `.panel.js`, `.knob.js`, `.fstrip.js`, `.gr.js`; scripts `wanderer.collapse.js` (folds), `wanderer.drop.js`.
  `Wanderer.amxd` / `.maxpat` come from `tools/build_device.py` (never hand-edit; reads `version.h`).
- `tools/tests/`: `engine_test.cpp` + `harness.h` (`g++ -std=c++17 -O2 -Wall -o engine_test engine_test.cpp
  -lpthread`; `./engine_test` runs all, `./engine_test <group>` one: detect start lock save clicks buttons buzz
  loopshare rep kept stores solo randgroups stereo switches lockfix gfilter bus slotauto gattack grelease lenfloor
  backlog key slotglobals mixparams reroll offset feel range longslice mutebtn selfsave limit cpu alloc stopjob
  nameonly slidemorph sliceend); `render_hash.cpp` (sound unchanged by refactors); `pitch_eval.cpp` (note detector, in CI);
  `pitch_proto.cpp` (its bench). Sanitizers: `-O1 -g -fsanitize=address,undefined`. The wrapper can be
  syntax-checked against max-sdk-base with stub `MacTypes.h` / `libkern/OSAtomic.h` (RULEBOOK).
- `tools/preview/render.mjs`: draws the generated device (every jsui runs its real .js through an mgraphics shim;
  live.dial at its measured geometry) to `design/preview.png`, for layout checks before a Live test.
- `tools/probes/knob_probe.py` -> `probes/KnobProbe.amxd`: the probe behind the knob standard.
- `design/`: approved mockups, newest `ui-native-knobs*.png` (knobs), `ui-redesign-v2*.png` (layout),
  `ui-slice-range-mockup.png`; older ones kept for reference.
- CI `.github/workflows/wanderer.yml`: tests, universal Mac build, release zip `wanderer-mac.zip` at `wanderer-latest`.
- Flow: `phasor~ 1n @lock 1` -> `wanderer~ ---wnd` -> `plugout~`. Controls -> `prepend <name>` -> wanderer~.
  Outlet 2 -> every view, `[route fstate cleararm gset relink undo]`, `[route bus]`. Outlet 3 -> `[route getstate
  st0 ... st8]` -> 9 hidden `[pattr st<k>]` (store 0 = the device, 1-8 = one memory slot each).
  `live.thisdevice` -> `init`, the transport / tempo observers, the track name; it bangs no control.

## Parameters
Per file: `PDEF` tabs clock, slice, play, pitch, env, filter, repeat, grain, detect, plus switches SWPLAY..SWGRAIN, Mix
VOL / MSTEREO, per-file Quant, Swing, Drift and the slicing range (`rstart`, `rlen`). Global Live parameters: Density,
Length, Steps (-32..32), Fine (-50..50), Lock Mode, Lock Bars, Quant, Drift Amount (0-200 %, default 25), Quant To,
Random Rhythm + Rhythm Depth, Attack, Release, Filter, Pitch, Key (- / C-B), Scale, Random Sound + Sound Depth,
Macro, Chaos, Mutate, Allow x 6, Random all + Random Depth, Undo, Clear all, Slot (- / 1-8), Store, Clear Slot,
Slide, Hold, Pitch Env (P.Env), Detect Sens / Min Len / Method, Volume (-70..+24 dB), Stereo (0-200 %, default 25), Even, Comp, Limiter, and
the hidden ones above. Clear all resets the globals in `GSET`.

## Decisions (and why)
- **C++ engine, not gen~** (gen~ compiled silently to zero; C++ is tested offline). One object for all 16 files.
  Model on the main thread, player on the audio thread, rings between; the audio side never allocates (tests `alloc`
  and the suite count it). A command that doesn't fit the ring waits in `Model::backlog`; hit reports are skipped when
  the report ring has < 1024 free; `Player::releaseAll()` frees everything at teardown.
- **Slicing** runs on the wrapper's worker thread; results carry a generation number; a stop flag ends a job at its
  next step when the device is deleted or a newer job for its slot arrives (deleting Wanderer never waits for a long
  file).
- **Drops:** `live.drop` hands over a path, or only a name for Live's `TEMP-...` copies, which last only until the
  next drop. A name-only file is read into its slot at once (`loadBuffer(..., now)`); a file with a folder waits for
  the slot's 30 ms fade. After it loads, a name-only file is kept as a WAV in `~/Music/Wanderer Samples/` and that path
  is saved. A name-only drop onto a sounding slot can click (no fade); drops go to the selected empty slot, else the
  first empty one, so it is rare.
- **The drop strip is a see-through `live.drop`** drawn by the files panel view: Live writes the dropped file's name
  into it, and the only other way to hide it (a `clear` back into the strip) took every knob's keyboard.
- **No load bang into any Live control** (the generator refuses one): Live sends every parameter's value when the
  device opens, and a bang flips Toggle buttons. So every control sets state from a value, never flips on a message
  (13c: a hidden Mute flipped at load and file 1 came up silent).
- **Knobs** (RULEBOOK "Knobs"): each is `wanderer.knob.js` (front-layer jsui, `ignoreclick`, Carbon: track
  2.8 / 3.4 px, bipolar from 12 o'clock, value Menlo 7.5) under a `live.dial` on the same rectangle with every colour
  alpha 0, showname 0, shownumber 1. Vertical (30 x 36, ring r 12.2) for normal knobs, Large (50 x 48, r 17.25, drawn
  7 px in from the left) for Density, Macro, Volume, Pitch (`NATIVE`, measured). Live draws its controls above a front
  jsui, so the dial takes drag, double-click, keys and automation. The generator checks every pair.
- **Buttons:** visible buttons are Live parameters in Toggle mode (Live drew Button-mode ones round and never lit
  non-parameter ones). One-press buttons spring back (`[deferlow] -> set 0`). Where a button must not be a parameter
  (the strip under the waveform, which the device would otherwise set itself and so mark the set changed), it is a
  transparent Button-mode live.text over a drawing, every press a `[t b]` -> message, and the engine flips.
- **Saving:** 9 hidden pattr blob stores (a full session ~67 000 numbers; one Max message holds 32 767). Load asks at
  0 / 300 / 800 ms, "new device" at 1.5 s; own echo skipped; nothing saved or loaded while `settling()`. Only real
  edits save (`dirty`); playback, Mutate and meters never do, so Live doesn't ask to save after a save.
- **Mix parameters** are invisible Live controls over the Mix view (`mxv/mxw/mxm<f>`; numbers, Solo, the tabs are
  plain buttons `mxn/mxs<f>`, `mxt`, `mxu`). `wanderer.wave.js` shows them only in Mix and writes a value only when
  that file's value changed elsewhere (`pecho` wraps a parameter's own change): a device writing its own parameter
  switches its automation off. Volume / Stereo are not in memory slots or Undo for the same reason.
- **Slide** (recall over Off / 1/4 / 1 / 2 / 4 / 8 / 16 bars, by song position while playing): number settings
  blend per hit (A -> B by the slide's progress `sl`), choices switch per hit with chance `sl`, section switches at
  halfway. A locked loop can't be blended, so it **morphs** (`Model::Morph`, `startMorph`, `morphTo`,
  `followSlide`): both loops over the longer length (the shorter repeated), compared on the 1/32 grid; the steps
  that differ switch to the stored loop one at a time in an order drawn at the recall, as the player's progress
  (`slideNow`, `slideIdNow` atomics, C_SLIDE id) moves; shared steps never change; at the end the stored loop plays
  exactly (its own length). A Free / Lock change happens halfway. A recall during a slide restarts from the current
  blend (`blendInto` on the recall's C_PARAMS), not from the unfinished slide's end (that jumped). Slide Off = all at
  once. Test `slidemorph`. Triplets with 32nds can put hits very close (flams): the user's musical choice, left as is.
- **Slice ends (14j, user):** a tape hit never reads past its own slice's end and its fades always end inside the
  audio it reads, whatever Length, Gate, Attack, Release or pitch ask (11-20a let Attack / Release read on into the
  next slice: its attack came through). Attack / Release may read on to the slice's end. A hit wanting more sound
  than that: **Hold** off squeezes its fades into what is there; **Hold** on repeats the last part it plays (half of
  it, 60-400 ms; reversed: the part near the slice start) with the loop crossfade while the tail fades (a sampler's
  release loop; 14l: a **freeze** instead, user: the loop stuttered: 20 ms before the tape reaches the slice's end it
  crossfades into 4 grains read at random spots of the slice's last part, half the played part, 60-400 ms;
  grains 80 % of it, 30-250 ms, lengths ±25 %, no pitch spread; `Voice::fzOn / frz`). Every part also has its 2 ms
  edge fades. Tests `gattack`, `grelease`, `sliceend`.
- **P.Env (14j, 14k):** -100..+100 %, default 100: scales every file's pitch envelope (below 0 flipped: a sweep from
  above comes from below) and glide (by the size only), so in Key mode notes can start straight on the key's note (the
  envelope and glide are never snapped). Key mode snaps file Pitch + per-hit pitch + global Pitch to the scale on
  slices with a sure note; unsure (chords, overlapping notes): octaves only (14k, user: a fourth or fifth from an
  unknown note can leave the key; each does from one note of any seven-note scale); none (drums): free.
- **Random pitch:** the base within about +-3 st; the per-hit range (ring) 0 in 3 rolls of 10, else up to 50 % (14k;
  was 25 %): per hit up to +-24 st at Chaos 50, +-48 at 100 (offset = ring x Chaos / 50 x 48 st; Macro adds up to
  25 %). A ring set by hand can reach +-48 / +-96.
- **Note detection checked on a real file (14k, user's Bell_Melody_B_01):** 36 slices (Hits = Notes), 32 sure, the
  same note with the start moved 2-80 ms later (within 3 cents); the 4 unsure ones are a new note over the previous
  note's ring (correct). Ableton pack samples ("able" AIFC) are encrypted: test with an export or the kept WAV.
- **Unsure notes (14l, user):** per file (`UNSURE`, the Pitch page, Play | Skip, never rolled, in slots). Skip: while a
  key is set, slices whose note is unsure (red) are not played: `Player::ok()` treats them like switched-off slices
  (free hits choose others; a locked hit moves to the nearest playable slice). Test in `key`.
- **Theme:** stays Carbon v2 (14l: the user tried machined / glow / hairline / soft-edged variants from renders and
  kept v2).
- **One grid (14j, user: "uniformity"):** small knobs 37 apart in TIME and VARIATION; one strip cell U = 38.25 (half of
  Free | Lock) for every Random (Time, Sound), depth bar, Allow, Undo, Hold and SOUND's Key / Scale; Random all two
  cells. VARIATION is three cells wide (118.75); SOUND has the same three cells, each knob centred over its cell (13i's
  rule). TIME's Length | Steps line has a full 7 px gap each side (`G_LINE`). Measure every box after a change and
  render the preview before showing it (a failed render once showed a stale picture).
- **Memory slots** hold the files only (settings, Free / Lock, loops), never global controls or the mix: a recall
  moving an automated control turns its automation off. Slot (the menu) recalls without an Undo step and ignores
  empty slots; cell clicks never touch the Slot parameter (11-06a: Live sent an older value back).
- **Quant:** the per-file Quant leads (100 % = on the grid); the master only loosens files below 100 (`fileQ ^ (1 /
  master)`). Each hit has a feel push from its seed (`hitFeel` x min(`FEEL_MAX` 1/64 bar, 45 % of the wait)), so
  locked loops repeat their feel exactly. Quant decides only where hits start, never fade-ins.
- **Drift:** locked hits only; each hit index walks (`drift[i]`, -1..1, one step per pass, reset when its seed
  changes); push = walk x min(fileDrift x global (0..2) x `DRIFT_MAX` 1/32 bar, 45 % of the wait), after Quant. The 45 %
  limit keeps hits in order, so at high Drift on busy 16ths the full reach shows only on sparser loops.
- **Length** is a share of the shorter of the slice and the time to the next hit (`gapWn`; 13b: a small Length on a
  long slice played seconds). A hit reads at least 10 ms. Random rolls Length 15-100 % on its own (user 12-13 kept
  15 %; 55 % would match the pre-13b average after Random); Start and Gate share one "how much is heard" budget.
- **Random:** groups Rhythm = clock + repeat, Sound = slice, play, pitch, env, filter, grain; Detect never rolled. On a
  locked file below 100 % depth, All / Rhythm re-roll a counted share of the loop's audible steps (at least one) and
  keep the rest. Undo (8 steps, not saved) before any Random, Init and a clicked slot recall.
- **Steps / Fine:** one offset on the song position (whole notes); Steps switches on a bar line and re-aligns each
  clock like a jump; Fine follows at most half the song's speed, so the position never runs backwards.
- **Global Attack / Release:** Attack right adds `1 s x g^2` in front of the hit (it swells); Release adds a tail
  `1.5 s x r^2` after the burst / Loop caps; both only within the slice, or held (Hold; see "Slice ends"). Env
  switched off = untouched.
- **Key mode:** `detectNote` per slice in `runSliceJob` (YIN 38 Hz-4.2 kHz, the note held longest decides; sure /
  unsure / none); a sure slice plays its note + the asked move snapped to the key; unsure ones snap to 0 / +-5 / +-7 /
  octaves; the waveform shows white / red / grey note bars.
- **Output:** Even (per-slice opening loudness), Comp, Stereo (smoothed), Volume, Limit (0 off; <= 10 a -0.3 dB
  catch; up to +18 dB drive, tanh from 75; 2 ms lookahead). Comp / Limit coefficients once per block.
- **Gain-reduction bar** is a jsui redrawn per quarter dB; the engine sends `meter` only when that changes. A
  user-chosen exception to the RULEBOOK's "moving parts out of jsui" (13g's `live.meter~` looked worse to the user).
  The file list's hit glow and the waveform's hit flash also animate in jsui on short timers after hits; the user
  chose to leave them (they work; moving them means rebuilding those views).
- **Folds:** `wanderer.collapse.js` reads the fold tabs' values itself (a bang would flip them), finds boxes by
  position (no renaming), moves / hides them and sends `setwidth` to `live.thisdevice`. The patch file is always the
  expanded layout.
- **Drumgen bus** `drumgen_wanderer_bus` (the one CONVENTIONS exception): `who` -> `here <id> <track>`; `load` fills
  empty slots only and answers `loaded`; `bye` on free. Every message names sender and target by device id.
- Fades S-shaped (>= 3 ms attack, 4 ms release, 5 ms cut); loops crossfade their end into what precedes the start.
  Section switches and later params sit last in `PDEF`, so older sets open with neutral values.

## Rejected approaches
- A dict (or its name) in the pattr; box-level-only `parameter_enable` on a pattr: Live saves an empty blob / a name.
- One store for everything: over Max's message limit. FluCoMa: extra install, queue stuck in long sessions.
- 16 hidden `live.drop` holders fed with `set`; resolving drops in the external: neither worked in Live.
- `clear` sent back into the live.drop after each drop: it took every knob's keyboard (13g removed it, keys came back).
- Reading Live's TEMP copies 30 ms after the drop: only the latest copy still exists then (13h).
- A load bang to the controls: not needed (Live sends the values) and it flips Toggle buttons. It was not the knob-keys
  cause (13f).
- Non-parameter Toggle-mode live.text as on / off buttons: Live never shows or leaves their on state.
- Hidden-parameter buttons that the device sets itself: Live then marks the set changed after every save (13e).
- Knobs as see-through `live.slider` (double-click unreliable), see-through `live.numbox` (only the top ~25 px
  responds), Live-drawn dials (look mismatch), a jsui over a visible dial (Live draws the dial on top).
- Live's `live.meter~` for the gain-reduction bar (13g): the user preferred the jsui bar.
- Reading past the slice for Attack / Release (11-20a to 13i): the next slice's attack came through the tail.
- Hold as a repeating loop of the slice's end (14j): stuttered (16 repeats a second on short slices); the grain freeze
  replaced it (measured on single tails: drums 4.9 -> 2.9 dB wobble; the user preferred it by ear on the bell too).
- Carbon v3 candidates (14l renders): machined grooves / lit edges, glow halos, hairline tracks, feathered strokes,
  rounded strokes: the user kept v2.
- Hold as a seventh Allow button (user: six is the right number); SOUND layouts on Time's columns, a mirror of TIME,
  a fourth column with a hole, P.Env in the top row (14j mockups): not uniform / Key, Scale too long.
- Random's Length floor at 55 % (to undo 13b's shorter hits after Random): the user kept 15 %.
- Collapsing by `devicewidth` (Live ignores it); renaming boxes to script them (risks parameter names).
- A full-size background panel drawn over every control; background-layer extras (never showed).

## Known issues
- Old sets (15k / 15l, the legacy device) open as a new device. Live's undo of a save step is not followed.
- Slot automation indicator not built: Live doesn't tell a device whether automation is active.
- Random file (strip under the waveform): its Info says it uses Random All's depth, but `randomFile` uses `depth[1]`,
  which no control sets (always 100 %). Fix the text or wire it to All's depth (ask first).
- A name-only drop onto a sounding slot skips the fade and can click.

## Next step
Live test 14l: the panel title reads RHYTHM; Hold on, Release 100 %: a smooth held tail, no stutter; Pitch page,
Key set, Unsure notes Skip: the red slices stop playing (Play brings them back). Live test 14k: P.Env -100 % flips the
sweeps; in Key mode chords move only by octaves. Live test 14j: Release 100 % with Hold off: tails end with their slice, nothing of the next slice heard; Hold on: a
long, smooth held tail; short Length / high pitch: no clicks at hit ends; P.Env 0 % on a pitched melody in Key mode:
notes start straight on key; the panel looks as in the mockup. Also 13i: two slots with different locked loops,
Slide 4 bars: the new loop arrives step by step. Open choices to raise when work resumes: the Random file depth (Known issues); whether
the hit glow / flash should ever leave jsui (would need a mockup).
