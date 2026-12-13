# Wanderer — Handoff

_Last updated: 2026-12-12_

## What it does
A Max for Live instrument (Live 11 / Max 8, Intel Mac). Up to 16 audio files are sliced (Hits or Notes detection);
each file's stochastic clock plays its slices in time with Live (Free) or repeats a captured/generated loop (Lock).
Per-file settings have a value, a per-hit range (outer ring, scaled by Chaos) and a mode (fixed / rnd / walk), and
per-section switches. Random (All / Sound / Rhythm, a slot panel choosing which files they touch), Macro, Mutate,
8 memory slots with Slide (automatable), Quant, Key mode (Key + Scale), Allow switches, Solo/Mute, Undo, a Mix
view, live global Length / Attack / Filter, an output chain (Even, Comp, Stereo, Volume, Limit), two fold tabs,
and the Drumgen bus.

## Current state
- Build **2026-12-13h** (Max window: `wanderer~ 2026-12-13h (engine) ready`, `wanderer: patch 2026-12-13h`). Offline
  tests all pass, 0 warnings. Device 169 px tall: 1381 px wide with both folds open, 1074 with the file settings page
  and the Random slots folded (both folded by default; 13a: + 16, 1397 / 1090). 111 Live parameters (per-file Quant / Drift are engine values).
- 13h:
  - **Three files dropped together all load** (user 13g: only the last one did, the first two red; Max window: buffer~
    "can't open" the first two `TEMP-...` names). Live hands its copies over by name only and keeps just the latest,
    so a name-only file is read at once (`Host::loadBuffer(f, path, now)`, `start_load`) instead of after the slot's
    30 ms fade; a file with a folder still waits for the fade. Test `nameonly`. A name-only drop onto a sounding slot
    may click (no fade): rare (drops go to the selected empty slot, else the first empty one).
  - **Drift reaches twice as far** (user: "double it again"): `DRIFT_MAX` 1/32 bar per 100 % (1/16 at 200 %; was 1/64
    and 1/32); still never past 45 % of the wait before the hit. Feel (per-file Quant looseness) unchanged.
  - **Stereo starts at 25 %** (user): dial initial value and the player's default; saved sets keep theirs.
  - **The gain-reduction bar is the jsui again** (user: Live's meter in 13g looked worse): `wanderer.gr.js`, redrawn
    per quarter dB; a user-chosen exception to the RULEBOOK's "moving parts out of jsui".
  - 13g's drop-strip change fixed the knob keys (user 13g: arrow keys and the other actions work).
- 13g:
  - **Knob keys, second try (confirmed).** 13f's removal of the load bang did not help (user 12-13: still no arrow keys). The other
    patch link that only W1-W3 of the cut-down copies had: after each drop the strip's output went through
    deferlow -> [t b] -> "clear" back into the strip. That loop is gone; the live.drop is see-through (every colour
    alpha 0) and the files panel view draws the strip's outline and "Drop files here" under it (SPEC kind "drop"), so
    the file name Live writes into it is never seen. Confirmed in Live (13g).
  - The gain-reduction bar was Live's own meter here (live.meter~ via [sig~]); back to the jsui in 13h.
- 13f:
  - The load bang to the controls is gone (Live already sends every parameter's value as the device opens); the
    generator refuses one. It was not the knob-keys cause (see 13g).
  - **Mute / Solo under the waveform switch off again** (13e: a non-parameter Toggle live.text never left "on"): the
    four strip buttons are Button-mode presses, `[t b]` -> "flock 0 / 1", "fmuteflip", "fsoloflip"; the engine flips.
  - The Random slots panel is called **RND** (user: "Slots" no longer said what it is for).
  - RULEBOOK adherence (user 12-13 asked for a check): the engine sends "meter" only when the gain-reduction bar would
    change (was 25 a second, idle too); a slicing job stops at its next step when the device is deleted or a newer job
    for its slot arrives (`runSliceJob(..., stop)`, test `stopjob`); test `alloc` and the whole suite count
    allocations inside `process()`: 0.
  - Still against the RULEBOOK: the file list's hit glow and the waveform's hit flash animate in jsui on timers (50 /
    40 ms, only for a moment after hits); the rule wants moving parts out of jsui. Not a code swap: they live inside
    views with clickable cells and the Mix controls on top. User 12-13: leave them as they are for now (they work).
- 13e (user: "after saving, Live still asks to save"; removing Wanderer stops it):
  - **Mutate no longer saves by itself** (it saved every 30 s while a mutating loop played); the evolved loop goes into
    the set with the next real save. Test `selfsave`: 90 s of a mutating loop, no save; a file edit still saves.
  - **Free / Lock / Mute / Solo under the waveform** are no longer Live parameters (as hidden parameters since 12-12c
    the device set them itself whenever the file changed): `wanderer.fstrip.js` draws them (lit from `fstate`),
    transparent non-parameter live.text buttons over it take the clicks (`clearbutton`). 107 Live parameters.
  - The Slots panel no longer sends "textoncolor" (live.text has none: a Max window error since 11-25a); the generator
    no longer writes that attribute.
- 13d (user: 12-12c capped Random's Drift without asking): Random rolls each file's Drift across the full 0-100 %
  (no forced zeros; PDEF rhi 1.0); the global Drift (Time) starts at 25 % (dial init, Clear all, player default).
- 13c: **no sound at load fixed** (user 13b: file 1 came up muted). Live sends every parameter's value when a device
  opens; since 12-12c the Mute / Solo buttons under the waveform are (hidden) parameters, and the engine flipped mute on
  any `fmuteflip`, so the load value muted file 1. Now `fmuteflip v` / `fsoloflip v` set the state (no value = flip,
  as before for other senders); Free / Lock under the waveform go through `[sel 1]` (only switching one on acts, so a
  load 0 cannot unlock file 1). Test `mutebtn`.
- 13b: **knobs follow the RULEBOOK's knob standard** (written 12-13 from the knob probe, v4: user confirmed look, drag,
  double-click): each knob is a front-layer jsui `wanderer.knob.js` (Carbon: track 2.8 / 3.4 px, butt ends, bipolar
  from 12 o'clock, pointer 0.25-0.95 r, value Menlo 7.5) under a `live.dial` with every colour transparent (no corner
  brackets), both on the same rectangle (Vertical 30 x 36, Large 50 x 48, measured offsets in `NATIVE`). The dial
  feeds the drawing ("prepend v"); `loadmess cfg lo hi unit` sets its range. The generator checks pairs, order, front
  layer and every dial colour transparent. Layout as 13a (13a's Out two columns and offsets kept).
  - **Length on long slices:** Length is now a share of the shorter of the slice and the time to the next hit
    (`gapWn`: locked = the hit's wait, free = to the next grid; repeats keep the slice). Test `longslice`: an 8 s
    slice at Length 10 % plays 12 ms, not 0.8 s.
- 13a: **every knob is Live's own `live.dial`** (approved mockup `design/ui-native-knobs*.png`; measured in Live with
  the knob probe `probes/KnobProbe.amxd`, `tools/probes/knob_probe.py`): Vertical (appearance 0: ring ~25.6 px, value
  17.3 under its centre) for the normal knobs, Large (3: ~36 px, value 25.5 under) for Density, Macro, Volume and
  Pitch. Live draws ring, arc, pointer and value; the whole ring and the number take the mouse; double-click resets
  every time (user, probe). Free (4) draws the same as Large whatever the box size. Labels stay in the panel views;
  the views no longer draw knobs (`vknob` -> live.dial; `ring_geom` = the measured geometry). Whole-number knobs are
  Int parameters ("30 %"). The 12-12f/g number boxes and lower halves are gone. Sound is 120 wide (3 x 40) so the
  Large Pitch fits beside Key / Scale; Sound's Random + depth moved under Key / Scale. The file page draws its knobs
  like Live's (r 12.2, 1.6 px line, round 1.8 px pointer from the centre). The preview draws live.dial as measured.
  Unknown: whether Live draws a range around 0 (Density -100..100) from the centre or from the left.
- 12-12g: **big knobs respond over their whole height** (user: the lower half of Density / Macro / Volume did not
  respond; Live seems to answer only about the top 25 px of a number box). Each big knob has a second, hidden number
  box (`<name> Lower`, `parameter_invisible` 2) on its lower half, wired into the real one, which sends it "set" back.
  114 Live parameters (3 of them these hidden halves).
- 12-12f: **every knob is a see-through `live.numbox`** (the 12-12e test: the user found double-click resets every time
  on them, rarely on the sliders). **Depth bars fixed:** the panel view only kept values for knobs, so the bars never
  redrew (they looked stuck at 100 %); it now keeps bars too. The bars stay horizontal see-through `live.slider`s.
- 12-12e: **A / B test of the knob controls** (user: double-click resets "only sometimes, mostly not"): the TIME
  knobs (Density, Length, Steps, Fine, Quant, Drift) have a see-through `live.numbox` under them (`NUMBOX_KNOBS`), every
  other knob the see-through `live.slider`. Why: a slider spreads the whole range over its ~30 px, so 1 px of wobble
  between the clicks is a drag and Live drops the double-click; a number box drags at a fixed speed. Unknown: what
  typing into an invisible number box does. Same parameter names, so sets carry over either way.
- 12-12d:
  - **Slicing range** (mockup `design/ui-slice-range-mockup.png`): per-file `rstart` / `rlen` (fractions, PDEF last,
    tab "detect": never rolled; kept out of Undo and the slots; Init leaves them). The Wave view draws two markers
    (accent lines, 5 x 8 handles top and bottom) and dims what lies outside. Dragging the start moves the window (its
    visible length kept, stops at the file's end); dragging the end sets the length; double-click a marker = the
    default; on release `region <start> <length>` -> re-slice. `analysis.slice` now returns every cut;
    `runSliceJob` keeps the cuts inside the range and, past 256 slices, ends the last slice at the first cut that did
    not fit (`SliceResult.end`, `capped`); `analysisDone` then sets `rlen` to that window, so a long file's default
    is "start to the last full slice" and moving the start moves that window. The engine sends
    `wregion <start> <len> <end> <sr>`; the header shows "N slices · m:ss–m:ss" when the range is not the whole file.
    Test `range`.
  - **Drift at 200 % doubles** (`min(amount x DRIFT_MAX, 45 % of the wait)`, amount 0..2; DRIFT_MAX 1/32 bar since 13h); test: average push 1.9 x.
  - **Folds closed at load:** the fold tabs no longer get the load bang (a bang flips a Toggle-mode live.text, which
    opened both); `wanderer.collapse.js` reads their values itself (`getvalueof`, default folded). The generator
    refuses a Toggle-mode live.text in the load bang.
  - **Volume** up to +24 dB (was +6).
- 12-12c: **redesign v2** (approved mockups `design/ui-redesign-v2.png`, `-open`, `-guides`; the user: "maximise
  readability, logic of where each function sits"):
  - **Order by scope:** Files + Slicing → this file (waveform: Wave | Mix | **Feel**; file settings page, **folded by
    default**: rarely used) → **TIME | SOUND | VARIATION** (one panel, `master`) → Slots → Memory → Out. The Random
    panel is gone: each section has its own Random on its strip line with a depth bar (Time: Random Rhythm, Sound:
    Random Sound, Variation: Random all; same parameter names, the depths are now see-through horizontal sliders
    over bars drawn by the panel view, `vbar`). **Undo** sits on Variation's title line.
  - TIME: Density big, Length, Steps | Fine; All files Free | Lock + Bars, Quant, **Drift**; Quant to (items now read
    "to 1/16"). SOUND: Attack, Release, Filter on three equal columns; Pitch under Attack, Key / Scale beside it.
    VARIATION: Macro, Chaos, Mutate; Allow 3 x 2.
  - **Vertical edges** (new RULEBOOK rule): boxes in different rows share column edges, one 2 px gap everywhere.
  - **Drift (engine):** per-file `drift` (0-100, PDEF last, tab "clock": rolled by Random Rhythm / All / Random clock,
    about half the rolls 0) and global `gdrift` (0-200 %, default 100; Clear all resets it). Only locked hits: each
    hit index keeps `drift[i]` (-1..1), one walk step per pass (`0.8 d + 0.5 u`), reset when the hit's seed changes
    (Mutate, re-roll). Push = d x min(1, fileDrift x global) x min(1/32 bar (13h), 45 % of the wait), added after Quant
    (works at file Quant 100). Messages `fdrift f v`, list `qdrift`, `qreset drift`; `qmaster` gets the global as its
    3rd number. Tests in `feel`.
  - **Buttons:** every visible button is now a Live parameter in Toggle mode (Live drew Button-mode ones with round
    ends, and non-parameter ones never showed their lit state: Free / Lock / Mute / Solo under the waveform). One-press
    buttons spring back (`[deferlow] -> set 0`); the former non-parameters are hidden parameters (`File Free`, `File
    Lock`, `File Mute`, `File Solo`, `Init`, `Clear`, `Random file`). The generator refuses a visible non-parameter or
    Button-mode button, and duplicate parameter names.
  - Menus have no outline; the Slot menu is 14 tall centred on the title bar; Limit has no triangle; the Comp
    reduction bar is 22 x 3, midway between Comp's value and Limit.
- 12-12b: **mockup 8 built** (`design/ui-mockup-8.png`, approved; the user's 12-12a screenshot showed Live drawing
  live.dial rings a fixed ~24 px and 1-2 px Max panels ~4 px thick, so the 12-12a layout came out uneven):
  - **Panel views** (`wanderer.panel.js`, RULEBOOK "Split the view"): Files, Groove / Shape, Random, Memory and Out each
    have one background jsui (under every control, `ignoreclick`) that draws the panel, the titles (2 x 10 bar, bold
    7.5, letter-spaced 1.2, bar y 8..18, baseline 16.5 everywhere), the 0.8 px dividers, the labels and every knob at
    Carbon v2 sizes (small r 9.5, Pitch r 13, Density / Macro / Volume r 18). Each knob's parameter is now a
    **see-through `live.slider`** (relative, vertical: drag up / down) over its ring and value, **same parameter names**
    as the old live.dials. The views get the values from the sliders' `[prepend name]`; nothing goes back. The layout
    is in the generator (`vknob`, `vline`, `vlabel`, `header`), written into `SPEC` in wanderer.panel.js at build; each
    view finds its part by its panel's width (the widths must differ: the generator checks). The generator also checks
    knob sliders are >= 14 px and >= 9 px apart in a row.
  - **Shared lines:** titles 8..18, content from y 24, last rows end at 161, knob-row label baselines 30 and 101 (line
    between at 88) in Groove, Shape, Out; the file page's first row starts on the top line too (no longer centred: it
    stays put when switching tabs); Slots and page / wave titles use the same letter-spaced title.
  - **Out:** + 13 px for a vertical L | R level meter (two `live.meter~`, 4 px each) right of the controls, 24..161;
    Limit on the strip line; the gain-reduction jsui is 8 px tall (only its top 2.5 px drawn).
  - **Quant reworked (user 12-12):** the per-file value (Quant view row, was "Follow") is now the file's **own Quant**
    and leads: 100 % (default) = always on the grid. The master Quant (Groove) only loosens files below 100: effective
    quant = `fileQ ^ (1 / master)` (master 100: the file's own setting; lower: further out; 0: fully loose; never
    tighter). Quant still takes Swing out. Param `fquant`, messages `fquant f v`, list `qfile`, `qreset quant|swing`.
  - **Swing / Quant sliders refresh after every Random** (file, tab, All / Sound / Rhythm: `sendMix()` added).
  - **Drop strip** is cleared after each drop (`[deferlow] -> clear`), so only "Drop files here" shows.
- 12-12a: **layout pass + Quant feel** (all approved by the user from mockups, `design/ui-layout-1212-mockup.png`,
  `design/ui-quant-tab-mockup.png`; the user asked for exact, measured symmetry):
  - **Layout rules:** in every panel the gap from its edge to the visible content is equal left and right (measured on
    the rendered device: 6 / 6, Memory and Out 4 / 4, Files 4.5 everywhere incl. both sides of its divider); dividers
    have equal gaps both sides (Groove | Shape 4.5, page tabs | content 4: tab list 51 px).
  - **Groove + Shape on one grid:** big column 41.5, small columns 30, 7 px gaps in both sections; labels of a row on
    one baseline. Groove: Density big, Length, Steps, Fine | Attack, Release, Filter, Quant on the same columns; strip
    Free | Lock, Bars, Quant to. Shape: Macro big, Chaos, Mutate | Pitch medium under Macro (the user uses it a lot),
    Key / Scale and Allow 3 x 2 beside it. Knob sizes in `KNOB` (big / mid / small / tiny), `knob()` places by centre.
  - **Random:** 80 px (was 87), rows nearer the title, **Undo moved here** from Shape (full width, strip line). The
    **slots fold tab now sits right of Random** (order Random | > | Slots), folded by default as before.
  - **Out:** Volume big, Stereo beside | Even, Comp centred as a pair, the reduction bar under Comp, Limit, meters.
  - **Files / Slicing:** Sens, Min len, Hits | Notes with equal vertical gaps; Notes font 6.4.
  - **File settings page:** no big knobs there (the user: just neat). Rows take the height they need (dials 56,
    buttons 25, 6 px apart) and the block is centred between header and strip; a row with fewer cells is centred on
    the 4 columns; choice buttons side by side (Engine, Filter Type, Repeat Spacing, Detect Method). The header names
    the file ("PITCH  4 · bass_upright"; from the `wave` message every view gets). **Swing left the Clock tab.**
  - **Quant tab** in the waveform panel (Wave | Mix | Quant; Groove's Quant / Quant to stay where they are): header
    "master 75 % · to 1/16" (`qmaster`), the numbers row, **Follow** and **Swing** rows of 16 sliders (Mix columns),
    each with a reset (`qreset follow|swing`: Follow 100, Swing 0), double-click = default. The view takes its own
    clicks (no overlays); from Mix the Quant tab is a new overlay `mxu` (Mix now has 82 overlays).
  - **Feel (engine):** each hit's natural time = its beat + swing + a **feel push** derived from the hit's saved seed
    (`hitFeel`: two hashes summed, -1..1, early and late equally likely) x min(1/64 whole note, 45 % of the wait before
    it). Quant pulls toward the grid as before, but per file: `qa = 1 - (1 - master) x Follow`. So master 100 = tight;
    looser = hits spread early and late; Follow 0 = this file stays tight; locked loops repeat their feel exactly (from
    the seed: nothing new saved, old sets get a feel too); Mutate / Rhythm re-rolls re-draw it with the seed. Free mode
    draws each hit's seed one hit early so its push sets its time (and Lock captures the same). **Follow** = new
    per-file param `follow` (0-100, default 100, last in PDEF: old sets load at 100), never rolled by Random, kept out
    of Undo and Memory slots like the mix. Messages `ffollow f v`, `fswing f v`; lists `qfollow`, `qswing`.
  - Tests: `feel` (early and late both present, max push, same feel every pass, Follow 0 / 50 %, master 100, lists,
    resets, Random leaves Follow, Free mode early + late).
- 11-26b: **Mix view buttons fixed** (the user: stuck in Mix, Solo does nothing). The invisible plain buttons over the
  Mix view (numbers `mxn<f>`, Solo `mxs<f>`, the Wave tab `mxt`) are live.text in Button mode, which sends a **bang**
  (Max reference), not 1 / 0 as 11-18b assumed; their `[sel 1]` dropped every click. Now `[route bang]` -> the
  `mixclick` message (a number, if one ever comes, still goes through `[sel 1]` so a 1-then-0 cannot flip Solo twice).
  The generator now refuses a Button-mode live.text wired into a `[sel]`. Mix's M / faders / Stereo were fine (Live
  parameters: toggles and sliders). The engine's Solo was checked offline: one press solos, `fstate` says so.
- 11-26a: **Carbon v2** (THEME.md v2, 2026-11-26): the neutrals "a quarter as cool" (panel `#1f1f20`, well
  `#100f11`, track `#4b4c4e`, text `#efeeef`, label `#b7b7b8`, ...), and displays v2: the waveform, the Mix faders and
  the slice weights are filled with the tint (accent 45 % into label) as a vertical gradient 55 % -> 8 % (the
  waveform's mirrored: strong at the peaks, faint at the middle) with a 0.9 px tint edge, instead of flat accent /
  light grey. Accent unchanged (`#9584d2`). Preview renderer gained mgraphics gradients.
- 11-25a: **theme "Carbon"** (mgrigonis0/Rshaper `THEME.md`, shared by all the user's devices; the user asked to
  retheme). Look only: engine and parameters unchanged (103, same names), layout unchanged except the knob labels.
  Greys carry the layout (panel `#1f1f1f`, well `#141414`, track `#4d4d4d`, text `#ececec`, label `#b8b8b8`); one
  accent, Wanderer violet (11-25b: `#9584d2`, 5.1:1 on the panel; the theme's `#a48eec` was too strong for the user), for dial arcs, On buttons, the bar before each title, the waveform, faders, a
  playing slice. The section colours (teal / blue / orange / violet / salmon) and the 9 page-tab colours are gone; Lock
  (was amber) and Solo (was blue) are accent like every On button; missing files and unsure notes use alert `#e8806e`.
  Titles: a 2 x 10 accent bar + bold 7.5 text, no rule under them. Knobs: the label is now a live.comment above a
  live.dial with `showname 0` (as the Random depth dials), value in Menlo. Buttons: off = 1 px track outline, on =
  filled accent; live.text / live.tab now get the `active*` colours (the ones Live draws with; the old device set
  mostly the inactive ones). Corners radius 1. Files list: status is a 2 px mark on the cell's left edge (accent
  locked, white soloed, grey muted). Preview: `design/ui-carbon-preview*.png` (before: `ui-carbon-before.png`), from
  `tools/preview/render.mjs`.
- 11-21a: **partial re-roll of locked loops** (`Model::rerollPattern`): Rhythm / All / the clock-or-repeat dice on a
  locked file below 100 % no longer throw the loop away. A whole new loop is generated from the nudged settings; both
  are laid on the 1/32 grid (the clock's finest value; Repeat's 1/64 stays inside its hit); of the steps where they
  differ audibly (hit count, slice, onset) exactly round(depth x count) are taken from the new loop, at least one
  (the user: a count, not chances, so 1-5 % always changes something); every other step keeps its hits exactly. The
  loop is swapped in place (`sendPattern(f, 0)`: seeks to where it is), no nudge. 100 % or an empty loop = the whole
  new loop + nudge, as before. Test `reroll` (4 bars: 5 % -> 2-3 steps a click; 50 % ~ 40; 100 % ~ 65; Undo).
- 11-20a: Groove tightened (`design/ui-groove-tight-mockup.html`; the user asked whether it was built, taken as the
  OK): column pitch MC + CG like Shape; Length/Filter, Attack/Release | Density/Quant, bar, Steps/Fine; strip:
  Free|Lock 40, "Bars", 1|2|4|8, **Quant to as a live.menu** (same parameter "Quant To"; 15 px buttons showed "1/1").
  **Release is a forced tail**: `relAdd = 1.5 s · r²` added to the hit after the burst / Loop caps and all of it fade
  (`ndc += relAdd`); the hit reads on past its slice up to the file's end (as Attack's swell). 50 % ≈ +0.375 s,
  100 % = +1.5 s, whatever Length is (11-18a's share-of-hit fade was inaudible on short hits). Env off untouched; at
  most 5 voices per file, so dense patterns cut the oldest tail. Render hash unchanged at 0.
- 11-19a: 11-18c still greyed a Mix lane while drawing automation: the echo of each value arrives after the next
  one, so "differs from the control" was true and the stale value was written back. Now the engine wraps the views'
  update for a parameter's own change in `pecho 1` / `pecho 0` and `wanderer.wave.js` never writes during it; for
  other messages it writes only files whose value changed in that message (and all on the first values after load).
  Rule: a parameter's own value never comes back into it.
- 11-18c: in 11-18b a click on a Mix fader showed its automation (the fix worked), but playing greyed it: every
  value the automation sent came back as "mixvol" and the view wrote it into the parameter again ("set"); a device
  writing its own parameter counts in Live as touching it. Now `syncOverlays` writes only when the control's value
  (`getvalueof`) differs (Vol > 0.05 dB, Stereo > 0.5 %, Mute). Rule: never echo a parameter's own value back.
- 11-18b: 11-18a's Mix controls never got the clicks (the user: no automation lane on click). Cause: Live draws a
  jsui above Live controls whatever the patch order (11-16a: the memory cells covered the Slot menu that came after
  them). Fix: in the Mix view the wave jsui sets its own `ignoreclick` (clicks fall through) and every clickable part
  there has an invisible control: the 48 parameters plus plain live.text buttons for the numbers (`mxn<f>`), Solo
  (`mxs<f>`) and the Wave tab (`mxt`), which send `mixclick num|s <f>` / `mixclick wave` back to the jsui (`[sel 1]`:
  live.text buttons send 1 on press, 0 on release). Max window on entering Mix: `wanderer: Mix controls 81 / 81`.
  Random depths are dials beside their buttons again (the user prefers them to 11-16c's slider bars; same
  parameter names).
- 11-18a: global **Release** (Groove, under Attack; `G_GREL` "grelease" 0..100): every hit's fade-out is at least
  that share of what follows its fade-in (100 % = fades from right after the attack to silence at the hit's end; 0 =
  each file's own Dec, default 10 ms, which is why hits ended fast). Env off untouched; Clear all -> 0; not in slots.
  Groove re-laid out (`design/ui-release-mockup.html`, approved): Length/Density, Attack/Release, Filter/Quant | bar |
  Steps/Fine; strip: Free|Lock, Bars, Quant to. **Mix automatable**: 48 Live parameters "<n> Vol" (-36..6 dB),
  "<n> Stereo" (0..200 %), "<n> Mute" as invisible live.slider / live.numbox / live.text laid exactly over the Mix
  view's faders, Stereo cells and M buttons (varnames `mxv<f>`, `mxw<f>`, `mxm<f>`, after the wave jsui so they are on
  top and take the click; all colours alpha 0). `wanderer.wave.js` shows them only in Mix (`hidden`, as the folds use)
  and sets them ("set", no output) from "mixvol" / "mixwid" / "fmutes". They send "pvol / pstereo / pmute <f> <v>";
  the engine ignores those while `settling()` (Live re-sends saved values at load; the engine's state wins and is
  sent back) and for empty slots. Volume and Stereo are no longer part of memory slots or Undo (a recall would turn
  their automation off). Solo and the numbers stay jsui. Double-click reset is gone in Mix (Live: select + Delete).
  Untested in Live: whether a click on an invisible control shows its automation lane (it should: ordinary
  live.* parameters).
- 11-17e: note detection checked on outside material (not in the repo): 393 recorded notes from the GeneralUser GS
  SoundFont (GitHub; labels = sample name agreed by librosa YIN), 304 chords made from them, 181 drum / effect
  samples, and librosa's example recordings (trumpet, vocal + guitar, ragtime piano, strings, jazz, drum & bass,
  speech, birdsong, snare roll). Fixes: pitch ceiling 1500 Hz -> 4.2 kHz (high flute, piccolo, piano read octaves
  low); fundamental bar -20 -> -25 dB (bassoon, trombone, low piano); half-pitched drums no longer "unsure" (snare
  roll: 40 red -> 45 of 52 none). Result: single notes 369/393 right, 5 an octave from the label (4 match the
  sample's name, i.e. the labeller was off), 19 red (choirs, distorted guitar, 50/50 cases); chords 4/304 white (all
  bare fifths, read as their root); real recordings: white notes are the slice's strongest pitch class in 98 %.
  Known: a slice split ~50/50 between two notes names the louder one (raising the bar to 60 % turned 12 correct
  bass slices red).
- 11-17d: note detection rewritten (pitch.h) after the user's upright bass loop showed mostly red: frames across the
  whole slice, the note held longest decides (slides, droops, a short second note don't), octave-high reads fixed
  (energy at half the frequency), the other-notes check now includes notes under 60 Hz (it left out F#1's own
  fundamental), and a fundamental check replaces the harmonics-1-2 chord check. That loop: 12 -> 37 of 59 slices
  sure, 36 right against pYIN (the 1 "wrong" holds two notes). Generated suite `tools/tests/pitch_eval.cpp` (in CI):
  282/295. Trade-off: a melody over a quiet pad (and a previous note's tail) now counts as one note. ~5 ms a slice
  (was ~1.3).
- 11-17c: Key mode note bars (`design/ui-notebar-mockup.html`, approved): a 2 px bar on top of every slice (white sure,
  red unsure, grey off, none = no pitch), drawn however narrow the slice; the header names the pointed slice's note
  ("slice 18: D3"). Labels still where they fit (moved 2 px down under the bar). View only.
- 11-17b: Groove tidied (`design/ui-groove-tidy-mockup.html`, approved): no side column; Quant to (2x2) under Quant;
  Free / Lock and Bars on the strip row; Steps / Fine marked by a thin blue bar (foreground, in the gap) and a lighter
  ring. The 11-17a tile and dividers (background layer) never showed in Live and are gone. UI only, sound unchanged.
- 11-17a: memory slots no longer store or recall Groove / Shape (the user's choice: a recall moving an automated
  dial made Live switch its automation off); the Steps / Fine tile and the Groove / SOURCE divider lines drawn
  behind the controls (in 11-16c the tile covered the Steps and Fine dials in Live). 11-16c: **SOURCE** panel (named
  file list + Drop + Clear all, SLICING column), **Groove** with global **Steps / Fine**, grouped waveform strip,
  Random depth bars (`design/ui-groove-mockup.html`; design canvas "Wanderer UI redesign concept" on claude.ai).
- **The user reports everything up to 2026-10-28a working in Live**, and 11-06a's Attack knob and tab look.
  Not yet tested in Live: 11-07a/b, 11-12a, 11-17a/b/d/e, 11-19a, 11-20a, 11-21a (11-17c seen; 11-18b: a Mix click shows the lane; Release too weak, Quant to labels cut; 11-18c: drawing a lane greyed it) (11-16b's Slot menu works; 11-16c's layout seen). Very long sessions.

## Structure
- `source/engine/` (header-only C++17, no Max deps): `params.h` (`PDEF`, `TABS`), `types.h` (slice table, loops,
  rings, globals `G_*`), `player.h` (audio thread: clock, Lock, bursts, 6 voices × tape/grain, SVF, comp, limiter),
  `analysis.h` (Hits/Notes), `pitch.h` (each slice's note for Key mode), `model.h` (main thread: files, Random,
  patterns, memory, Mutate, Solo, Undo, load/save, bus), `state.h`, `version.h`.
- `source/projects/wanderer_tilde/wanderer_tilde.cpp`: Max wrapper (buffers `---w1..16`, slicing worker thread,
  `persistFile`, info outlet 2, store outlet 3). CMake + `.github/workflows/wanderer.yml`: tests, universal Mac build,
  release zip `wanderer-latest`.
- `Wanderer/`: shipped folder. Views `wanderer.page.js`, `.wave.js`, `.files.js` (SOURCE list), `.memory.js`,
  `.rsel.js`, `.panel.js`, `.knob.js`, `.fstrip.js`; `wanderer.collapse.js` (both folds), `wanderer.drop.js`. `Wanderer.amxd/.maxpat` come from
  `tools/build_device.py` (never hand-edit; reads `version.h`; layout constants at "layout (1x)", panel order `ORDER`,
  Clear-all list `GSET`).
- `tools/tests/` (`harness.h`, `engine_test.cpp`): `g++ -std=c++17 -O2 -o engine_test engine_test.cpp -lpthread`;
  `pitch_eval.cpp`: the note detector on generated material (CI) and optionally a file + labels. `./engine_test <group>` (e.g. `clicks`, `offset`, `key`, `slotglobals`, `grelease`, `mixparams`, `reroll`, `slotauto`, `gattack`, `lenfloor`,
  `backlog`, `gfilter`, `bus`), none runs all. `pitch_proto.cpp`: the note detector's test bench (generated sounds;
  `--slice` on real .wav files). Sanitizer run: add `-O1 -g -fsanitize=address,undefined`.
- `tools/preview/`: `node tools/preview/render.mjs [out.png] [--ref <rev>] [--mix] [--tab <n>]` draws the generated
  patch's presentation view (Live objects approximated from their attributes; every jsui runs its real .js through
  an mgraphics shim, fed demo messages) with Playwright + Chrome. For colour / layout checks before a Live test.
- `design/`: Carbon previews `ui-carbon-preview.png`, `-mix.png`, `-quant.png`, `ui-carbon-before.png`; approved mockups, newest
  `ui-layout-1212-mockup.png` (12-12a layout), `ui-quant-tab-mockup.png` (Quant tab), `ui-groove-tight-mockup.html` (Groove tightened), `ui-release-mockup.html` (Groove with Release), `ui-notebar-mockup.html` (Key note bars), `ui-groove-tidy-mockup.html` (Groove tidied), `ui-groove-mockup.html` (Steps / Fine), `ui-slot-mockup.html` (Slot
  menu), `ui-key-mockup.html` (Key mode), `ui-29-mockup.html` (Attack). Fold tabs are not drawn (14 px strips, `<` /
  `>`).
- Flow: `phasor~ 1n @lock 1` → `wanderer~ ---wnd` → `plugout~`. Controls → `prepend <name>` → wanderer~.
  Outlet 2 → every view, `[route fstate cleararm gset relink undo]` and `[route bus]`.
- Saving: outlet 3 → `[route getstate st0 … st8]`; 9 hidden `[pattr st<k>]`; store 0 = `writeState`, 1–8 = one
  memory slot each (`writeSlot`).

## Parameters
Per file: tabs clock, slice, play, pitch, env, filter, repeat, grain, detect (`PDEF`; page layout `PAGES` in
`wanderer.page.js`), Mix VOL / MSTEREO, switches SWPLAY…SWGRAIN. Global Live parameters: Quant, Density, Length,
Attack, Release, Filter, Steps (−32…32), Fine (−50…50), Quant To, Lock Mode, Lock Bars, Macro, Chaos, Mutate, Pitch, Key (– /
C–B), Scale, Allow ×6, Random all / Sound / Rhythm + Depths, Clear all, Undo, Slide, Store, Clear Slot, **Slot** (–
/ 1–8, a small menu right of "MEMORY"), Detect Sens / Min Len / Method, Even, Comp, Stereo, Volume, Limiter, Drop,
Page Folded, Random Slots Folded, State and Mem 1–8 (hidden blobs); per file "<n> Vol", "<n> Stereo", "<n> Mute"
(the Mix view, invisible controls).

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
- Memory slots hold the files only (settings, Free/Lock, loops), never Groove / Shape or the mix (Vol / Stereo): a recall that moves an
  automated Live control makes Live switch that control's automation off (greyed), so the global controls stay
  independent and automatable. (11-16a/b stored them; removed in 11-17a. Slots saved then carry an unused "g" key.)
- Steps / Fine (`G_GSTEPS` "gsteps" −32…32 16ths, `G_GFINE` "gfine" −50…50 % of a 16th): one offset on the song
  position in `process` (`pos = rawPos − offSteps − offFine`, whole notes); everything that decides hits reads `pos`,
  so locked loops rotate (wrap at their length) and Free mode's grid moves. Steps switches only on a bar line of
  Live's grid (or while stopped / at the play start) and raises `offJump`: each file's clock re-aligns there like
  after a jump (Free: next 16th; Lock: seek), so nothing is doubled or skipped. Fine follows its dial at most half the
  song's speed, so the shifted position never runs backwards (sweeping it doubles / drops nothing); earlier needs no
  latency (the clock just reads ahead); a hit pushed before Play comes at the start. In `GSET` (Clear all → 0), not in
  memory slots. Steps and Fine at 0 = bit-identical sound (render hash).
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
  `detectNote` (pitch.h) runs per slice in `runSliceJob` (also when a set opens: notes aren't saved, ~5 ms a slice)
  and fills `SliceTable::note` / `ncls`. In `trigger`, before `startVoice`: a sure slice plays its note + the asked
  move (global Pitch + file Pitch + per-hit offset) snapped to the key, so out-of-key notes are nudged and tuned
  even with no random pitch; repeats step through the key's degrees. Unsure (chords, mixes, glides, notes that change
  inside the slice): the asked move snapped to 0 / ±5 / ±7 / octaves. No pitch (noise, hats): as with Key –. Pitch
  section off: untouched. Detector (11-17d/e): YIN (38 Hz..4.2 kHz) on ~90 ms frames (up to 12, over up to 2 s); the note held longest
  (frames within half a semitone, weighted loudness x clarity) decides; per frame an octave-high check (energy at f/2
  > -20 dB → f/2). Sure = that note holds >= half the slice's sound, periodic (dip < 0.2), fundamental >= -25 dB of
  its strongest harmonic (a chord's common fundamental has none), < 15 % energy off its harmonics, not noise
  (flatness < 0.05), not still sliding (< 12 st/s; short slices: the last window agrees); unsure = tonal
  (flatness < 0.1); else none (a tuned snare: none). Checked on an upright bass loop against pYIN (`pitch_eval file.wav labels.txt`). Waveform ("wnotes": note·4 + state; "key"): a bar on top of every slice plus a label where it fits; white sure,
  red "?" unsure, grey on an off slice (grey = off everywhere), none for no pitch; the header names the hovered
  slice's note; only while a key is set.
- Quant only decides where hits start (grid, swing out, start snapped to the transient); it does not touch fade-ins
  (the user's rule; it used to cap attacks at 15 ms).
- Random: Start and Gate share one "how much is heard" budget (rarely both short); Length is rolled on its own,
  evenly 15–100 % (`PDEF[LENGTH].rlo`), about 3 in 10 under 40 %. Loop on in ~1 roll of 5. Detect never rolled.
  Groups: Rhythm = clock + repeat, Sound = slice, play, pitch, env, filter, grain; All/Rhythm re-draw locked loops
  as much as their depth (11-21a: per 1/32 step, a counted share of the audible differences, at least one).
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
- UI: section panels only (`background 1`). Cells: Slicing 44, Groove/Shape 36 (`MC`), Out/Memory 34. Groove (160):
  Length/Filter, Attack/Release, Density/Quant | thin grey bar | Steps/Fine; strip row: Free|Lock,
  "Bars" 1|2|4|8, Quant to menu. Waveform strip: 7 buttons in groups (`WX`): Free|Lock · Mute|Solo · Init|Clear ·
  Random. Random: each depth a dial beside its button (11-18b; 11-16c..18a had slider bars).
  Every panel title is a `header()` (the Memory title's text is narrower than its line, for the Slot menu). Extra
  panels: a foreground panel covers controls it overlaps (11-16c), and background-layer extras did not show at all
  (11-17a), so marks are foreground panels placed in gaps, touching no control.
- Folds: `wanderer.collapse.js` finds boxes by position (no renaming), moves them and sends `setwidth` to
  `live.thisdevice` (the only thing that resizes a device in Live). The patch file is always the expanded layout.

## Rejected approaches
- A dict (or its name) in the pattr, box-level-only `parameter_enable` on a pattr: Live saves an empty blob / a name.
- One store for everything: over Max's message limit. FluCoMa: extra install, queue stuck in long sessions.
- 16 hidden `live.drop` holders fed with `set`; resolving drops in the external: neither worked in Live.
- Live controls laid over a jsui (11-18a): the jsui still takes the clicks; the jsui must ignore clicks instead.
- Random depth slider bars (11-16c): the user found dials beside the buttons easier to read and grab.
- A full-size background panel (drawn over every control). Random buttons inside Groove/Shape (no room at 169 px).
- Collapsing by `devicewidth` (Live ignores it); renaming boxes to script them (risks parameter names).
- "clear" sent back into the live.drop after each drop (to hide the file name): it took every knob's keyboard (arrow
  keys, Delete, typing; 13g removed it and the keys came back). The strip is see-through instead.
- Live's meter (live.meter~) for the gain-reduction bar (13g): the user preferred the jsui bar.
- A load bang to the controls (until 13e, so the engine got their values): Live sends them anyway (13f removed it;
  it was not the knob-keys cause).
- Non-parameter Toggle-mode live.text as a visible or invisible on / off button (13e): its state never left "on".
- Lowering only Random's Length floor inside the shared Start/Length/Gate budget: Length stayed long (2 in 400 rolls
  under 40 %).

## Known issues
- Old sets (15k/15l, legacy device) open as a new device. Live's undo of a save step is not followed.
- Slot automation indicator (a dot while automation drives Slot) not built: Live doesn't tell a device whether
  automation is active.
- Random file (strip under the waveform): Info says it uses Random All's depth, but `randomFile` uses `depth[1]`,
  which no control sets (always 100 %). Fix the text or wire it to All's depth (ask first).

## Next step
Live test 13h: drop three files from Live's browser together: all three load (Max window: three "samples read",
three kept copies); a single drop still loads; Stereo on a fresh device reads 25 %; the old gain-reduction bar is back;
Drift at 100 % on a locked loop wanders about as far as 200 % did before. Random's lowest Length stays 15 % (user 12-13: 55 % would match pre-13b averages, declined).
Earlier: Live test 13e: save, play a while, quit: no "save changes?"; the four buttons under the waveform light with the file
and toggle; no "textoncolor" in the Max window. Then the knob keys question (Open above). Earlier: 13c: a fresh Wanderer and a saved set both play at once (Mute / Solo under the waveform unlit unless set);
Mute / Solo / Free / Lock under the waveform follow clicks and the selected file. Then 13b: screenshot at 100 % against `design/ui-native-knobs.png` layout with Carbon knobs (measure: each drawn
ring on its column, no Live ring or corner brackets visible); every knob drags from its ring and number and resets on
double-click; a long slice with a low Length plays short. Then 13a's checks.
Earlier: screenshot at 100 % against `design/ui-native-knobs.png` (measure); every knob drags from its ring and
number and resets on double-click; how Live draws Density / Steps / Pitch at 0 (centre or left); then, if it matches,
add the knob rule to RULEBOOK (user 12-13: "so no more mismatches happen").
Then 12-12g: grab Density, Macro and Volume anywhere on the ring: drag and double-click work on the lower half
too; automation of Density still draws its lane and moves the knob. Then 12-12f: double-click any knob resets it; the three depth bars (Random under Time, Sound, Variation) follow a
click and a sideways drag; does clicking a knob and typing do anything odd (number boxes take typed values).
Also open: drops failed for a while once (12-12d, cause unknown; check the Max window for "wanderer: dropped" if it
happens again).
Then 12-12d: a fresh Wanderer opens with both folds closed (Max window: "page folded, random slots folded");
a long file (over 256 hits): the end marker sits at the last full slice, the tail dimmed and silent; drag the start:
the window follows, re-slices on release; drag the end; double-click a marker. Volume above 0 dB. Drift at 200 %.
Still open: double-click on the knobs does not reset them (user 12-12; Live's docs say Live UI objects reset on
double-click: ask whether click + Delete resets them, then decide).
Then 12-12c: screenshot at 100 % against `design/ui-redesign-v2.png` (folded, the default) and `-open` (measure
the column edges); Free / Lock / Mute / Solo under the waveform light up with the file's state; one-press buttons are
square and work every press (Random, Init, Clear, Store, Undo, Clear all twice); the depth bars click and drag;
Drift: a locked loop at file Quant 100 with Drift 60: hits move a little each pass; Time's Drift at 0 = exact again.
Then from 12-12b: compare a screenshot at 100 % against `design/ui-mockup-8.png` (measure: titles, dividers 0.8 px, big
knobs really big, nothing black or clipped under Comp; the meter moves L / R). Knobs: drag each up / down (is the
drag speed usable on the small ones?), right-click -> Show Automation, automation moves the drawn knob, Clear all
resets them. The Drop strip shows only its legend after a drop. Quant: one file at 100, another at 40 in the Quant
view; master 100: only the second drifts; master 0: it drifts fully, the first stays on the grid. Random: the Quant
view's Swing row follows. Then, still open from 12-12a: the Quant tab switching (from Mix too: `wanderer: Mix
controls 82 / 82`), drag, double-click, reset; a locked loop keeps its feel pass after pass. Then, still open, 11-26b: in Mix, click a number (selects it), an S (solos), Wave (back to the waveform); under the waveform, Solo and Free / Lock show the selected file's state (a 11-25 screenshot showed neither Free nor Lock lit: if still so, `fstate` -> `set` is not reaching them). Then the Carbon v2 look, against `design/ui-carbon-preview.png`: in Live check (1) Ableton Sans Bold /
Medium and Menlo are found by name (live.comment, live.dial, jsui); (2) live.dial's `activefgdialcolor` really is the
ring's unlit part (grey ring, violet value arc); (3) off buttons / tabs show a grey outline on the panel, On ones
filled violet (the `active*` colours); (4) knob labels sit above their dials, nothing clipped; (5) the 6.5-6.8 px
labels are readable at 100 %. Then, still open, 11-21a (drag in a fresh copy; Rhythm at 5 % on a locked loop: each click changes a hit or two, the rest
stays; Release at 50 / 100 % on short hits: audible tails; the tight Groove and the
Quant to menu; draw a Mix fader's automation, stopped and playing: the lane stays active; Max window: `wanderer: Mix controls 81 / 81` on entering Mix): Release (0 = as before; 100 % = every hit decays to its end); Groove
layout; Mix: drag faders / Stereo / M (they move the drawn ones), click a fader -> its automation lane, automate
"3 Vol" and recall a Slot (the automation keeps running), Wave view clicks on slices still work. Then from 11-17e: the upright bass loop with a key set should be mostly white now; tidied Groove (blue bar left of Steps / Fine, Free/Lock + Bars on the
bottom row, all clickable); automate a Groove / Shape dial
and a Slot envelope together: recalls change the files only, the dial's automation stays active. Then the 11-16c
checks: SOURCE names, Drop / Clear all, Steps +4 on a locked 1-bar loop (rotated from the next bar, no doubled hits),
riding Fine while playing, Random depth bars keeping their values; then 11-12a Key mode, 11-07 Attack swells.
