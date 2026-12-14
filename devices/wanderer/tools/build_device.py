#!/usr/bin/env python3
"""Generate the Wanderer Max for Live device (never hand-edit the outputs).

Writes devices/wanderer/Wanderer/Wanderer.maxpat (plain patcher) and Wanderer.amxd (the same, as a Live instrument).

Signal:   [phasor~ 1n @lock 1] (bar phase) -> wanderer~ -> plugout~
Controls: every Live control -> [prepend <name>] -> wanderer~ ; the views (jsui) -> wanderer~
Info:     wanderer~ outlet 2 -> every view (each picks its own messages), and [route ...] for the patch:
          fstate (per-file buttons), cleararm, gset (Clear All resets), relink, meter
Files:    wanderer~ sends "replace <path>" to [r ---ld<n>] -> [buffer~ ---w<n>]; its "done" bang -> "loaded <n-1>"
Saving:   9 hidden Live parameters (blob, Stored Only): [pattr st0] "State" (the device) and [pattr st1..8] "Mem 1..8"
          (one memory slot each), each holding a number list. wanderer~ outlet 3: "getstate" bangs them all, "st<k>
          <numbers>" sets one; each answers through [prepend statelist <k>]. CONVENTIONS "Saving in the Live set".
"""
import json
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = re.search(r'WANDERER_VERSION "([^"]+)"', (ROOT / "source/engine/version.h").read_text()).group(1)
NSTORE = 9                    # = 1 + NSLOT (model.h)
OUT = ROOT / "Wanderer"
NF = 16

boxes, lines = [], []
_n = [0]


def box(maxclass, rect, text=None, ins=1, outs=1, outtypes=None, pres=None, **extra):
    _n[0] += 1
    bid = f"obj-{_n[0]}"
    b = {"id": bid, "maxclass": maxclass, "numinlets": ins, "numoutlets": outs, "patching_rect": [float(v) for v in rect]}
    if outs:
        b["outlettype"] = outtypes if outtypes is not None else [""] * outs
    if text is not None:
        b["text"] = text
    if pres is not None:
        b["presentation"] = 1
        b["presentation_rect"] = [float(v) for v in pres]
    b.update(extra)
    boxes.append({"box": b})
    return bid


def obj(text, rect, ins=1, outs=1, outtypes=None, **extra):
    return box("newobj", rect, text=text, ins=ins, outs=outs, outtypes=outtypes, **extra)


def msg(text, rect):
    return box("message", rect, text=text, ins=2, outs=1)


def wire(src, so, dst, di):
    lines.append({"patchline": {"source": [src, so], "destination": [dst, di]}})


def valueof(longname, short, ptype, lo, hi, init, unitstyle=1, exponent=1.0, units=None, enum=None, invisible=0,
            initial_enable=1):
    """initial_enable=0: no initial value at all (the stores: the proven combination, Lifegiver 15e)."""
    v = {"parameter_longname": longname, "parameter_shortname": short, "parameter_type": ptype,
         "parameter_mmin": lo, "parameter_mmax": hi,
         "parameter_initial_enable": 1 if initial_enable else 0, "parameter_unitstyle": unitstyle}
    if initial_enable:
        v["parameter_initial"] = [init]
    if exponent != 1.0:
        v["parameter_exponent"] = exponent
    if units:
        v["parameter_units"] = units
    if enum:
        v["parameter_enum"] = enum
    if invisible:
        v["parameter_invisible"] = invisible
    return {"valueof": v}


def rgba(c, a=1.0):
    return [c[0], c[1], c[2], a]


# --------------------------------------------------------------------------------------------- colours
# Theme "Carbon v2" (mgrigonis0/Rshaper THEME.md; v2 2026-11-26: neutrals "a quarter as cool", near-black wells, shared by every device): greys carry the layout, one accent per device
# (Wanderer: violet) marks only what is set or moves: dial arcs, On buttons, the bar before each title. Never labels,
# values, title text, panels or outlines. The same values are at the top of every wanderer.*.js view.
def _hex(h):
    return tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))


ACCENT = _hex("#9584d2")      # Wanderer's accent (11-25b: dimmed from the theme's #a48eec, the user found it too strong)
BG = _hex("#19181a")          # device background (Live's own device colour shows; no full-size panel, see below)
PANEL = _hex("#1f1f20")       # section panels
WELL = _hex("#100f11")        # displays, menu fields
TRACK = _hex("#4b4c4e")       # dial tracks, off-button outlines
DIVIDER = _hex("#2e2e30")     # separators
TXT = _hex("#efeeef")         # values, titles, pointers
LABEL = _hex("#b7b7b8")       # control labels, off-button text
DIM = _hex("#5e5f60")         # hints only
SECOND = _hex("#cdcdcf")      # neutral drawing
ALERT = _hex("#e8806e")       # warnings only
SANS_B, SANS_M, MONO = "Ableton Sans Bold", "Ableton Sans Medium", "Menlo"
RND = 1                       # corner radius everywhere

# --------------------------------------------------------------------------------------------- Info View
INFO = {
    "files": "The 16 file slots with their names (1-8 left, 9-16 right). Click one to show and edit it. Filled = loaded, outlined = empty, red = not found (click to find it). The mark on the left edge: violet = locked, white = soloed, grey = muted.",
    "drop": "Drop audio files here. A file goes into the selected slot if it is empty, otherwise into the next empty one.",
    "wave": "Wave: the selected file and its slices. Click a slice: switch it off or on. In Weighted order, drag up or down in a slice to set how often it plays. Mix: every file's Volume as a fader; under it the file's Stereo: drag up or down, 0 = mono, 100 % = as is, 200 % = extra wide; then Mute (M) and Solo (S); click a number to select the file. Volume, Stereo and Mute are Live parameters (3 Vol ...): automatable, and clicking one shows its automation; to reset one, select it and press Delete.",
    "rtab": "Opens the Random slot panel: which file slots Random All, Sound and Rhythm may change. Filled while any slot is left out.",
    "rsel": "RND: which files the Random buttons in Rhythm, Sound and Variation change. Click a file: filled = Random changes it, outlined = Random leaves it alone. Random file and the tab Randoms still work on any file. Saved with the set.",
    "gsteps": "Steps: the whole groove later (+) or earlier (-), in 16ths (up to 2 bars). Locked loops rotate (they wrap at their length); Free mode's grid moves. A change lands on the next bar line, so nothing is doubled or skipped.",
    "gfine": "Fine: the whole groove a little later (+) or earlier (-), up to half a 16th, to push or drag the feel. Applies smoothly while you turn it. Earlier works too: only a hit pushed before the moment you press Play comes right at the start.",
    "mixvol": "This file's Volume (the Mix view's fader), as a Live parameter: automatable; clicking the fader shows its automation. Select it and press Delete for 0 dB. Not part of memory slots or Undo.",
    "mixstereo": "This file's Stereo (the Mix view's bar under the fader): drag up or down, 0 = mono, 100 % = as is, 200 % = extra wide. A Live parameter: automatable. Not part of memory slots or Undo.",
    "mixmute": "Mute this file (the Mix view's M). A Live parameter: automatable.",
    "grelease": "A tail on every hit: it plays on past its end and fades out, up to 1.5 s at 100 % (about 0.4 s at 50 %), whatever Length and the file's own settings are, but never into the next slice: without Hold the tail ends with its slice. 0 = off. For the next hits. A file plays at most 5 hits at once, so in dense patterns the oldest tail is cut. A file with Env switched off stays as it is. Not part of memory slots.",
    "gattack": "Every file's fade-in, for the next hits. Above 0 the fade-in is added in front of each hit, so hits swell up (+50: about 250 ms, +100: about 1 s), within their slice (with Hold, longer). Below 0: back toward the quickest fade-in (3 ms, never a click). A file with Env switched off stays as it is.",
    "ghold": "Hold: when Release (or Attack's swell) needs more sound than a hit's slice has, the slice's last part is held (frozen: overlapping grains from it) while the tail fades out. Off: the tail ends with the slice. Hits never play into the next slice either way.",
    "gpenv": "How much of every file's pitch envelope and glide is heard. 100 % = as set; 0 % = notes start straight on their pitch (in Key mode: straight on the key's note); below 0 the envelopes are flipped (a sweep from above comes from below), -100 % fully. Glide follows the size only. For the next hits.",
    "gfilter": "Every file's filter, live: above 0 each filter goes further (low-pass darker, high-pass thinner, more resonance and envelope), below 0 back toward open (-100 = bypassed). A file with no filtering, or its Filter switched off, stays as it is.",
    "ptab": "Folds the file settings (Clock, Slice, Play ...) away: everything to the right slides left and the device gets shorter. Click again to open.",
    "page": "The selected file's settings. Left: the tabs. Drag a dial: its value. Drag its thin outer ring: how much it varies on every hit (scaled by Chaos). Click the text under a dial: fixed, rnd (a new value each hit) or walk (drifts from hit to hit). Double-click: default. Shift: fine. The square on Play, Pitch, Env, Filter, Repeat and Grain switches that section off for this file: it then does nothing to the sound (its values stay), and Random leaves it alone.",
    "flock": "Free: this file keeps inventing new hits. Lock: it repeats the last bars it played as a loop (Bars sets the length).",
    "fmuteflip": "Silences this file (it keeps its place in time).",
    "fsoloflip": "Only soloed files play (several can be soloed). The others keep their place in time.",
    "undo": "Steps back one change made by Random All / Sound / Rhythm, Random file, Random <tab>, Init or recalling a memory slot (the last 8).",
    "finit": "This file's settings back to their defaults (its slicing stays).",
    "fclear": "Empties this slot.",
    "frand": "New random settings for this file (Depth: Random All's). If it is locked, it also gets a fresh loop. Undo steps back.",
    "quant": "Master Quant: loosens the files whose own Quant (Wave > Feel view) is below 100. At 100 they play at their own setting; lower pushes them further off the grid; at 0 they are fully loose. Files at 100 always stay on the grid set by Quant to.",
    "gdensity": "More or fewer hits for every file. Below 0 some hits become rests, so the rhythm keeps its shape.",
    "glen": "Every sound fuller (+) or shorter (-): Start, Length, Gate and release together.",
    "qhit": "The grid Quant pulls hits onto. Triplet waits use triplet lines when Trip is allowed.",
    "glock": "Free / Lock for every file at once (each file can still be switched on its own).",
    "locklen": "How many bars Lock keeps as a loop.",
    "macro": "All files at once: 0 = clean (every knob toward neutral), 100 = as set, up to 175 = exaggerated.",
    "chaos": "How much the per-hit ranges vary every hit. 50 = as drawn, 0 = no variation, 100 = double.",
    "mutate": "Locked loops slowly change: after each pass, this share of hits gets a new slice and new values.",
    "gpitch": "Transposes every file.",
    "gscale": "Per-hit pitch changes and repeat steps snap to this scale. With a Key set, it is the key's scale.",
    "gkey": "Key mode. -: Scale counts from each slice's own pitch (as before). A key (C..B, with the Scale menu): each slice's detected note decides. A clear note lands in the key (an out-of-key note is nudged to the nearest key note even with no random pitch, and tuned to it); chords and mixes move only by octaves (the Pitch page's Unsure notes: Skip leaves them out); drums and noise as without a key. The waveform shows the notes: white = clear, red ? = unsure, none = no pitch.",
    "gtrip": "Allow triplet waits (and triplet repeat spacing).",
    "gdot": "Allow dotted waits.",
    "gptch": "Allow pitch changes: file pitch, per-hit pitch, pitch envelope, glide, repeat steps. The global Pitch dial still transposes.",
    "grev": "Allow reverse playback.",
    "grepeat": "Allow repeating: the bursts (Repeat tab) and Loop (Play tab). Off = every hit plays once; the settings are kept.",
    "gbuzz": "Allow buzz: repeats faster than 30 ms, loops shorter than 50 ms and evenly spaced grains, which turn into a pitched tone. Off = they stay rhythmic.",
    "grand": "New random settings for every file, every tab but Detect (locked loops: re-drawn as much as the bar says). The bar beside it: how far they move. Undo (top right) steps back.",
    "gdrift": "Drift for every file at once (starts at 25 %): 100 % = each file's Drift as set in the Feel view, 0 = no drift anywhere, 200 = double (never past 1/64 bar, or 45 % of the gap to the next hit). Drift moves locked hits a little early or late, differently every pass.",
    "rdall": "How far Random All moves the settings: 100 % = a completely new roll, lower = a nudge. On a locked loop it is the share of the loop re-drawn: at 5 % a step or two change (always at least one you can hear), at 100 % a whole new loop.",
    "grsound": "Random Sound. New random sound for every file: Slice, Play, Pitch, Env, Filter and Grain. The rhythm and locked loops stay. Undo steps back.",
    "rdsound": "How far Random Sound moves the settings: 100 % = a completely new roll, lower = a nudge.",
    "grrhythm": "Random Rhythm. New random rhythm for every file: Clock (with Drift) and Repeat; on locked files the loop is re-drawn as much as the bar says. The sound stays. Undo steps back.",
    "rdrhythm": "How far Random Rhythm moves the settings: 100 % = a completely new roll, lower = a nudge. On a locked loop it is the share of the loop re-drawn: at 5 % a step or two change (always at least one you can hear), the rest stays exactly; at 100 % a whole new loop.",
    "clearall": "Empties every slot and memory and resets the device. Press twice within 2 seconds.",
    "memory": "Memory slots: click to recall (each file's settings, Free/Lock and loops, exactly as stored). Store saves into the selected slot, Clear empties it. Groove and Shape are never part of a slot, so they stay free for automation.",
    "slotp": "Slot: the memory slot to recall, for automation. Click it to show its automation in Live, draw - / 1-8 in a clip: the device recalls that slot (with the Slide time). Picking a number here recalls it too. Empty slots are skipped; these recalls are not added to Undo. Clicking a cell doesn't change it.",
    "slide": "Recall glides from the old settings to the new over this time.",
    "store": "Saves every file's settings, Free/Lock and loops into the selected memory slot (not Groove and Shape).",
    "clearslot": "Empties the selected memory slot.",
    "msens": "Detection sensitivity for every file, added to each file's own. Higher = more slices.",
    "mlen": "Shortest slice for every file, as a multiple of each file's own.",
    "gmethod": "Slicing for every file: Hits (loudness jumps: drums) or Notes (changes in sound: melodic material).",
    "even": "Evens out loudness between slices: 100 % = every slice starts at the same level.",
    "comp": "Glues the output: more = lower threshold, higher ratio, matching make-up. The bar shows the gain reduction.",
    "stereo": "Stereo width of the whole output: 0 = mono, 100 % = as is, 200 % = extra wide.",
    "volume": "Output level, -inf to +24 dB (Limit catches the peaks).",
    "limit": "0 = off. 10 = a safety catch. Higher pushes the mix harder into the limiter: louder and denser; from 75 it adds soft clipping. The output never goes over -0.3 dB.",
}


def info(name, title):
    t = INFO.get(name)
    return {"annotation": t, "annotation_name": title} if t else {}


# --------------------------------------------------------------------------------------------- core
eng = obj("wanderer~ ---wnd", (40, 300, 140, 22), ins=1, outs=4, outtypes=["signal", "signal", "", ""])
phas = obj("phasor~ 1n @lock 1", (40, 260, 120, 22), ins=2, outs=1, outtypes=["signal"])
plug = obj("plugout~", (40, 350, 60, 22), ins=2, outs=0)
wire(phas, 0, eng, 0); wire(eng, 0, plug, 0); wire(eng, 1, plug, 1)

thisdev = obj("live.thisdevice", (40, 20, 90, 22), ins=1, outs=3, outtypes=["bang", "int", "int"])
tinit = obj("t b b b", (40, 50, 60, 22), ins=1, outs=3, outtypes=["bang", "bang", "bang"])
wire(thisdev, 0, tinit, 0)
initmsg = msg("init", (40, 80, 40, 22))
wire(tinit, 0, initmsg, 0); wire(initmsg, 0, eng, 0)
# transport and tempo from Live
pathmsg = msg("path live_set", (140, 80, 90, 22))
lpath = obj("live.path", (140, 110, 70, 22), ins=1, outs=3)
wire(tinit, 1, pathmsg, 0); wire(pathmsg, 0, lpath, 0)
for k, (prop, name) in enumerate((("is_playing", "playing"), ("tempo", "tempo"))):
    pm = msg(f"property {prop}", (250 + 140 * k, 80, 110, 22))
    ob = obj("live.observer", (250 + 140 * k, 140, 90, 22), ins=2, outs=2)
    pre = obj(f"prepend {name}", (250 + 140 * k, 170, 100, 22))
    wire(tinit, 1, pm, 0); wire(pm, 0, ob, 0); wire(lpath, 0, ob, 1); wire(ob, 0, pre, 0); wire(pre, 0, eng, 0)

# the Drumgen bus: one Max name shared by every Drumgen and Wanderer in Live, on purpose (the one exception to "---");
# every message names its sender and target by device id. In: who / load (wanderer~ ignores here / bye / loaded).
# "prepend bus" keeps the bus apart from wanderer~'s own messages ("loaded <slot>" is a buffer~ report).
brx = obj("r drumgen_wanderer_bus", (1000, 20, 140, 22), ins=0, outs=1)
bpre = obj("prepend bus", (1000, 50, 80, 22))
wire(brx, 0, bpre, 0); wire(bpre, 0, eng, 0)
broute = obj("route bus", (1000, 230, 70, 22), ins=2, outs=2)
btx = obj("s drumgen_wanderer_bus", (1000, 260, 140, 22), ins=1, outs=0)
wire(eng, 2, broute, 0); wire(broute, 0, btx, 0)
# the track's name, for "here <id> <track name>": this device's parent, observed like the tempo
tpm = msg("path this_device canonical_parent", (1160, 80, 190, 22))
tpath = obj("live.path", (1160, 110, 70, 22), ins=1, outs=3)
tprop = msg("property name", (1160, 140, 90, 22))
tob = obj("live.observer", (1160, 170, 90, 22), ins=2, outs=2)
tpre = obj("prepend trackname", (1160, 200, 110, 22))
wire(tinit, 1, tpm, 0); wire(tpm, 0, tpath, 0); wire(tinit, 1, tprop, 0); wire(tprop, 0, tob, 0)
wire(tpath, 0, tob, 1); wire(tob, 0, tpre, 0); wire(tpre, 0, eng, 0)

# the 16 audio buffers: loaded by wanderer~ through [r ---ld<n>]
for i in range(1, NF + 1):
    x, y = 40 + (i - 1) % 8 * 120, 1100 + (i - 1) // 8 * 110
    rr = obj(f"r ---ld{i}", (x, y, 70, 22), ins=0, outs=1)
    bf = obj(f"buffer~ ---w{i}", (x, y + 28, 90, 22), ins=1, outs=2, outtypes=["float", "bang"])
    lm = msg(f"loaded {i - 1}", (x, y + 56, 60, 22))
    wire(rr, 0, bf, 0); wire(bf, 1, lm, 0); wire(lm, 0, eng, 0)

# saving in the Live set (CONVENTIONS "Saving in the Live set", proven in Lifegiver 15e): hidden blob parameters
# holding number lists. Parameter mode of a plain object (pattr) is an OBJECT attribute: it goes in
# saved_object_attributes, as Max writes it. A box-level parameter_enable alone is ignored on a pattr, and Live then
# saves an empty blob (Wanderer 15k/15l, Lifegiver 15a-15d). No initial value (Initial Enable 0), Stored Only.
sroute = obj("route getstate " + " ".join(f"st{k}" for k in range(NSTORE)), (600, 360, 420, 22), ins=2, outs=NSTORE + 2)
wire(eng, 3, sroute, 0)
tget = obj("t b", (600, 390, 30, 22), ins=1, outs=1, outtypes=["bang"])
wire(sroute, 0, tget, 0)
for k in range(NSTORE):
    name = "State" if k == 0 else f"Mem {k}"
    x = 600 + k * 100
    pattr = obj(f"pattr st{k}", (x, 420, 60, 22), ins=1, outs=3, parameter_enable=1, varname=f"st{k}",
                saved_object_attributes={"parameter_enable": 1, "parameter_mappable": 0},
                saved_attribute_attributes=valueof(name, name, 3, 0, 1, 0, invisible=1, initial_enable=0))
    pre = obj(f"prepend statelist {k}", (x, 450, 95, 22))
    wire(tget, 0, pattr, 0); wire(sroute, k + 1, pattr, 0)
    wire(pattr, 0, pre, 0); wire(pre, 0, eng, 0)

# engine -> patch
route = obj("route fstate cleararm gset relink undo", (200, 400, 250, 22), ins=2, outs=6)
wire(eng, 2, route, 0)
odlg = obj("opendialog sound", (440, 430, 100, 22), ins=1, outs=2)
prl = obj("prepend relinkpath", (440, 460, 110, 22))
trl = obj("t b", (440, 405, 30, 22), outtypes=["bang"])   # "relink <slot>": opendialog only takes a bang
wire(route, 3, trl, 0); wire(trl, 0, odlg, 0); wire(odlg, 0, prl, 0); wire(prl, 0, eng, 0)

# the patch's build in the Max window, next to the engine's
vmsg = msg(f"patch {VERSION}", (140, 20, 120, 22))
vprint = obj("print wanderer", (140, 50, 80, 22), ins=1, outs=0)
wire(thisdev, 0, vmsg, 0); wire(vmsg, 0, vprint, 0)

# --------------------------------------------------------------------------------------------- layout (1x)
DEV_H = 169
PY, PH = 4, 161               # panels
Y0 = PY + 4                   # inner top
CELL, CG = 44, 3              # global sections: wide enough for Live's labels (1/16, Notes, Pitch)
FC = CELL                     # files column: the same cell width as everywhere else
DROPH = 20                    # the Drop strip: Live's legend + the file name on one line
FLW = 104                     # SOURCE: the file list (2 columns of numbered, named cells)
WAVE_W, PAGE_W = 250, 229     # the two jsui views (page: tabs 50 + 4 + 6 + 4 cells of 40 + gaps)
WGI, WGO = 2, 7               # the strip under the waveform: 7 cells in 4 groups (2 px inside a group, 7 between):
_g = [0, 0, 1, 1, 2, 2, 3]     # Free | Lock  Mute | Solo  Init | Clear  Random
WC = (WAVE_W - 3 * WGI - 3 * WGO) / 7
WX = [k * WC + sum(WGI if _g[j] == _g[j + 1] else WGO for j in range(k)) for k in range(7)]
STRIP_Y = Y0 + 138
SH = 15                       # strip height
IP = 6                        # panel inner padding
# the global panel (12-12c redesign): TIME | SOUND | VARIATION, one grid: a big column 41.5 and small ones 30, 7 apart;
# Sound has three cells; the dividers have 5 px each side
G_BIG, G_S, G_G = 41.5, 30, 7
G_LINE = G_G + 1                          # a pair line between two small columns: a full gap each side (13j, user)
TIME_W = G_BIG + 3 * (G_G + G_S) + G_LINE # 160.5
U = (G_BIG + G_G + G_S - 2) / 2           # 38.25: one strip cell (half of Free | Lock): every Random, depth, Allow,
                                          # Undo and Hold is one cell (13j, user: all the same length)
SOUND_W = 3 * U + 2 * 2                   # 118.75: three cells like Variation; each knob centred over its cell
VAR_W = 3 * U + 2 * 2                     # 118.75: three cells (was 115.5, cells 37.17)
GAP = 2                                   # between sibling boxes in every block (RULEBOOK: shared vertical edges)
OC = 34                       # Out and Memory cell (the Random dials are 34 and show their names fine)
OIP = 4                       # their panel padding
PT = 14                       # the Page fold tab (stays visible when the Page panel is folded away)
PIP = {"out": OIP, "memory": OIP, "files": 4.5}   # panel padding where it is not IP
SG = 4.5                      # Files: the gap each side of the divider and after the slicing column
PANEL_W = {"files": SG + FLW + SG + 1 + SG + CELL + SG, "wave": 2 * IP + WAVE_W, "page": 2 * IP + PAGE_W, "master": 2 * IP + TIME_W + 10 + SOUND_W + 10 + VAR_W,
           "ptab": PT, "rtab": PT, "rsel": 2 * IP + FC, "memory": 2 * OIP + 2 * OC + CG, "out": 2 * OIP + 2 * OC + CG + OIP + 9}   # Out: + the meter (12-12b)
ORDER = ["files", "wave", "ptab", "page", "master", "rtab", "rsel", "memory", "out"]
PX = {}
x = 6
for k in ORDER:
    PX[k] = x
    x += PANEL_W[k] + 5
DEVICE_W = x - 5 + 6

# the dark section panels: in the background layer (behind every control) and first in the file, as the old
# device had its zones (that showed in Live). No full-size panel: Live's own device colour is the body, and a
# full-size panel covered everything in 15b/15c.
VIEWED = ["files", "master", "memory", "out"]   # panels drawn by a background view (wanderer.panel.js)
for k in ORDER:
    if k in VIEWED:
        continue
    box("panel", (970, 20, 40, 30), ins=1, outs=0, pres=(PX[k], PY, PANEL_W[k], PH), bgcolor=rgba(PANEL), border=0,
        rounded=RND, background=1, ignoreclick=1, mode=0)

# What the panel views draw (12-12b, mockup 8, RULEBOOK "Lines and thin bars are drawn in a view"): titles, 0.8 px
# lines, labels and knobs, in device coordinates here; written into wanderer.panel.js (SPEC) as each view's own.
SPEC = {k: [] for k in VIEWED}
TITLE_Y, TOP, BOTTOM = Y0, Y0 + 16, STRIP_Y + SH      # title bar 8..18 (baseline 16.5); content 24..161 in every panel


def vline(panel, x0, y0, x1, y1, c="div"):
    SPEC[panel].append({"k": "line", "x0": x0, "y0": y0, "x1": x1, "y1": y1, "c": c})


def vlabel(panel, text, x, base, al="c"):
    SPEC[panel].append({"k": "label", "s": text.upper(), "x": x, "y": base, "al": al})


def cellx(panel, i, offset=0, cell=CELL, ip=IP):
    return PX[panel] + ip + offset + i * (cell + CG)


def header(panel, title, offset=0, width=None, textw=None):
    """Carbon section title: an accent bar (2 x 10) then the title in text colour, bold, upper case, letter-spaced;
    drawn by the panel's view (12-12b: a 2 px Max panel showed ~4 px wide in Live)."""
    ip = PIP.get(panel, IP)
    SPEC[panel].append({"k": "title", "x": PX[panel] + ip + offset, "y": TITLE_Y, "s": title.upper()})


ctl = {}           # name -> object id


PRE = {}           # name -> its [prepend name] (the panel views listen to the knobs' values there)


def to_engine(name, src, x, y):
    pre = obj(f"prepend {name}", (x, y, 100, 22))
    wire(src, 0, pre, 0)
    wire(pre, 0, eng, 0)
    PRE[name] = pre
    return pre


CLEAR = rgba((0, 0, 0), 0.0)
# see-through live.slider: only the depth bars now (a click sets the value where you click)
SLIDER = dict(showname=0, shownumber=0, relative=1, orientation=0, slidercolor=CLEAR, textcolor=CLEAR, tricolor=CLEAR,
              trioncolor=CLEAR, tribordercolor=CLEAR, focusbordercolor=CLEAR, modulationcolor=CLEAR)
UNITS = {0: "int", 4: "db", 5: "pct", 7: "st"}
VKNOBS = []        # (panel, name): the depth bars the panel views draw (fed their values)

# Knobs: the RULEBOOK's knob standard (13b; knob probe, user 12-13): each knob is drawn by its own front-layer jsui
# (wanderer.knob.js, ignoreclick) with a live.dial exactly over it whose every colour is transparent. Live draws its
# controls above a front jsui, so the dial is on top but invisible and takes the mouse on its ring and number (double-
# click resets, automation, right-click); the jsui draws the Carbon knob on the dial's ring. Two sizes, measured:
# Vertical (ring r 12.2, centred, 0.75 under the box top, the number 17.3 under the centre; box 30 x 36) and Large
# (r 17.25, 7 px in from the box's left edge, 2.25 under the top, the number 25.5 under; box 50 x 48, ring centred).
NATIVE = {"vertical": dict(app=0, top2c=12.8, c2v=17.3, w=30, h=36, dy=0.75),
          "large": dict(app=3, top2c=18.0, c2v=25.5, w=50, h=48, dy=2.25)}
DIAL = dict(showname=0, shownumber=1, triangle=0, activedialcolor=CLEAR, dialcolor=CLEAR, activefgdialcolor=CLEAR,
            fgdialcolor=CLEAR, activeneedlecolor=CLEAR, needlecolor=CLEAR, textcolor=CLEAR, bordercolor=CLEAR,
            focusbordercolor=CLEAR, panelcolor=CLEAR, tricolor=CLEAR, color=CLEAR, fontname=MONO, fontsize=7.5)
KNOBS = []         # (dial, jsui) pairs: the generator checks each pair shares its rectangle


def ring_geom(size, base):
    """(cy, radius, stroke, value baseline) of a knob whose label baseline is `base` (Live's dial, measured)."""
    nk = NATIVE["large" if size in ("big", "mid") else "vertical"]
    cy = base + 4 + nk["top2c"]
    return cy, nk["top2c"] - 0.8, 1.6, cy + nk["c2v"]


def vknob(panel, name, longn, short, lo, hi, init, ustyle, cx, base, size="small", expo=1.0, units=None, at=(0, 0),
          lab=None, show_label=True):
    """A knob (the RULEBOOK's standard): a Carbon drawing (wanderer.knob.js) under a transparent live.dial (Large for
    big and mid, Vertical for the rest), the ring's top 4 under the label's baseline; the label drawn by the panel view.
    Same parameter names as before. Whole-number ranges are Int parameters."""
    nk = NATIVE["large" if size in ("big", "mid") else "vertical"]
    if show_label:
        SPEC[panel].append({"k": "label", "s": (lab or short).upper(), "x": cx, "y": base, "al": "c"})
    ptype = 0 if ustyle == 4 else 1
    pres = (cx - nk["w"] / 2, base + 4 - nk["dy"], nk["w"], nk["h"])
    # the drawing first (front layer, under the dial in patch order), then the transparent dial exactly over it
    view = box("jsui", (640 + at[0], 600 + at[1], nk["w"], nk["h"]), ins=1, outs=0, pres=pres, filename="wanderer.knob.js",
               parameter_enable=0, border=0, ignoreclick=1, varname=f"knob_{name}")
    cfgm = obj(f"loadmess cfg {lo} {hi} {UNITS.get(ustyle, 'int')}", (640 + at[0], 560 + at[1], 140, 22))
    wire(cfgm, 0, view, 0)
    d = box("live.dial", (700 + at[0], 600 + at[1], nk["w"], nk["h"]), ins=1, outs=2, outtypes=["", "float"],
            pres=pres, varname=longn, parameter_enable=1,
            appearance=nk["app"], **info(name, longn), **DIAL,
            saved_attribute_attributes=valueof(longn, short, ptype, lo, hi, init, ustyle, expo, units))
    pv = obj("prepend v", (700 + at[0], 690 + at[1], 60, 22))
    wire(d, 0, pv, 0); wire(pv, 0, view, 0)
    KNOBS.append((d, view))
    ctl[name] = d
    to_engine(name, d, 700 + at[0], 655 + at[1])
    return d


# Carbon buttons: off = a 1 px track outline, label-coloured text; on = filled accent, text in the background colour
# live.text / live.tab draw from the active* colours (the active attribute is 1); the plain ones are for active 0.
# The old device set mostly the plain ones, so Live's defaults showed through: now both sets are given.
OFFON = dict(activebgcolor=rgba(PANEL), bgcolor=rgba(PANEL), activebgoncolor=rgba(ACCENT), bgoncolor=rgba(ACCENT),
             activetextcolor=rgba(LABEL), textcolor=rgba(LABEL), activetextoncolor=rgba(BG),
             bordercolor=rgba(TRACK), focusbordercolor=rgba(TRACK), rounded=RND)


def tab(name, longn, short, items, init, pres, lines_, param=True, at=(0, 0)):
    extra = {"parameter_enable": 1, "saved_attribute_attributes": valueof(longn, short, 2, 0, len(items) - 1, init, 9, enum=items)} \
        if param else {"parameter_enable": 0}
    t = box("live.tab", (1300 + at[0], 600 + at[1], 60, 30), ins=1, outs=3, outtypes=["", "", "float"], pres=pres,
            num_lines_patching=lines_, num_lines_presentation=lines_, varname=longn, **info(name, longn),
            **OFFON, fontname=SANS_M, fontsize=7.5, spacing_x=2, spacing_y=2, **extra)
    ctl[name] = t
    to_engine(name, t, 1300 + at[0], 640 + at[1])
    return t


def button(name, text_, pres, toggle=False, param=True, init=0, longn=None, at=(0, 0)):
    """Every visible button is a live.text in Toggle mode and a Live parameter (12-12c, measured in Live 12-12b):
    Live drew Button-mode live.text with round ends, and a live.text that is not a parameter never showed its lit
    state (Free / Lock / Mute / Solo under the waveform). param=False = a hidden parameter (not saved, not automatable).
    A one-press button (toggle=False) springs back: its 1 goes out, then "set 0" (deferred) turns it off again, so
    the next press sends 1 again (the engine acts on 1 only)."""
    longn = longn or text_
    extra = {"parameter_enable": 1, "saved_attribute_attributes": valueof(longn, longn, 2, 0, 1, init, 9, enum=["off", "on"],
                                                                          invisible=0 if param else 2)}
    b = box("live.text", (1500 + at[0], 600 + at[1], 60, 17), ins=1, outs=2, outtypes=["", ""], pres=pres,
            text=text_, texton=text_, mode=1, varname=longn, **info(name, longn),
            fontname=SANS_M, fontsize=7.5, **OFFON, **extra)
    ctl[name] = b
    to_engine(name, b, 1500 + at[0], 630 + at[1])
    if not toggle:
        dl = obj("deferlow", (1500 + at[0] + 70, 630 + at[1], 55, 22))
        z = msg("set 0", (1500 + at[0] + 70, 655 + at[1], 40, 22))
        wire(b, 0, dl, 0); wire(dl, 0, z, 0); wire(z, 0, b, 0)
    return b


# ---- SOURCE: the files (numbered, named cells), Drop, Clear all, and the slicing column (approved concept) ----
# One panel, two titles like Groove / Shape: FILES over the list, SLICING over Sens / Min len / Hits-Notes (all
# files). The jsui holds only the cells (its title is a header(), so nothing overlaps).
fx = PX["files"] + SG          # Files: 4.5 px at every edge and either side of the divider
DROP_Y = STRIP_Y - 3 - DROPH   # Drop sits above Clear all, which is on the strip line like every bottom button
LIST_Y = TOP                   # the list starts on the shared content line (y 24)
FILES_H = DROP_Y - 3 - LIST_Y
# the slicing column sits with equal gaps between the divider and the panel's right edge
_DIV_R = fx + FLW + SG + 1                             # the divider's right side: 1 px wide, SG after the list
_SG = (PX["files"] + PANEL_W["files"] - _DIV_R - CELL) / 2
DX = _DIV_R + _SG
header("files", "FILES", 0, FLW)
header("files", "SLICING", DX - fx, CELL)
vline("files", _DIV_R - 0.5, TOP, _DIV_R - 0.5, BOTTOM)
files = box("jsui", (40, 500, FLW, 120), ins=1, outs=1, pres=(fx, LIST_Y, FLW, FILES_H), filename="wanderer.files.js",
            parameter_enable=0, border=0, **info("files", "Files"))
# live.drop only takes drops as a parameter (type "file"); invisible = never stored, never re-sent at load
drop = box("live.drop", (40, 650, 44, 30), ins=1, outs=2, pres=(fx, DROP_Y, FLW, DROPH), legend="Drop files here", varname="drop",
           parameter_enable=1, saved_attribute_attributes={"valueof": {"parameter_invisible": 2, "parameter_longname": "Drop",
                                                                      "parameter_shortname": "Drop", "parameter_type": 4}}, **info("drop", "Drop"), fontname=SANS_M, fontsize=7.5,
           textcolor=CLEAR, bordercolor=CLEAR, focusbordercolor=CLEAR, bgcolor=CLEAR)
# see-through (13g): the files panel view draws the strip and its legend under it, so Live never shows a file name
SPEC["files"].append({"k": "drop", "x": fx, "y": DROP_Y, "w": FLW, "h": DROPH, "s": "Drop files here"})
# the name Live hands over -> a full path (Max's File object finds Live's copies), then the engine
pdrop = obj("prepend drop", (40, 690, 80, 22))
jdrop = obj("js wanderer.drop.js", (40, 720, 120, 22))
wire(drop, 0, pdrop, 0); wire(pdrop, 0, jdrop, 0); wire(jdrop, 0, eng, 0)
# No "clear" back into the strip after a drop (13g): that loop (drop -> deferlow -> clear -> drop) took the keyboard
# from every knob in Live (found by cutting Wanderer down, user 12-13). The strip is see-through instead, so the file
# name Live writes into it is never seen (user 12-12: "visual junk").

# ---- waveform + per-file buttons ----
wx = PX["wave"] + IP
wave = box("jsui", (100, 500, WAVE_W, 134), ins=1, outs=1, pres=(wx, Y0, WAVE_W, 134), filename="wanderer.wave.js",
           parameter_enable=0, border=0, **info("wave", "Waveform"))
# Mix: invisible Live controls laid exactly over the drawn faders, Stereo cells and Mute buttons (Vol / Stereo /
# Mute of each file as Live parameters, so they can be automated, and clicking one shows its automation). The jsui
# still draws everything; it shows these only in the Mix view (hidden in Wave) and sets them ("set") when the
# engine's values change. Geometry = mixGeom() in wanderer.wave.js (area from y 16, 118 high; 16 columns, gap 2).
MSW = (WAVE_W - 15 * 2) / 16
for f in range(16):
    xf = wx + f * (MSW + 2)
    v = box("live.slider", (1900 + f * 30, 400, 20, 60), ins=1, outs=2, outtypes=["", "float"],
            pres=(xf, Y0 + 29, MSW, 65), varname=f"mxv{f}", parameter_enable=1, hidden=1, relative=0,
            orientation=0, showname=0, shownumber=0, slidercolor=CLEAR, trioncolor=CLEAR, tribordercolor=CLEAR,
            textcolor=CLEAR, **info("mixvol", f"{f + 1} Vol"),
            saved_attribute_attributes=valueof(f"{f + 1} Vol", f"{f + 1} Vol", 0, -36, 6, 0, 4))
    w = box("live.numbox", (1900 + f * 30, 470, 20, 15), ins=1, outs=2, outtypes=["", "float"],
            pres=(xf, Y0 + 96, MSW, 11), varname=f"mxw{f}", parameter_enable=1, hidden=1, appearance=0,
            activebgcolor=CLEAR, activeslidercolor=CLEAR, textcolor=CLEAR, tricolor=CLEAR, bordercolor=CLEAR,
            focusbordercolor=CLEAR, **info("mixstereo", f"{f + 1} Stereo"),
            saved_attribute_attributes=valueof(f"{f + 1} Stereo", f"{f + 1} Stereo", 0, 0, 200, 100, 5))
    m = box("live.text", (1900 + f * 30, 490, 20, 15), ins=1, outs=2, outtypes=["", ""], pres=(xf, Y0 + 109, MSW, 11),
            text="", texton="", mode=1, varname=f"mxm{f}", parameter_enable=1, hidden=1,
            bgcolor=CLEAR, bgoncolor=CLEAR, activebgcolor=CLEAR, activebgoncolor=CLEAR, textcolor=CLEAR,
            activetextcolor=CLEAR, activetextoncolor=CLEAR, bordercolor=CLEAR, focusbordercolor=CLEAR,
            **info("mixmute", f"{f + 1} Mute"),
            saved_attribute_attributes=valueof(f"{f + 1} Mute", f"{f + 1} Mute", 2, 0, 1, 0, 9, enum=["off", "on"]))
    for src, kind, yy in ((v, "pvol", 520), (w, "pstereo", 545), (m, "pmute", 570)):
        pre = obj(f"prepend {kind} {f}", (1900 + f * 30, yy, 100, 22))
        wire(src, 0, pre, 0); wire(pre, 0, eng, 0)
# ...and invisible buttons (not parameters) for the rest of the Mix view: each file's number (select) and Solo, and
# the Wave tab. In the Mix view the jsui ignores clicks (they would not reach the Live controls under it: Live draws a
# jsui above them whatever the patch order, as the memory cells covered the Slot menu in 11-16a), so every click
# there lands on one of these; the buttons hand theirs back to the jsui ("mixclick ...").
def mixbutton(vn, pres, msgtext, x, y):
    bt = box("live.text", (x, y, 20, 15), ins=1, outs=2, outtypes=["", ""], pres=pres, text="", texton="", mode=0,
             varname=vn, parameter_enable=0, hidden=1, bgcolor=CLEAR, bgoncolor=CLEAR, activebgcolor=CLEAR,
             activebgoncolor=CLEAR, textcolor=CLEAR, activetextcolor=CLEAR, activetextoncolor=CLEAR,
             bordercolor=CLEAR, focusbordercolor=CLEAR)
    # a live.text in Button mode sends a bang on click (Max reference; 11-18b assumed 1 / 0 and put [sel 1] here, which
    # dropped every click: Mix numbers, Solo and the Wave tab did nothing, 11-26b). A bang goes straight on; should
    # a number come instead, only the 1 counts (a 1-then-0 would otherwise flip Solo twice).
    rb = obj("route bang", (x, y + 20, 60, 22), ins=2, outs=2)
    sel = obj("sel 1", (x + 30, y + 45, 40, 22), ins=2, outs=2, outtypes=["bang", ""])
    mm = msg(msgtext, (x, y + 70, 80, 22))
    wire(bt, 0, rb, 0); wire(rb, 0, mm, 0); wire(rb, 1, sel, 0); wire(sel, 0, mm, 0); wire(mm, 0, wave, 0)
for f in range(16):
    xf = wx + f * (MSW + 2)
    mixbutton(f"mxn{f}", (xf, Y0 + 16, MSW, 10), f"mixclick num {f}", 1900 + f * 30, 620)
    mixbutton(f"mxs{f}", (xf, Y0 + 122, MSW, 11), f"mixclick s {f}", 1900 + f * 30, 700)
# the header's tabs (= tabs() in the jsui: Wave | Mix | Quant, 25 px, 2 apart): Wave and Quant from Mix
mixbutton("mxt", (wx + WAVE_W - 3 * 25 - 4, Y0, 25, 11), "mixclick wave", 2400, 620)
mixbutton("mxu", (wx + WAVE_W - 25, Y0, 25, 11), "mixclick quant", 2460, 620)
# Free / Lock / Mute / Solo of the selected file (13e): drawn by wanderer.fstrip.js (lit from "fstate"), with
# transparent NON-parameter live.text buttons over it for the clicks. Not parameters: the device sets them itself
# whenever the file changes, and Live counted a set with such changes as unsaved (user 12-13). Their own values are
# kept in step by "set" from fstate.
fstrip = box("jsui", (1440, 520, 200, 17), ins=1, outs=0, pres=(wx + WX[0], STRIP_Y, WX[3] + WC - WX[0], SH),
             filename="wanderer.fstrip.js", parameter_enable=0, border=0, ignoreclick=1, varname="fstrip")
_cells = " ".join(f"{WX[i] - WX[0]:.2f} {WC:.2f}" for i in range(4))
wire(obj(f"loadmess cells {_cells}", (1440, 490, 200, 22)), 0, fstrip, 0)
CLEARBTN = dict(activebgcolor=CLEAR, bgcolor=CLEAR, activebgoncolor=CLEAR, bgoncolor=CLEAR, activetextcolor=CLEAR,
                textcolor=CLEAR, activetextoncolor=CLEAR, bordercolor=CLEAR, focusbordercolor=CLEAR)


def clearbutton(name, text_, i, longn, x, y, help_=None):
    # Button mode (13f): a non-parameter Toggle-mode live.text keeps its own on / off that "set" does not reach in Live
    # (user 13e: Mute / Solo would not switch off; 11-16b saw the same). A button has no state: every press is a press.
    b = box("live.text", (x, y, 60, 17), ins=1, outs=2, outtypes=["", ""], pres=(wx + WX[i], STRIP_Y, WC, SH),
            text=text_, texton=text_, mode=0, parameter_enable=0, varname=longn, **info(help_ or name, longn), **CLEARBTN)
    ctl[name] = b
    return b


ffree = clearbutton("flock", "Free", 0, "File Free", 1500, 560)
flockb = clearbutton("flockb", "Lock", 1, "File Lock", 1570, 560, help_="flock")
# every press: Free = "flock 0", Lock = "flock 1", Mute / Solo = a flip (no value: the engine flips; nothing is sent
# when the device opens, as these are not parameters). [t b]: a Button-mode live.text sends a bang.
for bb, text_, xx in ((ffree, "flock 0", 1500), (flockb, "flock 1", 1570)):
    tb = obj("t b", (xx, 575, 30, 22), outtypes=["bang"]); mm = msg(text_, (xx, 600, 50, 22))
    wire(bb, 0, tb, 0); wire(tb, 0, mm, 0); wire(mm, 0, eng, 0)
for nm, tx, i, ln, xx in (("fmuteflip", "Mute", 2, "File Mute", 1640), ("fsoloflip", "Solo", 3, "File Solo", 1710)):
    bb = clearbutton(nm, tx, i, ln, xx, 560)
    tb = obj("t b", (xx, 575, 30, 22), outtypes=["bang"]); mm = msg(nm, (xx, 600, 60, 22))
    wire(bb, 0, tb, 0); wire(tb, 0, mm, 0); wire(mm, 0, eng, 0)
button("finit", "Init", ((wx + WX[4]), STRIP_Y, WC, SH), param=False, at=(80, 40))
button("fclear", "Clear", ((wx + WX[5]), STRIP_Y, WC, SH), param=False, at=(160, 40))
button("frand", "Random", ((wx + WX[6]), STRIP_Y, WC, SH), param=False, longn="Random file", at=(240, 40))

# ---- the per-file page ----
pgx = PX["page"] + IP
page = box("jsui", (400, 500, PAGE_W, 153), ins=1, outs=1, pres=(pgx, Y0, PAGE_W, PH - 8), filename="wanderer.page.js",
           parameter_enable=0, border=0, **info("page", "File settings"))

MENU = dict(fontname=MONO, bgcolor=rgba(WELL), activebgcolor=rgba(WELL), textcolor=rgba(TXT), activetextcolor=rgba(TXT),
            arrowcolor=rgba(LABEL), bordercolor=rgba(WELL), focusbordercolor=rgba(WELL))   # no outline (12-12c)
# a fold tab looks the same open or folded (its "<" / ">" says which); rsel.js fills the Random one while selective
FOLD = dict(OFFON, activebgoncolor=rgba(PANEL), bgoncolor=rgba(PANEL), activetextoncolor=rgba(LABEL))

# ---- fold tab: hides the Page panel, slides everything to its right to the left, narrows the device ----
# the tab stays put; wanderer.collapse.js finds the boxes by position (no renaming, so Live's parameter names stay).
# The value is a hidden stored parameter, so the set reopens the way it was left.
ptab = box("live.text", (1500, 700, PT, 40), ins=1, outs=2, outtypes=["", ""],
           pres=(PX["ptab"] + 1, PY + 2, PT - 2, PH - 4), text="<", texton=">", mode=1, varname="Page Folded",
           parameter_enable=1, **info("ptab", "Fold file settings"), fontname=SANS_M, fontsize=10.0,
           **FOLD,
           saved_attribute_attributes=valueof("Page Folded", "Fold", 2, 0, 1, 1, 9, enum=["open", "folded"], invisible=1))   # folded by default (user 12-12: rarely used)
# not banged at load: a bang flips a Toggle-mode live.text (12-12c, both folds opened); collapse.js reads its value
PSHIFT = PANEL_W["page"] + 5
pcol = obj("js wanderer.collapse.js", (1500, 760, 150, 22), ins=1, outs=1)
# fold 0: the Page panel; fold 1: the Random slot panel (each: its x, its width, where the part that slides starts, the shift)
RSHIFT = PANEL_W["rsel"] + 5
pcfg = msg(f"config {DEVICE_W} {PX['page']} {PANEL_W['page']} {PX['master']} {PSHIFT} "
           f"{PX['rsel']} {PANEL_W['rsel']} {PX['memory']} {RSHIFT}", (1500, 730, 320, 22))
pfold = obj("prepend fold 0", (1500, 745, 90, 22))
wire(ptab, 0, pfold, 0); wire(pfold, 0, pcol, 0)
wire(thisdev, 0, pcfg, 0); wire(pcfg, 0, pcol, 0)
wire(pcol, 0, thisdev, 0)

# ---- the global panel (12-12c redesign, approved mockup design/ui-redesign-v2.png): what changes every file ----
# TIME (when hits land) | SOUND (how they sound) | VARIATION (how much things move, what may happen). Each section has
# its own Random (Rhythm, Sound, All) with its depth bar on the strip line; Undo sits on Variation's title line.
# Vertical edges: in every block, boxes in different rows start and end on the same column edges (RULEBOOK).
TL = PX["master"] + IP
TR = TL + TIME_W
D1 = TR + 5; SL = D1 + 5; SR = SL + SOUND_W
D2 = SR + 5; VL = D2 + 5; VR = VL + VAR_W
assert abs(VR - (PX["master"] + PANEL_W["master"] - IP)) < 0.01
B1, B2, ROWLINE = 30, 101, 88   # label baselines of the two rows (shared by every section) and the line between them
for d in (D1, D2):
    vline("master", d, TITLE_Y, d, BOTTOM)
for x0, x1 in ((TL, TR), (SL, SR), (VL, VR)):
    vline("master", x0, ROWLINE, x1, ROWLINE)


def vbar(panel, name, longn, short, lo, hi, init, ustyle, pres, at=(0, 0)):
    """A depth bar drawn by the panel view (well, outline, accent fill, value) under a see-through horizontal
    live.slider (a click sets it, a drag moves it): the parameter (same names as the old depth dials)."""
    x, y, w, h = pres
    SPEC[panel].append({"k": "bar", "n": name, "x": x, "y": y, "w": w, "h": h, "lo": lo, "hi": hi, "v": init, "u": UNITS.get(ustyle, "int")})
    d = box("live.slider", (700 + at[0], 600 + at[1], 44, 15), ins=1, outs=2, outtypes=["", "float"], pres=pres,
            varname=longn, parameter_enable=1, **info(name, longn), **dict(SLIDER, orientation=1, relative=0),
            saved_attribute_attributes=valueof(longn, short, 0, lo, hi, init, ustyle))
    ctl[name] = d
    to_engine(name, d, 700 + at[0], 655 + at[1])
    VKNOBS.append((panel, name))
    return d


# TIME: Density big, Length, Steps | Fine; below: Free | Lock for all files and the loop Bars (Density's and Length's
# columns), Quant and Drift on Steps' and Fine's; strip: Random (rhythm) + depth under Free | Lock, Quant to under
# Quant and Drift
header("master", "RHYTHM", 0)   # was TIME (user 12-14: "Rhythm is more intuitive")
_c1 = TL + G_BIG + G_G + G_S / 2
tc = [TL + G_BIG / 2, _c1, _c1 + G_G + G_S + G_LINE, _c1 + 2 * (G_G + G_S) + G_LINE]   # Steps | Fine after the pair line
vknob("master", "gdensity", "Density", "Density", -100, 100, 0, 0, tc[0], B1, "big", at=(60, 0))
vknob("master", "glen", "Length", "Length", -100, 100, 0, 0, tc[1], B1, at=(120, 0))
vknob("master", "gsteps", "Steps", "Steps", -32, 32, 0, 0, tc[2], B1, at=(540, 60))
vknob("master", "gfine", "Fine", "Fine", -50, 50, 0, 5, tc[3], B1, at=(600, 60))
_bx = tc[1] + G_S / 2 + G_G + 0.5   # the thin line that marks Steps / Fine as a pair (a full gap each side)
vline("master", _bx, B1 - 5, _bx, B1 + 36, "track")
LW = G_BIG + G_G + G_S                    # the left block: Density's and Length's columns
HW = (LW - GAP) / 2
vlabel("master", "All files \u00b7 Bars", TL + LW / 2, B2)
tab("glock", "Lock Mode", "Mode", ["Free", "Lock"], 1, (TL, B2 + 3, LW, SH), 1, at=(80, 0))
tab("locklen", "Lock Bars", "Bars", ["1", "2", "4", "8"], 0, (TL, B2 + 3 + SH + 4, LW, SH), 1, at=(160, 0))
vknob("master", "quant", "Quant", "Quant", 0, 100, 100, 5, tc[2], B2, at=(0, 0))
vknob("master", "gdrift", "Drift Amount", "Drift", 0, 200, 25, 5, tc[3], B2, at=(780, 60))   # starts at 25 % (13d, user)
button("grrhythm", "Random", (TL, STRIP_Y, HW, SH), longn="Random Rhythm", at=(0, 360))
vbar("master", "rdrhythm", "Rhythm Depth", "Depth", 0, 100, 100, 5, (TL + HW + GAP, STRIP_Y, HW, SH), at=(1700, 0))
QX = tc[2] - G_S / 2
qto = box("live.menu", (1300, 600, 60, 15), ins=1, outs=3, outtypes=["", "", "float"],
          pres=(QX, STRIP_Y, TR - QX, SH), varname="Quant To", parameter_enable=1, **info("qhit", "Quant To"),
          fontsize=7.5, **MENU,
          saved_attribute_attributes=valueof("Quant To", "Quant to", 2, 0, 3, 2, 9, enum=["to 1/4", "to 1/8", "to 1/16", "to 1/32"]))
ctl["qhit"] = qto
to_engine("qhit", qto, 1300, 640)

# SOUND (13j restructure, user): three cells like Variation, each a column with every knob centred over its cell:
#   1: Attack over Pitch            2: Release, Hold, P.Env, Random            3: Filter, Key, Scale, depth
header("master", "SOUND", SL - TL)
cx = [SL + k * (U + GAP) for k in range(3)]
cc = [x + U / 2 for x in cx]
vknob("master", "gattack", "Attack", "Attack", -100, 100, 0, 5, cc[0], B1, at=(480, 60))
vknob("master", "grelease", "Release", "Release", 0, 100, 0, 5, cc[1], B1, at=(660, 60))
vknob("master", "gfilter", "Filter", "Filter", -100, 100, 0, 5, cc[2], B1, at=(420, 60))
button("ghold", "Hold", (cx[1], ROWLINE - SH - 2, U, 13), toggle=True, init=0, longn="Hold", at=(660, 140))
vknob("master", "gpitch", "Pitch", "Pitch", -24, 24, 0, 7, cc[0], B2, "mid", at=(360, 0))
vknob("master", "gpenv", "Pitch Env", "P.Env", -100, 100, 100, 5, cc[1], B2, at=(300, 60))
KX = cx[2]; KW = U
vlabel("master", "Key", KX + KW / 2, B2)
keym = box("live.menu", (1500, 900, 60, 15), ins=1, outs=3, outtypes=["", "", "float"],
           pres=(KX, B2 + 3, KW, 13), varname="Key", parameter_enable=1, **info("gkey", "Key"),
           fontsize=7.5, **MENU,
           saved_attribute_attributes=valueof("Key", "Key", 2, 0, 12, 0, 9, enum=[
               "-", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]))
ctl["gkey"] = keym
to_engine("gkey", keym, 1500, 930)
vlabel("master", "Scale", KX + KW / 2, B2 + 23)
scale = box("live.menu", (1400, 900, 80, 15), ins=1, outs=3, outtypes=["", "", "float"],
            pres=(KX, B2 + 26, KW, 13), varname="Scale", parameter_enable=1, **info("gscale", "Scale"),
            fontsize=7.5, **MENU,
            saved_attribute_attributes=valueof("Scale", "Scale", 2, 0, 11, 0, 9, enum=[
                "Chrom", "Major", "Minor", "Dorian", "Phryg", "Lydian", "Mixo", "HarMin",
                "MajPen", "MinPen", "Fifths", "Octave"]))
ctl["gscale"] = scale
to_engine("gscale", scale, 1400, 930)
button("grsound", "Random", (cx[1], STRIP_Y, U, SH), longn="Random Sound", at=(80, 360))
vbar("master", "rdsound", "Sound Depth", "Depth", 0, 100, 100, 5, (cx[2], STRIP_Y, U, SH), at=(1760, 0))

# VARIATION: Macro big, Chaos, Mutate; Allow 3 x 2; strip: Random all over two Allow columns, its depth the third;
# Undo on the title line in the third column
header("master", "VARIATION", VL - TL)
AW = U
vc = [VL + G_BIG / 2] + [VL + G_BIG + G_G + G_S / 2 + i * (G_G + G_S) for i in range(2)]
vknob("master", "macro", "Macro", "Macro", 0, 175, 100, 5, vc[0], B1, "big", at=(180, 0))
vknob("master", "chaos", "Chaos", "Chaos", 0, 100, 50, 5, vc[1], B1, at=(240, 0))
vknob("master", "mutate", "Mutate", "Mutate", 0, 100, 0, 5, vc[2], B1, at=(300, 0))
vlabel("master", "Allow", (VL + VR) / 2, B2)
for i, (n, t) in enumerate((("gtrip", "Trip"), ("gdot", "Dot"), ("gptch", "Pitch"), ("grev", "Rev"), ("gbuzz", "Buzz"), ("grepeat", "Rep"))):
    # a 3 x 2 block: Trip Dot Pitch / Rev Buzz Rep; every switch starts off
    button(n, t, (VL + (i % 3) * (AW + GAP), B2 + 3 + (i // 3) * (SH + 4), AW, SH), toggle=True,
           init=0, longn="Allow " + t, at=(i * 70, 200))
for n in ("gtrip", "gdot", "gptch", "grev", "gbuzz", "grepeat"):
    for b in boxes:
        if b["box"]["id"] == ctl[n]:
            b["box"]["fontsize"] = 6.6
button("grand", "Random all", (VL, STRIP_Y, 2 * AW + GAP, SH), longn="Random all", at=(160, 360))
vbar("master", "rdall", "Random Depth", "Depth", 0, 100, 100, 5, (VR - AW, STRIP_Y, AW, SH), at=(1820, 0))
undob = button("undo", "Undo", (VR - AW, TITLE_Y - 1.5, AW, 13), at=(160, 300))
clearall = button("clearall", "Clear all", (fx, STRIP_Y, FLW, SH), at=(80, 300))

# ---- the Random slot panel: which slots Random All / Sound / Rhythm change (folded by default) ----
rtab = box("live.text", (1650, 700, PT, 40), ins=1, outs=2, outtypes=["", ""],
           pres=(PX["rtab"] + 1, PY + 2, PT - 2, PH - 4), text="<", texton=">", mode=1, varname="Random Slots Folded",
           parameter_enable=1, **info("rtab", "Random slots"), fontname=SANS_M, fontsize=10.0,
           **FOLD,
           saved_attribute_attributes=valueof("Random Slots Folded", "Slots", 2, 0, 1, 1, 9, enum=["open", "folded"], invisible=1))
# not banged at load either (see the Page tab); collapse.js reads its value
rfold = obj("prepend fold 1", (1650, 745, 90, 22))
wire(rtab, 0, rfold, 0); wire(rfold, 0, pcol, 0)
rsel = box("jsui", (800, 500, FC, 153), ins=1, outs=2, pres=(PX["rsel"] + IP, Y0, FC, STRIP_Y + SH - Y0),
           filename="wanderer.rsel.js", parameter_enable=0, border=0, **info("rsel", "Random slots"))
wire(rsel, 1, rtab, 0)   # tints the tab while any slot is left out

# ---- memory ----
mx = PX["memory"] + OIP
MW = 2 * OC + CG
MEM_H = 106
# the title is drawn like every other panel's (live.comment + line), not in the jsui: the jsui covered the Slot menu
# beside the title in Live (11-16a). The jsui starts below the title and holds only the cells.
header("memory", "MEMORY", 0, MW, textw=MW - 27)   # one line under title + Slot
mem = box("jsui", (700, 500, 75, 112), ins=1, outs=1, pres=(mx, Y0 + 14, MW, MEM_H - 14), filename="wanderer.memory.js",
          parameter_enable=0, border=0, **info("memory", "Memory"))
vlabel("memory", "Slide", mx + MW / 2, Y0 + MEM_H + 11)
slide = box("live.menu", (1400, 1000, 80, 15), ins=1, outs=3, outtypes=["", "", "float"],
            pres=(mx, Y0 + MEM_H + 15, MW, 14), varname="Slide", parameter_enable=1, **info("slide", "Slide"),
            fontsize=7.5, **MENU,
            saved_attribute_attributes=valueof("Slide", "Slide", 2, 0, 6, 0, 9,
                                               enum=["Off", "1/4", "1 bar", "2 bar", "4 bar", "8 bar", "16 bar"]))
ctl["slide"] = slide
to_engine("slide", slide, 1400, 1030)
# Slot: the automatable memory slot (- / 1..8), a small menu right of "MEMORY" (approved mockup ui-slot-mockup.html):
# clicking it shows its automation in Live (the cells are a jsui, which Live can't point to). Live or the menu moves
# it: "aslot" -> the engine recalls that slot without an Undo step. Cell clicks don't touch it (Live sent its earlier
# value back and the selection jumped). Ignored while the set loads. Above the jsui (made later).
slotp = box("live.menu", (1500, 1000, 60, 15), ins=1, outs=3, outtypes=["", "", "float"], varname="Slot",
            pres=(mx + MW - 20, TITLE_Y - 2, 20, 14), parameter_enable=1, **info("slotp", "Slot"),   # 14 = Live's least; centred on the title bar
            fontsize=7.5, **MENU,
            saved_attribute_attributes=valueof("Slot", "Slot", 2, 0, 8, 0, 9, enum=["-", "1", "2", "3", "4", "5", "6", "7", "8"]))
ctl["aslot"] = slotp
to_engine("aslot", slotp, 1500, 1030)
button("store", "Store", (mx, STRIP_Y, OC, SH), at=(160, 300))
button("clearslot", "Clear", (mx + OC + CG, STRIP_Y, OC, SH), longn="Clear Slot", at=(240, 300))

# ---- slicing (all files): the SOURCE panel's right column ----
# Sens on the shared first row (label baseline 30, as Groove / Shape), Min len centred between it and Hits | Notes
vknob("files", "msens", "Detect Sens", "Sens", -50, 50, 0, 0, DX + CELL / 2, 30, at=(420, 0))
vknob("files", "mlen", "Detect Min Len", "Min len", -100, 100, 0, 0, DX + CELL / 2, 90.5, at=(480, 0))
tab("gmethod", "Detect Method", "Method", ["Hits", "Notes"], 0, (DX, STRIP_Y, CELL, SH), 1, at=(240, 0))
for b in boxes:
    if b["box"]["id"] == ctl["gmethod"]:
        b["box"]["fontsize"] = 6.4

# ---- out (mockup 8): Volume big + Stereo | Even, Comp (gain reduction under it) | Limit; the level meter on the right ----
header("out", "OUT")
OL = PX["out"] + OIP
OR = OL + 2 * OC + CG              # the controls' right edge; the meter sits after it
# two columns (user 13a: Stereo and Comp were not in one column): Volume / Even on the left, Stereo / Comp on the right
OC1, OC2 = OL + 20, OR - 14
vknob("out", "volume", "Volume", "Volume", -70, 24, 0, 4, OC1, B1, "big", at=(720, 0))
vknob("out", "stereo", "Stereo", "Stereo", 0, 200, 25, 5, OC2, B1, at=(660, 0))
vline("out", OL, ROWLINE, OR, ROWLINE)
_ecx, _ccx = OC1, OC2
vknob("out", "even", "Even", "Even", 0, 100, 0, 5, _ecx, B2, at=(540, 0))
vknob("out", "comp", "Comp", "Comp", 0, 100, 0, 5, _ccx, B2, at=(600, 0))
# gain reduction (Comp and Limit) as a 3 px bar under Comp's value, as wide as its ring; the jsui is 8 px tall (RULEBOOK: a jsui a few
# px tall showed as a black box in Live, 12-12a) and draws only the bar, at its top. A jsui though the RULEBOOK wants
# moving parts out of jsui: user 12-13 (13g tried Live's meter) "bring back the previous meter, it looked better". It
# redraws only per quarter dB, and the engine sends "meter" only when that changes (13f).
_vb = ring_geom("small", B2)[3]
_gy = (_vb + 1.5 + STRIP_Y) / 2 - 1.5       # the 3 px bar midway between the value's foot and Limit's top
gr = box("jsui", (900, 500, 30, 8), ins=1, outs=0, pres=(_ccx - 11, _gy, 22, 8),
         filename="wanderer.gr.js", parameter_enable=0, border=0, ignoreclick=1)
# Limit: a slider (0 off, 10 safety catch, up to 100 pushed hard). Its own parameter name, so sets saved with the old
# on/off button open at the default instead of reading "on" (1) as 1 %.
lim = box("live.numbox", (1760, 600, 44, 15), ins=1, outs=2, outtypes=["", "float"],
          pres=(OL, STRIP_Y, OR - OL, SH), varname="Limiter", parameter_enable=1,
          **info("limit", "Limiter"), fontname=MONO, fontsize=7.5, activeslidercolor=rgba(ACCENT, 0.55),
          activebgcolor=rgba(WELL), bgcolor=rgba(WELL), textcolor=rgba(TXT), activetextcolor=rgba(TXT),
          bordercolor=rgba(TRACK), focusbordercolor=rgba(TRACK), appearance=1,
          tricolor=CLEAR, tricolor2=CLEAR, activetricolor=CLEAR, activetricolor2=CLEAR,   # no triangle (12-12c)
          saved_attribute_attributes=valueof("Limiter", "Limit", 1, 0, 100, 10, 9, units="Limit %d"))
ctl["limit"] = lim
to_engine("limit", lim, 1760, 630)
# the output level, L | R: Live's own meters (cheap, drawn by Live), vertical, 4 px each, 1 px apart, from the content
# line to the panel's bottom line (user 12-12: "a vertical meter to check level left right")
for k in range(2):
    mt = box("live.meter~", (1000 + 40 * k, 360, 6, 30), ins=1, outs=1, outtypes=["list"],
             pres=(OR + OIP + k * 5, TOP, 4, BOTTOM - TOP), orientation=0, parameter_enable=0,
             coldcolor=rgba(ACCENT), warmcolor=rgba(SECOND), overloadcolor=rgba(ALERT), hotcolor=rgba(ALERT), offcolor=rgba(WELL))
    wire(eng, k, mt, 0)

# ---- the panel views: one jsui per viewed panel, in the background layer under every control of the panel ----
PVIEW = {}
assert len({round(PANEL_W[k]) for k in VIEWED}) == len(VIEWED), "each viewed panel needs its own width (wanderer.panel.js picks its part by width)"
for k in VIEWED:
    PVIEW[k] = box("jsui", (2600 + 70 * VIEWED.index(k), 500, 60, 60), ins=1, outs=0, pres=(PX[k], PY, PANEL_W[k], PH),
                   filename="wanderer.panel.js", parameter_enable=0, border=0, background=1,
                   ignoreclick=1, varname=f"panel_{k}")
for k, n in VKNOBS:
    wire(PRE[n], 0, PVIEW[k], 0)


def write_panel_spec():
    """SPEC (device coordinates) -> each view's own coordinates, into wanderer.panel.js between its markers."""
    out = {}
    for k, items in SPEC.items():
        ox, oy = PX[k], PY
        loc = []
        for it in items:
            it = dict(it)
            for key in ("x", "cx", "x0", "x1"):   # (a bar's w / h stay)
                if key in it:
                    it[key] = round(it[key] - ox, 3)
            for key in ("y", "base", "y0", "y1"):
                if key in it:
                    it[key] = round(it[key] - oy, 3)
            loc.append(it)
        out[k] = {"w": PANEL_W[k], "items": loc}
    js = OUT / "wanderer.panel.js"
    src = js.read_text()
    a, b = src.index("/*SPEC*/"), src.index("/*END SPEC*/")
    js.write_text(src[:a] + "/*SPEC*/var SPEC = " + json.dumps(out, separators=(",", ":")) + ";" + src[b:])


# ---- wiring of the views ----
for v in (files, wave, page, mem, gr, rsel):
    wire(eng, 2, v, 0)
for v in (files, wave, page, mem, rsel):
    wire(v, 0, eng, 0)
# No load bang to the controls (13f): Live already sends every parameter's value as the device opens (before
# live.thisdevice), and the bang to the menus / tabs / Limit box took the keyboard from every knob in Live (arrow keys,
# Delete and typed numbers did nothing; found by cutting Wanderer down, user 12-13: W7 / W8).

# per-file buttons follow the selected file: "fstate <lock> <mute>"
pst = obj("prepend state", (200, 500, 90, 22)); wire(route, 0, pst, 0); wire(pst, 0, fstrip, 0)   # the drawing
# Undo is greyed out when there is nothing to undo ("undo <steps>")
usel = obj("sel 0", (480, 440, 40, 22), ins=2, outs=2, outtypes=["bang", ""])
_c = lambda name, c, a=1.0: f"{name} {c[0]:.3f} {c[1]:.3f} {c[2]:.3f} {a}"
ugrey = msg(", ".join((_c("activetextcolor", DIM), _c("textcolor", DIM), _c("bordercolor", TRACK, 0.5))), (480, 470, 300, 22))
uon = msg(", ".join((_c("activetextcolor", LABEL), _c("textcolor", LABEL), _c("bordercolor", TRACK))), (480, 500, 300, 22))
wire(route, 4, usel, 0); wire(usel, 0, ugrey, 0); wire(usel, 1, uon, 0); wire(ugrey, 0, undob, 0); wire(uon, 0, undob, 0)
# Clear All asks to be pressed again
sel = obj("sel 1 0", (300, 440, 60, 22), ins=3, outs=3, outtypes=["bang", "bang", ""])
m1 = msg("text Sure?", (300, 500, 70, 22)); m0 = msg("text Clear all", (380, 500, 80, 22))
wire(route, 1, sel, 0); wire(sel, 0, m1, 0); wire(sel, 1, m0, 0); wire(m1, 0, clearall, 0); wire(m0, 0, clearall, 0)
# Clear All resets the global controls
GSET = ["macro", "quant", "glen", "qhit", "gmethod", "chaos", "gdensity", "gpitch", "gfilter", "gattack", "grelease", "gkey", "gsteps", "gfine", "mutate", "gscale", "gtrip", "gdot",
        "gptch", "grev", "gbuzz", "grepeat", "glock", "locklen", "slide", "msens", "mlen", "rdall", "rdsound", "rdrhythm", "gdrift", "ghold", "gpenv"]
rg = obj("route " + " ".join(GSET), (200, 540, 500, 22), ins=2, outs=len(GSET) + 1)
wire(route, 2, rg, 0)
for k, n in enumerate(GSET):
    wire(rg, k, ctl[n], 0)

patcher = {
    "patcher": {
        "fileversion": 1,
        "appversion": {"major": 8, "minor": 6, "revision": 4, "architecture": "x64", "modernui": 1},
        "classnamespace": "box",
        "rect": [60.0, 60.0, 1800.0, 1300.0],
        "openrect": [0.0, 0.0, float(DEVICE_W), float(DEV_H)],
        "bglocked": 0, "openinpresentation": 1,
        "default_fontsize": 10.0, "default_fontface": 0, "default_fontname": "Arial Bold",
        "gridonopen": 1, "gridsize": [8.0, 8.0], "gridsnaponopen": 1, "objectsnaponopen": 1,
        "statusbarvisible": 2, "toolbarvisible": 1, "boxanimatetime": 200, "enablehscroll": 1,
        "enablevscroll": 1, "devicewidth": float(DEVICE_W), "description": "Wanderer",
        "digest": "", "tags": "", "style": "", "subpatcher_template": "",
        "boxes": boxes, "lines": lines,
        "dependency_cache": [
            {"name": n, "bootpath": ".", "patcherrelativepath": ".", "type": "TEXT", "implicit": 1}
            for n in ("wanderer.page.js", "wanderer.wave.js", "wanderer.files.js", "wanderer.memory.js", "wanderer.gr.js", "wanderer.drop.js", "wanderer.collapse.js", "wanderer.rsel.js", "wanderer.panel.js", "wanderer.knob.js", "wanderer.fstrip.js")
        ] + [{"name": "wanderer~.mxo", "type": "iLaX"}],
        "latency": 0, "is_mpe": 0, "minimum_live_version": "", "minimum_max_version": "",
        "platform_compatibility": 0,
        "project": {
            "version": 1, "creationdate": 3590052493, "modificationdate": 3590052493,
            "viewrect": [0.0, 0.0, 300.0, 500.0], "autoorganize": 1, "hideprojectwindow": 1,
            "showdependencies": 1, "autolocalize": 0, "contents": {"patchers": {}},
            "layout": {}, "searchpath": {}, "detailsvisible": 0,
            "amxdtype": 1768515945, "readonly": 0, "devpathtype": 0, "devpath": ".",
            "sortmode": 0, "viewmode": 0, "includepackages": 0,
        },
        "autosave": 0,
    }
}


def amxd(patch_json: bytes, devtype: bytes = b"iiii") -> bytes:
    """Unfrozen device container: ampf(type) + meta + ptch(JSON, NUL-terminated), little-endian lengths."""
    body = patch_json + b"\x00"
    return (b"ampf" + struct.pack("<I", 4) + devtype +
            b"meta" + struct.pack("<I", 4) + struct.pack("<I", 0) +
            b"ptch" + struct.pack("<I", len(body)) + body)


def main():
    OUT.mkdir(exist_ok=True)
    # background panels first in the list (drawn first = behind)
    boxes.sort(key=lambda b: 0 if b["box"].get("background") == 1 else 1)
    write_panel_spec()
    text = json.dumps(patcher, indent="\t").encode("utf-8")
    (OUT / "Wanderer.maxpat").write_bytes(text)
    (OUT / "Wanderer.amxd").write_bytes(amxd(text))
    ids = {b["box"]["id"] for b in boxes}
    for l in lines:
        s, d = l["patchline"]["source"], l["patchline"]["destination"]
        assert s[0] in ids and d[0] in ids, l
    # every connection must use an existing outlet / inlet
    byid = {b["box"]["id"]: b["box"] for b in boxes}
    for l in lines:
        s, d = l["patchline"]["source"], l["patchline"]["destination"]
        assert s[1] < byid[s[0]]["numoutlets"], (byid[s[0]].get("text"), s)
        assert d[1] < byid[d[0]]["numinlets"], (byid[d[0]].get("text"), d)
    # presentation inside the device
    for b in boxes:
        r = b["box"].get("presentation_rect")
        if r:
            assert r[0] >= 0 and r[1] >= 0 and r[0] + r[2] <= DEVICE_W + 0.01 and r[1] + r[3] <= DEV_H + 0.01, (b["box"].get("text"), r)
    # a live.text in Button mode sends a bang: nothing may filter it with [sel ...] (11-26b: the Mix buttons were dead)
    for l in lines:
        s, d = l["patchline"]["source"], l["patchline"]["destination"]
        sb, db = byid[s[0]], byid[d[0]]
        if sb["maxclass"] == "live.text" and sb.get("mode", 0) == 0 and s[1] == 0:
            assert not db.get("text", "").startswith("sel"), ("button mode live.text into", db.get("text"), sb.get("varname"))
    # no Live control gets a load bang (13f: it took the knobs' keyboard; 12-12c: it flipped Toggle buttons)
    for l in lines:
        s, d = l["patchline"]["source"], l["patchline"]["destination"]
        if byid[s[0]].get("text", "").startswith(("t b", "live.thisdevice", "loadbang")) and byid[d[0]]["maxclass"].startswith("live."):
            assert False, ("load bang into a Live control", byid[d[0]].get("varname"))
    # every visible button is a parameter in Toggle mode (12-12c: Live drew the others round or never lit them)
    for b in boxes:
        bb = b["box"]
        if bb["maxclass"] in ("live.text", "live.tab") and not bb.get("hidden") and bb.get("presentation_rect") \
                and bb.get("bgcolor", [0, 0, 0, 1])[3] > 0:   # (transparent buttons over a drawing are not drawn by Live)
            assert bb.get("parameter_enable") == 1, ("visible button that is not a parameter", bb.get("text"), bb.get("varname"))
            if bb["maxclass"] == "live.text":
                assert bb.get("mode") == 1, ("visible Button-mode live.text", bb.get("text"))
    longs = [b["box"]["saved_attribute_attributes"]["valueof"]["parameter_longname"] for b in boxes
             if b["box"].get("parameter_enable") == 1 and "saved_attribute_attributes" in b["box"]]
    dup = {n for n in longs if longs.count(n) > 1}
    assert not dup, ("parameter names used twice", dup)
    # every knob: its drawing and its transparent dial share one rectangle; the drawing comes first; no dial colour shows
    order = {b["box"]["id"]: i for i, b in enumerate(boxes)}
    for dd, vv in KNOBS:
        assert byid[dd]["presentation_rect"] == byid[vv]["presentation_rect"], ("knob drawing off its dial", byid[dd].get("varname"))
        assert order[vv] < order[dd], ("knob drawing after its dial", byid[dd].get("varname"))
        assert byid[vv].get("background", 0) == 0, "a knob drawing in the back layer does not show in Live (probe)"
        for k, c in DIAL.items():
            if k.endswith("color"):
                assert byid[dd][k][3] == 0, ("a dial colour shows", byid[dd].get("varname"), k)
    # the see-through depth-bar sliders: at least 14 px each way, and 9 px apart from any other in the same row (RULEBOOK)
    ks = [byid[ctl[n]]["presentation_rect"] for _, n in VKNOBS]   # the depth bars (see-through sliders)
    for r in ks:
        assert r[2] >= 14 and r[3] >= 14, ("knob slider too small", r)
    for i, a in enumerate(ks):
        for b in ks[i + 1:]:
            if a[1] < b[1] + b[3] and b[1] < a[1] + a[3]:
                gap = max(b[0] - (a[0] + a[2]), a[0] - (b[0] + b[2]))
                assert gap >= 9, ("sliders closer than 9 px", a, b)
    nparams = sum(1 for b in boxes if b["box"].get("parameter_enable") == 1)
    print(f"{len(boxes)} boxes, {len(lines)} connections, {nparams} Live parameters, device {DEVICE_W}x{DEV_H}")


if __name__ == "__main__":
    main()
