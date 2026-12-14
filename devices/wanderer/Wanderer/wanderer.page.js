// wanderer.page.js — the selected file's settings (jsui, Max 8 / ES5).
// Left: the nine tabs. Right: the tab's controls on one grid (two rows of cells), and Random + Depth for the tab.
// Each dial: drag = value; drag its outer ring = the per-hit range (scaled by Chaos); click the text under it =
// fixed / rnd / walk; double-click = default. Shift = fine.
// in:  "tab <i> <depth%>", "pb <NP values>", "pr <NK ranges%>", "pm <NK modes>", "pv <p> <b> <r> <m>", "files/sel ..."
// out: "tab <i>", "set <p> b|r|m <value>", "rndtab 1", "tabdepth <v>"

inlets = 1;
outlets = 1;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

// theme "Carbon v2" (Rshaper THEME.md): greys carry the layout; the accent (Wanderer violet) only marks what is set or
// moves. The same values in every wanderer.*.js view and in tools/build_device.py.
var FONT = "Ableton Sans Medium", FONTB = "Ableton Sans Bold", MONO = "Menlo";
var ACCENT = [0.584, 0.518, 0.824];
var BG = [0.122, 0.122, 0.125];          // the panel (#1f1f20)
var INK = [0.098, 0.094, 0.102];         // text on the accent (#19181a)
var WELL = [0.063, 0.059, 0.067];
var TRACK = [0.294, 0.298, 0.306];
var DIVIDER = [0.18, 0.18, 0.188];
var TEXT = [0.937, 0.933, 0.937];
var LABEL = [0.718, 0.718, 0.722];

var TABS = [
    ["clock", "Clock"], ["slice", "Slice"], ["play", "Play"], ["pitch", "Pitch"], ["env", "Env"], ["filter", "Filter"],
    ["repeat", "Repeat"], ["grain", "Grain"], ["detect", "Detect"]
];

// parameter indices (must match the engine's enum P)
var P = { dens: 0, cont: 1, swing: 2, spread: 3, wstr: 4, start: 5, length: 6, rev: 7, loop: 8, pitch: 9, penv: 10, pdec: 11,
    glide: 12, att: 13, dec: 14, gate: 15, vol: 16, pan: 17, width: 18, cut: 19, res: 20, fenv: 21, fdec: 22, track: 23,
    rchance: 24, rcount: 25, rshape: 26, rfade: 27, rstep: 28, gsize: 29, gdens: 30, scan: 31, gjit: 32, gspread: 33,
    ftvar: 34, sens: 35, minlen: 36, v1: 37, v2: 38, v4: 39, v8: 40, v16: 41, v32: 42, trip: 43, dot: 44, derived: 45,
    smode: 46, engine: 47, ftype: 48, rspace: 49, method: 50, mstereo: 51,
    swplay: 52, swpitch: 53, swenv: 54, swfilter: 55, swrepeat: 56, swgrain: 57, unsure: 61 };
var NK = 34, NP = 62;
// the section switch of each tab (Clock, Slice and Detect have none): off = that section does nothing to the sound
var SWITCH = { play: P.swplay, pitch: P.swpitch, env: P.swenv, filter: P.swfilter, repeat: P.swrepeat, grain: P.swgrain };
// knob ranges: [lo, hi, exponent, default, label, unit]
var K = {};
K[P.dens] = [0, 100, 1, 50, "Density", "%"];      K[P.cont] = [-100, 100, 1, 0, "Contour", "+"];
K[P.swing] = [0, 100, 1, 0, "Swing", "%"];        K[P.spread] = [0, 100, 1, 30, "Spread", "%"];
K[P.wstr] = [0, 100, 1, 100, "Weight", "%"];      K[P.start] = [0, 100, 1, 0, "Start", "%"];
K[P.length] = [1, 100, 1, 100, "Length", "%"];    K[P.rev] = [0, 100, 1, 0, "Reverse", "%"];
K[P.loop] = [0, 100, 1, 0, "Loop", "%"];          K[P.pitch] = [-24, 24, 1, 0, "Pitch", "st"];
K[P.penv] = [-24, 24, 1, 0, "P.Env", "st"];       K[P.pdec] = [5, 1000, 3, 80, "P.Decay", "ms"];
K[P.glide] = [0, 500, 2, 0, "Glide", "ms"];       K[P.att] = [0, 1000, 3, 0, "Attack", "ms"];
K[P.dec] = [5, 2000, 3, 10, "Decay", "ms"];       K[P.gate] = [1, 100, 1, 100, "Gate", "%"];
K[P.vol] = [-36, 6, 1, 0, "Volume", "dB"];        K[P.pan] = [-100, 100, 1, 0, "Pan", "pan"];
K[P.width] = [0, 200, 1, 100, "Width", "%"];      K[P.cut] = [20, 20000, 3, 20000, "Cutoff", "Hz"];
K[P.res] = [0, 100, 1, 0, "Reso", "%"];           K[P.fenv] = [-100, 100, 1, 0, "F.Env", "+%"];
K[P.fdec] = [5, 2000, 3, 150, "F.Decay", "ms"];   K[P.track] = [0, 100, 1, 0, "Track", "%"];
K[P.rchance] = [0, 100, 1, 0, "Chance", "%"];     K[P.rcount] = [1, 16, 1, 3, "Count", "int"];
K[P.rshape] = [-100, 100, 1, 0, "Shape", "+"];    K[P.rfade] = [-100, 100, 1, -40, "Fade", "+"];
K[P.rstep] = [-7, 7, 1, 0, "Step", "int+"];       K[P.gsize] = [10, 500, 2, 80, "Size", "ms"];
K[P.gdens] = [1, 4, 1, 2, "Density", "int"];      K[P.scan] = [0, 200, 1, 100, "Scan", "%"];
K[P.gjit] = [0, 100, 1, 10, "Jitter", "%"];       K[P.gspread] = [0, 12, 1, 0, "Spread", "st"];
K[P.ftvar] = [0, 100, 1, 0, "Type var", "%"];     K[P.sens] = [0, 100, 1, 25, "Sens", "%"];
K[P.minlen] = [10, 1000, 2, 100, "Min len", "ms"];
var BIP = {}; BIP[P.cont] = 1; BIP[P.pitch] = 1; BIP[P.penv] = 1; BIP[P.pan] = 1; BIP[P.fenv] = 1; BIP[P.rshape] = 1; BIP[P.rfade] = 1; BIP[P.rstep] = 1;
var STEADY = {}; STEADY[P.swing] = 1;

// page layouts: rows of cells. {d: param} a dial; {t: [params], n: [names], cols, span, label, multi} switches
var PAGES = {
    clock: [[{ d: P.dens }, { d: P.cont }, { t: [P.derived], n: ["On"], cols: 1, span: 1, label: "Derived", multi: 1 }],   // Swing: in the Quant view (11-26c)
            [{ t: [P.v1, P.v2, P.v4, P.v8, P.v16, P.v32, P.trip, P.dot], n: ["1", "1/2", "1/4", "1/8", "1/16", "1/32", "Trip", "Dot"], cols: 4, span: 4, label: "Note values", multi: 1 }]],
    slice: [[{ d: P.spread }, { d: P.wstr }],
            [{ e: P.smode, n: ["Random", "Walk", "Weighted", "Position"], cols: 4, span: 4, label: "Order" }]],
    play: [[{ d: P.start }, { d: P.length }, { d: P.rev }, { d: P.loop }], []],
    pitch: [[{ d: P.pitch }, { d: P.penv }, { d: P.pdec }, { d: P.glide }],
            [{ e: P.engine, n: ["Tape", "Grain"], cols: 2, span: 2, label: "Engine" },
             { e: P.unsure, n: ["Play", "Skip"], cols: 2, span: 2, label: "Unsure notes" }]],   // 14l: red (unsure) slices in Key mode
    env: [[{ d: P.att }, { d: P.dec }, { d: P.gate }], [{ d: P.vol }, { d: P.pan }, { d: P.width }]],
    filter: [[{ d: P.cut }, { d: P.res }, { d: P.fenv }, { d: P.fdec }],
             [{ d: P.track }, { d: P.ftvar }, { e: P.ftype, n: ["LP", "HP", "BP"], cols: 3, span: 2, label: "Type" }]],
    repeat: [[{ d: P.rchance }, { d: P.rcount }, { d: P.rshape }, { d: P.rfade }],
             [{ d: P.rstep }, { e: P.rspace, n: ["1/32", "1/64", "1/32T"], cols: 3, span: 2, label: "Spacing" }]],
    grain: [[{ d: P.gsize }, { d: P.gdens }, { d: P.scan }, { d: P.gjit }], [{ d: P.gspread }]],
    detect: [[{ d: P.sens }, { d: P.minlen }, { e: P.method, n: ["Hits", "Notes"], cols: 2, span: 2, label: "Method" }],
             [{ note: "Changes re-slice this file. Random never changes slicing.", span: 4 }]]
};

// geometry (1x): tabs column, then 4 cells
var TABW = 51, GAP = 4, CELL = 40, CGAP = 3, HEAD = 14, ROWH = 56, STRIP = 15;
var cur = 0, depth = 100;
var B = [], R = [], M = [];
for (var i = 0; i < NP; i++) { B[i] = 0; }
for (i = 0; i < NK; i++) { R[i] = 0; M[i] = 0; }
for (var sk in SWITCH) B[SWITCH[sk]] = sk === "grain" ? 0 : 1;     // every section starts on, Grain off
var oldEngine = 0;                            // the engine sent fewer values than this patch expects (an older wanderer~)
var hot = [];          // clickable regions, rebuilt on every paint
var drag = null;

function clamp(x, lo, hi) { return x < lo ? lo : (x > hi ? hi : x); }
function norm(p, v) { var k = K[p]; return Math.pow(clamp((v - k[0]) / (k[1] - k[0]), 0, 1), 1 / k[2]); }
function denorm(p, n) { var k = K[p]; return k[0] + (k[1] - k[0]) * Math.pow(clamp(n, 0, 1), k[2]); }
function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
function fmt(p, v) {
    var u = K[p][5];
    if (u === "%") return Math.round(v) + " %";
    if (u === "+") return (v > 0 ? "+" : "") + Math.round(v);
    if (u === "+%") return (v > 0 ? "+" : "") + Math.round(v) + " %";
    if (u === "st") return (v > 0 && BIP[p] ? "+" : "") + (Math.abs(v) < 10 ? v.toFixed(1) : Math.round(v)) + " st";
    if (u === "ms") return v < 10 ? v.toFixed(1) + " ms" : Math.round(v) + " ms";
    if (u === "dB") return v.toFixed(1) + " dB";
    if (u === "Hz") return v >= 1000 ? (v / 1000).toFixed(v >= 10000 ? 1 : 2) + " kHz" : Math.round(v) + " Hz";
    if (u === "pan") return Math.abs(v) < 0.5 ? "C" : Math.round(Math.abs(v)) + (v < 0 ? " L" : " R");
    if (u === "int") return "" + Math.round(v);
    if (u === "int+") return (v > 0.5 ? "+" : "") + Math.round(v);
    return "" + v;
}
function text(s, x, y, size, c, a, align, w, font) {
    mgraphics.select_font_face(font || FONT);
    mgraphics.set_font_size(size);
    var m = mgraphics.text_measure(s);
    var tx = align === "c" ? x + (w - m[0]) / 2 : (align === "r" ? x + w - m[0] : x);
    col(c, a);
    mgraphics.move_to(tx, y);
    mgraphics.show_text(s);
}
// a section title (Carbon v2): bold 7.5, upper case, letter spacing 1.2 (as the panel views draw theirs)
function titleText(s, x, y) {
    mgraphics.select_font_face("Ableton Sans Bold"); mgraphics.set_font_size(7.5); col(TEXT);
    for (var i = 0; i < s.length; i++) { mgraphics.move_to(x, y); mgraphics.show_text(s.charAt(i)); x += mgraphics.text_measure(s.charAt(i))[0] + 1.2; }
    return x - 1.2;
}
function rrect(x, y, w, h, r) {
    mgraphics.rectangle_rounded(x, y, w, h, r, r);
}
function arc(cx, cy, r, a0, a1) {   // angles in degrees, 0 = up, clockwise
    var t0 = (a0 - 90) * Math.PI / 180, t1 = (a1 - 90) * Math.PI / 180;
    if (t1 < t0) { var t = t0; t0 = t1; t1 = t; }
    mgraphics.arc(cx, cy, r, t0, Math.max(t1, t0 + 0.01));
}

// ---------------------------------------------------------------------------------------------------- painting
function paint() {
    var sz = mgraphics.size, w = sz[0], h = sz[1];
    hot = [];
    col(BG); mgraphics.rectangle(0, 0, w, h); mgraphics.fill();
    // tabs: the selected one filled with the accent; the others outlined. A section switched off: its tab name is
    // quieter, and the selected tab is muted (the accent at 35 %) instead of filled, so on / off show there too
    var th = (h - 8 * 3) / 9;
    for (var i = 0; i < 9; i++) {
        var y = i * (th + 3), on = i === cur;
        var sw = SWITCH[TABS[i][0]], swon = sw === undefined ? true : B[sw] > 0.5;
        var muted = on && !swon && !oldEngine, filled = on && !muted;
        if (muted) { col(ACCENT, 0.35); rrect(0, y, TABW, th, 1); mgraphics.fill(); }
        else if (filled) { col(ACCENT); rrect(0, y, TABW, th, 1); mgraphics.fill(); }
        else { col(TRACK); mgraphics.set_line_width(1); rrect(0.5, y + 0.5, TABW - 1, th - 1, 1); mgraphics.stroke(); }
        text(TABS[i][1], 5, y + th / 2 + 2.8, 7.5, filled ? INK : (on ? TEXT : LABEL), swon || on ? 1 : 0.5, 0, 0, filled ? FONTB : FONT);
        hot.push({ x: 0, y: y, w: TABW, h: th, kind: "tab", i: i });
        if (sw !== undefined) {   // the section switch: a filled square = on, an outline = off
            var qs = 7, qx = TABW - 4 - qs, qy = y + (th - qs) / 2, qc = filled ? INK : (on ? TEXT : LABEL);
            if (oldEngine) { col(qc, 0.3); mgraphics.set_line_width(1); rrect(qx + 0.5, qy + 0.5, qs - 1, qs - 1, 1); mgraphics.stroke(); }
            else if (swon) { col(qc); rrect(qx, qy, qs, qs, 1); mgraphics.fill(); }
            else { col(qc, on ? 1 : 0.6); mgraphics.set_line_width(1); rrect(qx + 0.5, qy + 0.5, qs - 1, qs - 1, 1); mgraphics.stroke(); }
            if (!oldEngine) hot.push({ x: TABW - 16, y: y, w: 16, h: th, kind: "sw", p: sw });
        }
    }
    var x0 = TABW + GAP;
    col(DIVIDER); mgraphics.rectangle(x0, 0, 1, h); mgraphics.fill();
    // header: an accent bar, the tab's name; on the right whether its section is on
    var px = x0 + 1 + GAP, pw = w - px;      // the divider (1 px) with GAP on both sides
    col(ACCENT); mgraphics.rectangle(px, 0, 2, 10); mgraphics.fill();
    var tend = titleText(TABS[cur][1].toUpperCase(), px + 6, 8.5);
    // whose settings these are: the selected file's number and name (the on / off state keeps its room on the right)
    var tw0 = tend - px + 6, onw = SWITCH[TABS[cur][0]] !== undefined ? 64 : 0;
    text(fitText((selFile + 1) + " \u00b7 " + (selName || "empty slot"), 7, pw - tw0 - onw), px + tw0, 8.5, 7, LABEL);
    var cursw = SWITCH[TABS[cur][0]], curoff = cursw !== undefined && B[cursw] < 0.5;
    if (cursw !== undefined) text(curoff ? "off · bypassed" : "on", px, 8.5, 7.5, curoff ? LABEL : TEXT, 1, "r", pw, MONO);
    // the two rows
    // layout rules (Carbon): a row with fewer cells is centred on the four columns
    // rows take the height their contents need (dials 56, a line of buttons 25), 6 px apart; the block starts on the
    // shared top line (12-12b, user: knobs stay put when switching tabs, row 1 lines up with Groove / Shape)
    var rows = PAGES[TABS[cur][0]], FULL = 4 * CELL + 3 * CGAP, RG = 6;
    var rh = [rowHeight(rows[0] || []), rowHeight(rows[1] || [])];
    var blockH = rh[0] + (rh[1] ? RG + rh[1] : 0), top = HEAD + 1;   // row 1's label baseline on the shared line (device y 30)
    for (var r = 0; r < 2; r++) {
        var row = rows[r] || [], rw = -CGAP;
        for (var q = 0; q < row.length; q++) { var sp = row[q].span || 1; rw += sp * CELL + (sp - 1) * CGAP + CGAP; }
        var cx = px + Math.max(0, (FULL - rw) / 2), cy = top + (r ? rh[0] + RG : 0);
        for (var k = 0; k < row.length; k++) {
            var it = row[k], span = it.span || 1, cw = span * CELL + (span - 1) * CGAP;
            if (it.d !== undefined) drawDial(it.d, cx, cy);
            else if (it.t || it.e !== undefined) drawSwitches(it, cx, cy, cw);
            else if (it.note) drawNote(it.note, cx, cy, cw);
            cx += cw + CGAP;
        }
    }
    // action strip: Random <tab> + Depth
    var sy = h - STRIP;
    if (TABS[cur][0] !== "detect") {
        var bw = 2 * CELL + CGAP;
        col(TRACK); mgraphics.set_line_width(1); rrect(px + 0.5, sy + 0.5, bw - 1, STRIP - 1, 1); mgraphics.stroke();
        text("Random " + TABS[cur][1].toLowerCase(), px, sy + 10, 7.5, LABEL, 1, "c", bw);
        hot.push({ x: px, y: sy, w: bw, h: STRIP, kind: "rnd" });
        var dx = px + bw + CGAP, dw = 2 * CELL + CGAP;
        // depth: a small bar you drag sideways
        text("DEPTH", dx, sy + 9.8, 6.8, LABEL);
        var bx = dx + 26, bw2 = dw - 26;
        col(WELL); rrect(bx, sy + 3, bw2, 9, 1); mgraphics.fill();
        col(TRACK); mgraphics.set_line_width(1); rrect(bx + 0.5, sy + 3.5, bw2 - 1, 8, 1); mgraphics.stroke();
        col(ACCENT); rrect(bx + 1, sy + 4, Math.max(2, (bw2 - 2) * depth / 100), 7, 1); mgraphics.fill();
        var fw = (bw2 - 2) * depth / 100, inside = fw > bw2 * 0.55;   // the value on the filled part, or on the rest
        text(Math.round(depth) + " %", inside ? bx + 1 : bx + 1 + fw, sy + 10, 6.8, inside ? INK : TEXT, 1, "c", inside ? fw : bw2 - 2 - fw, MONO);
        hot.push({ x: bx, y: sy, w: bw2, h: STRIP, kind: "depth" });
    }
    // a switched-off section: its dials stay editable (set them up in advance) but are dimmed
    if (curoff) { col(BG, 0.62); mgraphics.rectangle(px - 2, HEAD, pw + 2, h - HEAD); mgraphics.fill(); }
}

function rowHeight(row) {
    var hgt = 0;
    for (var i = 0; i < row.length; i++) {
        var it = row[i];
        if (it.d !== undefined) hgt = Math.max(hgt, it.d < NK && !STEADY[it.d] ? 56 : 48);
        else if (it.t || it.e !== undefined) hgt = Math.max(hgt, 13 + Math.ceil(it.n.length / it.cols) * 15 - 3);
        else if (it.note) hgt = Math.max(hgt, 28);
    }
    return hgt;
}

// Carbon dial: label (upper case, label colour) at the top, the ring (track 2.8 px, accent value arc from the start or
// from 12 o'clock when bipolar, square ends), a pointer in text colour, the value in mono under it. Its per-hit range is
// a thin accent arc just outside; under the value, fixed / rnd / walk.
function drawDial(p, x, y) {
    // 12-13a: drawn like Live's own knob (Vertical), which every other knob in the device now is (measured in Live:
    // ring r 12.2, a thin 1.6 px line, a thick round-ended white pointer from the centre, the value 17.3 under the centre)
    var hasRange = p < NK && !STEADY[p];
    var cx = x + CELL / 2, cy = y + 25, r = 12.2;
    text(K[p][4].toUpperCase(), x - 4, y + 7, 6.8, LABEL, 1, "c", CELL + 8);
    var n = norm(p, B[p]), a = -135 + 270 * n, a0 = BIP[p] ? 0 : -135;
    mgraphics.set_line_cap("butt");
    mgraphics.set_line_width(1.6);
    col(TRACK); arc(cx, cy, r, -135, 135); mgraphics.stroke();
    if (hasRange && R[p] > 0.004) {        // the per-hit range: a thin outer arc around the value
        var rr = R[p] / 100 * 270;
        col(ACCENT, 0.6); mgraphics.set_line_width(1.2);
        arc(cx, cy, r + 2.8, Math.max(-135, a - rr), Math.min(135, a + rr)); mgraphics.stroke();
    } else if (hasRange) {                 // a faint guide: where the range ring lives
        col(TRACK, 0.45); mgraphics.set_line_width(0.8);
        arc(cx, cy, r + 2.8, -135, 135); mgraphics.stroke();
    }
    mgraphics.set_line_width(1.6);
    if (Math.abs(a - a0) > 0.5) { col(ACCENT); arc(cx, cy, r, a0, a); mgraphics.stroke(); }
    var t = (a - 90) * Math.PI / 180;
    mgraphics.set_line_width(1.8); mgraphics.set_line_cap("round");
    col(TEXT);
    mgraphics.move_to(cx + Math.cos(t) * r * 0.08, cy + Math.sin(t) * r * 0.08);
    mgraphics.line_to(cx + Math.cos(t) * r * 0.98, cy + Math.sin(t) * r * 0.98); mgraphics.stroke();
    mgraphics.set_line_cap("butt");
    text(fmt(p, B[p]), x - 4, cy + 17.3, 7.5, TEXT, 1, "c", CELL + 8, MONO);
    hot.push({ x: x, y: y + 10, w: CELL, h: 35, kind: "dial", p: p, cx: cx, cy: cy, r: r });
    if (hasRange) {
        var mtxt = R[p] > 0.004 ? "±" + Math.round(R[p]) + (M[p] === 2 ? " walk" : (M[p] === 1 ? " rnd" : " fixed")) : (M[p] === 2 ? "walk" : (M[p] === 1 ? "rnd" : "fixed"));
        text(mtxt, x - 4, y + 54, 6.5, LABEL, R[p] > 0.004 ? 1 : 0.55, "c", CELL + 8);
        hot.push({ x: x, y: y + 47, w: CELL, h: 9, kind: "mode", p: p });
    }
}

// Carbon buttons: off = 1 px track outline, label-coloured text; on = filled accent, text in the background colour
function drawSwitches(it, x, y, w) {
    text(it.label.toUpperCase(), x, y + 7, 6.8, LABEL, 1, "c", w);
    var n = it.n.length, cols = it.cols;
    var bw = (w - (cols - 1) * CGAP) / cols, bh = 12, by0 = y + 13;
    for (var i = 0; i < n; i++) {
        var bx = x + (i % cols) * (bw + CGAP), by = by0 + Math.floor(i / cols) * (bh + 3);
        var on = it.t ? B[it.t[i]] > 0.5 : Math.round(B[it.e]) === i;
        if (on) { col(ACCENT); rrect(bx, by, bw, bh, 1); mgraphics.fill(); }
        else { col(TRACK); mgraphics.set_line_width(1); rrect(bx + 0.5, by + 0.5, bw - 1, bh - 1, 1); mgraphics.stroke(); }
        text(it.n[i], bx, by + 8.6, 7.5, on ? INK : LABEL, 1, "c", bw, on ? FONTB : FONT);
        hot.push({ x: bx, y: by, w: bw, h: bh, kind: it.t ? "tog" : "enum", p: it.t ? it.t[i] : it.e, i: i });
    }
}

function drawNote(s, x, y, w) {
    text(s.split(". ")[0] + ".", x, y + 14, 7, LABEL);
    if (s.indexOf(". ") > 0) text(s.split(". ")[1], x, y + 25, 7, LABEL);
}

// ---------------------------------------------------------------------------------------------------- input
function hit(x, y) {
    for (var i = hot.length - 1; i >= 0; i--) {
        var h = hot[i];
        if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return h;
    }
    return null;
}

function onclick(x, y, but, cmd, shift) {
    var h = hit(x, y);
    drag = null;
    if (!h) return;
    if (h.kind === "tab") { cur = h.i; outlet(0, "tab", cur); mgraphics.redraw(); return; }
    if (h.kind === "sw") { var sv = B[h.p] > 0.5 ? 0 : 1; B[h.p] = sv; outlet(0, "set", h.p, "b", sv); mgraphics.redraw(); return; }
    if (h.kind === "rnd") { outlet(0, "rndtab", 1); return; }
    if (h.kind === "depth") { drag = { kind: "depth", x0: x, v0: depth, bx: h.x, bw: h.w }; setDepthAt(x, h); return; }
    if (h.kind === "tog") { var nv = B[h.p] > 0.5 ? 0 : 1; B[h.p] = nv; outlet(0, "set", h.p, "b", nv); mgraphics.redraw(); return; }
    if (h.kind === "enum") { B[h.p] = h.i; outlet(0, "set", h.p, "b", h.i); mgraphics.redraw(); return; }
    if (h.kind === "mode") { var m = (M[h.p] + 1) % 3; M[h.p] = m; outlet(0, "set", h.p, "m", m); mgraphics.redraw(); return; }
    if (h.kind === "dial") {
        var dx = x - h.cx, dy = y - h.cy, dist = Math.sqrt(dx * dx + dy * dy);
        var ring = h.p < NK && !STEADY[h.p] && dist > h.r + 0.5;
        drag = { kind: ring ? "range" : "value", p: h.p, y0: y, n0: norm(h.p, B[h.p]), r0: R[h.p] };
    }
}

function setDepthAt(x, h) {
    depth = clamp((x - h.x) / h.w * 100, 0, 100);
    outlet(0, "tabdepth", Math.round(depth));
    mgraphics.redraw();
}

function ondrag(x, y, but, cmd, shift) {
    if (!drag) return;
    if (!but) { drag = null; return; }
    if (drag.kind === "depth") { setDepthAt(x, { x: drag.bx, w: drag.bw }); return; }
    var k = shift ? 0.0015 : 0.008, d = (drag.y0 - y) * k;
    if (drag.kind === "value") {
        var v = denorm(drag.p, clamp(drag.n0 + d, 0, 1));
        if (K[drag.p][5] === "int" || K[drag.p][5] === "int+") v = Math.round(v);
        B[drag.p] = v;
        outlet(0, "set", drag.p, "b", v);
    } else {
        var r = clamp(drag.r0 + d * 100, 0, 100);
        R[drag.p] = r;
        if (r > 0.4 && M[drag.p] === 0) { M[drag.p] = 1; outlet(0, "set", drag.p, "m", 1); }
        outlet(0, "set", drag.p, "r", r);
    }
    mgraphics.redraw();
}

function ondblclick(x, y) {
    var h = hit(x, y);
    if (h && h.kind === "dial") { B[h.p] = K[h.p][3]; outlet(0, "set", h.p, "b", B[h.p]); mgraphics.redraw(); }
}

// ---------------------------------------------------------------------------------------------------- messages
function tab(i, d) { cur = clamp(Math.round(i), 0, 8); if (d !== undefined) depth = d; mgraphics.redraw(); }
function pb() {
    var a = arrayfromargs(arguments);
    for (var i = 0; i < a.length && i < NP; i++) B[i] = a[i];
    if (a.length < NP) {
        if (!oldEngine) post("wanderer: the engine (wanderer~) sent " + a.length + " settings, this patch expects " + NP + ": it is older than the patch. Quit Live completely and load the whole new Wanderer folder.\n");
        oldEngine = 1;
        for (var sk in SWITCH) B[SWITCH[sk]] = sk === "grain" ? 0 : 1;   // the old engine knows no switches: show them as defaults
    } else oldEngine = 0;
    mgraphics.redraw();
}
function pr() { var a = arrayfromargs(arguments); for (var i = 0; i < a.length && i < NK; i++) R[i] = a[i]; mgraphics.redraw(); }
function pm() { var a = arrayfromargs(arguments); for (var i = 0; i < a.length && i < NK; i++) M[i] = a[i]; mgraphics.redraw(); }
function pv(p, b, r, m) { p = Math.round(p); if (p < 0 || p >= NP) return; B[p] = b; if (p < NK) { R[p] = r; M[p] = m; } mgraphics.redraw(); }
// the selected file (for the header): the waveform's message names it
var selFile = 0, selName = "";
function wave(f, st, fr, gen, n, wtd) {
    var a = arrayfromargs(arguments);
    selFile = Math.round(f); selName = a.length > 6 ? a.slice(6).join(" ") : "";
    mgraphics.redraw();
}
function measure(s, size, font) { mgraphics.select_font_face(font || FONT); mgraphics.set_font_size(size); return mgraphics.text_measure(s)[0]; }
function fitText(s, size, maxw) {
    if (maxw <= 8) return "";
    if (measure(s, size) <= maxw) return s;
    var lo = 0, hi = s.length;
    while (lo < hi) { var mid = Math.floor((lo + hi + 1) / 2); if (measure(s.slice(0, mid) + "\u2026", size) <= maxw) lo = mid; else hi = mid - 1; }
    return s.slice(0, lo) + "\u2026";
}
function anything() { }
function bang() { mgraphics.redraw(); }
