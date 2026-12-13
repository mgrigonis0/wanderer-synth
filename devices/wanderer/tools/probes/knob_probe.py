#!/usr/bin/env python3
"""Knob probe (2026-12-13): one live.dial in each appearance, coloured to Carbon v2, to see in Live how big each one
draws, and to test drag and double-click on each. Not part of Wanderer. Writes devices/wanderer/probes/KnobProbe.amxd
(an audio effect that passes audio through)."""
import json, struct
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "probes"
boxes, lines, _n = [], [], [0]


def box(maxclass, rect, text=None, ins=1, outs=1, outtypes=None, pres=None, **extra):
    _n[0] += 1
    b = {"id": f"obj-{_n[0]}", "maxclass": maxclass, "numinlets": ins, "numoutlets": outs,
         "patching_rect": [float(v) for v in rect]}
    if outs:
        b["outlettype"] = outtypes if outtypes is not None else [""] * outs
    if text is not None:
        b["text"] = text
    if pres is not None:
        b["presentation"] = 1
        b["presentation_rect"] = [float(v) for v in pres]
    b.update(extra)
    boxes.append({"box": b})
    return b["id"]


def wire(s, so, d, di):
    lines.append({"patchline": {"source": [s, so], "destination": [d, di]}})


def hx(h, a=1.0):
    return [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [a]


ACCENT, PANEL, BG, TRACK, TXT, LABEL, DIM = "#9584d2", "#1f1f20", "#19181a", "#4b4c4e", "#efeeef", "#b7b7b8", "#5e5f60"
CLEAR = [0, 0, 0, 0]
W, H = 560, 169

box("panel", (10, 10, 40, 30), ins=1, outs=0, pres=(4, 4, W - 8, H - 8), bgcolor=hx(PANEL), border=0, rounded=1,
    background=1, ignoreclick=1, mode=0)
box("live.comment", (10, 60, 200, 18), text="KNOB PROBE  -  drag, double-click, compare sizes", ins=1, outs=0,
    pres=(10, 6, 300, 14), textcolor=hx(TXT), fontname="Ableton Sans Bold", fontsize=7.5)

# (title, appearance, box w, box h)
KNOBS = [("Vertical", 0, 42, 52), ("Tiny", 1, 30, 30), ("Large", 3, 52, 64), ("Free small", 4, 24, 34),
         ("Free big", 4, 42, 52)]
x = 10
for i, (title, app, w, h) in enumerate(KNOBS):
    cw = max(w, 70)
    box("live.comment", (10 + 90 * i, 100, 80, 18), text=title, ins=1, outs=0, pres=(x, 24, cw, 12),
        textcolor=hx(LABEL), fontname="Ableton Sans Medium", fontsize=6.8, textjustification=1)
    d = box("live.dial", (10 + 90 * i, 130, w, h), ins=1, outs=2, outtypes=["", "float"],
            pres=(x + (cw - w) / 2, 40, w, h), varname=f"Probe {title}", parameter_enable=1,
            appearance=app, showname=0, shownumber=1, triangle=0,
            activedialcolor=hx(ACCENT), dialcolor=hx(ACCENT), activefgdialcolor=hx(TRACK), fgdialcolor=hx(TRACK),
            activeneedlecolor=hx(TXT), needlecolor=hx(TXT), textcolor=hx(TXT), bordercolor=CLEAR,
            focusbordercolor=hx(TRACK), panelcolor=hx(PANEL), tricolor=CLEAR, fontname="Menlo", fontsize=7.5,
            saved_attribute_attributes={"valueof": {
                "parameter_longname": f"Probe {title}", "parameter_shortname": title[:7], "parameter_type": 0,
                "parameter_mmin": 0, "parameter_mmax": 100, "parameter_initial_enable": 1, "parameter_initial": [30],
                "parameter_unitstyle": 5}})
    box("live.comment", (10 + 90 * i, 200, 80, 18), text=f"box {w} x {h}", ins=1, outs=0, pres=(x, 140, cw, 12),
        textcolor=hx(DIM), fontname="Ableton Sans Medium", fontsize=6.5, textjustification=1)
    x += cw + 7

# 13a: a Carbon knob DRAWN OVER a Live dial (the dial takes the mouse, the drawing hides it): Vertical and Large
for j, (title, app, w, h, kind) in enumerate((("Drawn over Vertical", 0, 30, 36, "vertical"), ("Drawn over Large", 3, 50, 48, "large"))):
    cw = 70
    box("live.comment", (500 + 90 * j, 100, 80, 18), text=title, ins=1, outs=0, pres=(x, 24, cw, 12),
        textcolor=hx(LABEL), fontname="Ableton Sans Medium", fontsize=6.3, textjustification=1)
    d = box("live.dial", (500 + 90 * j, 130, w, h), ins=1, outs=2, outtypes=["", "float"],
            pres=(x + (cw - w) / 2, 40, w, h), varname=f"Probe {title}", parameter_enable=1,
            appearance=app, showname=0, shownumber=1, triangle=0, activedialcolor=hx(ACCENT), dialcolor=hx(ACCENT),
            activefgdialcolor=hx(TRACK), fgdialcolor=hx(TRACK), textcolor=hx(TXT), bordercolor=CLEAR,
            fontname="Menlo", fontsize=7.5,
            saved_attribute_attributes={"valueof": {
                "parameter_longname": f"Probe {title}", "parameter_shortname": "Drawn", "parameter_type": 1,
                "parameter_mmin": 0, "parameter_mmax": 100, "parameter_initial_enable": 1, "parameter_initial": [30],
                "parameter_unitstyle": 5}})
    cover = box("jsui", (500 + 90 * j, 200, w, h), ins=1, outs=0, pres=(x + (cw - w) / 2, 40, w, h),
                filename="knobprobe.cover.js", parameter_enable=0, border=0, ignoreclick=1)
    pv = box("newobj", (500 + 90 * j, 260, 60, 22), text="prepend v", ins=1, outs=1)
    lb = box("newobj", (560 + 90 * j, 230, 60, 22), text="loadbang", ins=1, outs=1, outtypes=["bang"])
    wire(d, 0, pv, 0); wire(pv, 0, cover, 0); wire(lb, 0, d, 0)
    box("live.comment", (500 + 90 * j, 300, 80, 18), text="mouse = Live dial", ins=1, outs=0, pres=(x, 140, cw, 12),
        textcolor=hx(DIM), fontname="Ableton Sans Medium", fontsize=6.5, textjustification=1)
    x += cw + 7

pin = box("newobj", (10, 260, 60, 22), text="plugin~", ins=2, outs=2, outtypes=["signal", "signal"])
pout = box("newobj", (10, 300, 60, 22), text="plugout~", ins=2, outs=0)
wire(pin, 0, pout, 0); wire(pin, 1, pout, 1)

patcher = {"patcher": {
    "fileversion": 1,
    "appversion": {"major": 8, "minor": 6, "revision": 4, "architecture": "x64", "modernui": 1},
    "classnamespace": "box", "rect": [60.0, 60.0, 900.0, 500.0], "openrect": [0.0, 0.0, float(W), float(H)],
    "bglocked": 0, "openinpresentation": 1, "default_fontsize": 10.0, "default_fontface": 0,
    "default_fontname": "Arial Bold", "gridonopen": 1, "gridsize": [8.0, 8.0], "gridsnaponopen": 1,
    "objectsnaponopen": 1, "statusbarvisible": 2, "toolbarvisible": 1, "boxanimatetime": 200, "enablehscroll": 1,
    "enablevscroll": 1, "devicewidth": float(W), "description": "Knob probe", "digest": "", "tags": "", "style": "",
    "subpatcher_template": "", "boxes": boxes, "lines": lines, "dependency_cache": [{"name": "knobprobe.cover.js", "bootpath": ".", "patcherrelativepath": ".", "type": "TEXT", "implicit": 1}], "latency": 0, "is_mpe": 0,
    "minimum_live_version": "", "minimum_max_version": "", "platform_compatibility": 0,
    "project": {"version": 1, "creationdate": 3590052493, "modificationdate": 3590052493,
                "viewrect": [0.0, 0.0, 300.0, 500.0], "autoorganize": 1, "hideprojectwindow": 1, "showdependencies": 1,
                "autolocalize": 0, "contents": {"patchers": {}}, "layout": {}, "searchpath": {}, "detailsvisible": 0,
                "amxdtype": 1633771873, "readonly": 0, "devpathtype": 0, "devpath": ".", "sortmode": 0,
                "viewmode": 0, "includepackages": 0},
    "autosave": 0}}

if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    text = json.dumps(patcher, indent="\t").encode("utf-8")
    body = text + b"\x00"
    amxd = (b"ampf" + struct.pack("<I", 4) + b"aaaa" + b"meta" + struct.pack("<I", 4) + struct.pack("<I", 0) +
            b"ptch" + struct.pack("<I", len(body)) + body)
    (OUT / "KnobProbe.amxd").write_bytes(amxd)
    print("wrote", OUT / "KnobProbe.amxd", len(boxes), "boxes")
