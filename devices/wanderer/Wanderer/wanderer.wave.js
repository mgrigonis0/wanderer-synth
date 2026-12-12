// wanderer.wave.js — the selected file: name, waveform, slices; or (Mix) all 16 files as faders (jsui, Max 8 / ES5).
// Wave: click a slice: on / off. In Weighted order, drag up / down inside a slice: its weight.
// Mix: drag a fader: that file's Volume; drag a stereo cell up / down: its Stereo; M / S: its Mute / Solo; click a
// number: select it. The fader, Stereo cell and M are invisible Live controls laid over this drawing (11-18a:
// "mxv<f>", "mxw<f>", "mxm<f>", Live parameters "<n> Vol / Stereo / Mute": automatable, and a click shows their
// automation). This view only shows them in Mix and keeps them in step with the engine ("set": no output). Solo and
// the numbers stay here. Long names are cut with "…" before the values on the right.
// in:  "wave <f> <state> <frames> <gen> <ns> <weighted> <name>", "wstarts ...", "wen ...", "ww ...",
//      "wpeaks <max min ...>", "hit <f> <slice>", "status <f> <text>",
//      "files <16 states>", "fmutes <16>", "fsolos <16>", "mixvol <16 dB>", "mixwid <16 %>"
// out: "slicetoggle <i>", "sliceweight <i> <w>", "select <f>", "fvol <f> <dB>", "fstereo <f> <%>",
//      "mmute <f> <0|1>", "msolo <f> <0|1>"

inlets = 1;
outlets = 1;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

// theme "Carbon v2" (Rshaper THEME.md): greys carry the layout; the accent (Wanderer violet) only marks what is set or
// moves (the waveform, faders, On buttons, a slice as it plays). The same values in every wanderer.*.js view.
var FONT = "Ableton Sans Medium", FONTB = "Ableton Sans Bold", MONO = "Menlo";
var ACCENT = [0.584, 0.518, 0.824];
var BG = [0.122, 0.122, 0.125], WBG = [0.063, 0.059, 0.067], GRID = [0.11, 0.11, 0.114];
var INK = [0.098, 0.094, 0.102], TRACK = [0.294, 0.298, 0.306], DIVIDER = [0.18, 0.18, 0.188];
var TEXT = [0.937, 0.933, 0.937], LABEL = [0.718, 0.718, 0.722], DIM = [0.369, 0.373, 0.376], SECOND = [0.804, 0.804, 0.812];
var CELLC = [0.165, 0.165, 0.173];      // a loaded file's number cell
// Carbon v2 displays: a filled shape is a vertical gradient in the tint (accent 45 % into label), 55 % -> 8 %,
// with a 0.9 px edge line in the tint at 90 %. No large light-grey fills.
var TINT = [0.45 * ACCENT[0] + 0.55 * LABEL[0], 0.45 * ACCENT[1] + 0.55 * LABEL[1], 0.45 * ACCENT[2] + 0.55 * LABEL[2]];
var HEAD = 14;
var STATES = ["empty", "", "file not found: click its slot to find it", "loading", "slicing"];

var file = 0, state = 0, frames = 0, ns = 0, weighted = 0, name = "", statusText = "";
var starts = [], en = [], wts = [], peaks = [];
var notes = [], keyOn = 0;           // Key mode: per slice note * 4 + state (0 none, 1 unsure, 2 sure); Key menu set
var NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
var ALERT = [0.91, 0.502, 0.431];
var flash = -1, flashT = 0, hover = -1;
var drag = null;
// Mix
var view = 0;                       // 0 = Wave, 1 = Mix, 2 = Quant (this view only; not saved)
var fol = [], swg = [], drf = [], qm = 100, qto = 2, qdm = 100;   // Feel view: every file's own Quant, Swing, Drift (%); master Quant, Quant to, Drift
for (var q2 = 0; q2 < 16; q2++) { fol[q2] = 100; swg[q2] = 0; drf[q2] = 0; }
var qdrag = null;
var fst = [], fmu = [], fso = [], vol = [], wid = [], act = [];
for (var q = 0; q < 16; q++) { fst[q] = 0; fmu[q] = 0; fso[q] = 0; vol[q] = 0; wid[q] = 100; act[q] = 0; }
var mdrag = null, wdrag = null;
var fadeTask = new Task(fadeTick, this);
fadeTask.interval = 40;

// the invisible controls over the Mix view: Live parameters for Volume / Stereo / Mute ("mxv/mxw/mxm<f>") and plain
// buttons for the numbers, Solo and the Wave tab ("mxn/mxs<f>", "mxt", which send "mixclick ..." back here). In Mix
// this jsui ignores clicks so they fall through to them (Live draws a jsui above Live controls whatever the order).
var OVK = ["v", "w", "m", "n", "s"];
function ovl(k, f) { return this.patcher ? this.patcher.getnamed("mx" + k + f) : null; }
function showOverlays(on) {
    var shown = 0;
    for (var f = 0; f < 16; f++) for (var k = 0; k < OVK.length; k++) { var o = ovl(OVK[k], f); if (o) { o.hidden = on ? 0 : 1; shown++; } }
    var tabsOv = ["mxt", "mxu"];   // the Wave and Quant tabs, clicked from Mix
    for (var j = 0; j < tabsOv.length; j++) { var t = this.patcher ? this.patcher.getnamed(tabsOv[j]) : null; if (t) { t.hidden = on ? 0 : 1; shown++; } }
    try { this.box.ignoreclick = on ? 1 : 0; } catch (e) { post("wanderer: Mix view could not pass clicks on: " + e + "\n"); }
    if (on) post("wanderer: Mix controls " + shown + " / 82\n");
}
// a click on one of the Mix view's buttons
function mixclick(part, f) {
    if (part === "wave") { view = 0; showOverlays(false); mgraphics.redraw(); return; }
    if (part === "quant") { view = 2; showOverlays(false); mgraphics.redraw(); return; }
    if (f === undefined || f < 0 || f > 15) return;
    if (part === "num") { outlet(0, "select", f); return; }
    if (part === "s" && fst[f] !== 0) { fso[f] = fso[f] ? 0 : 1; outlet(0, "msolo", f, fso[f]); mgraphics.redraw(); }
}
// Writing a parameter from the device counts in Live as touching it and switches its automation off, so a control
// is written only when its file's value changed elsewhere (the Env page's Vol, Init, a loaded set): never for a change
// the parameters made themselves (the engine wraps those in "pecho 1 / 0"; 11-18c compared values instead, but while
// automation is drawn or ramps an echo arrives after the next value and was written back), never for files whose
// value did not change in this message, and not when the control already holds it.
var OVTOL = { v: 0.05, w: 0.5, m: 0.5 };
var echo = 0;
function pecho(v) { echo = v ? 1 : 0; }
function syncOverlays(k, arr, changed) {
    if (echo) return;
    for (var f = 0; f < 16; f++) {
        if (!changed[f]) continue;
        var o = ovl(k, f);
        if (!o) continue;
        var cur = o.getvalueof();
        if (cur instanceof Array) cur = cur[0];
        if (typeof cur !== "number" || Math.abs(cur - arr[f]) > OVTOL[k]) o.message("set", arr[f]);
    }
}
function diff(old, a, isNum) {
    var c = [];
    for (var i = 0; i < 16; i++) c.push(i < a.length && (isNum ? Math.abs(a[i] - old[i]) > 1e-6 : ((a[i] ? 1 : 0) !== old[i])));
    return c;
}
var synced = false;   // the first values after load go to every control
function changedAll(c) { if (!synced) { for (var i = 0; i < 16; i++) c[i] = true; } return c; }
function loadbang() { showOverlays(view === 1); }

function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
// the tint as a vertical gradient from y0 to y1; stops = [[offset, opacity], ...] (opacity scaled by k)
function tintGrad(y0, y1, stops, k) {
    var g = mgraphics.pattern_create_linear(0, y0, 0, y1);
    for (var i = 0; i < stops.length; i++) g.add_color_stop_rgba(stops[i][0], TINT[0], TINT[1], TINT[2], stops[i][1] * (k === undefined ? 1 : k));
    mgraphics.set_source(g);
}
function text(s, x, y, size, c, a, align, w, font) {
    mgraphics.select_font_face(font || FONT);
    mgraphics.set_font_size(size);
    var m = mgraphics.text_measure(s);
    var tx = align === "r" ? x + w - m[0] : (align === "c" ? x + (w - m[0]) / 2 : x);
    col(c, a);
    mgraphics.move_to(tx, y);
    mgraphics.show_text(s);
}
function measure(s, size, font) { mgraphics.select_font_face(font || FONT); mgraphics.set_font_size(size); return mgraphics.text_measure(s)[0]; }
// s cut with "…" so it is at most maxw wide
function fit(s, size, maxw, font) {
    if (measure(s, size, font) <= maxw) return s;
    var lo = 0, hi = s.length;
    while (lo < hi) { var mid = Math.floor((lo + hi + 1) / 2); if (measure(s.slice(0, mid) + "\u2026", size, font) <= maxw) lo = mid; else hi = mid - 1; }
    return s.slice(0, lo).replace(/\s+$/, "") + "\u2026";
}
function area() { var s = mgraphics.size; return { x: 0, y: HEAD + 2, w: s[0], h: s[1] - HEAD - 2 }; }
function sx(a, fr) { return a.x + fr / Math.max(1, frames) * a.w; }

// the Wave / Mix / Quant switch at the right of the header
var NTABS = 3;
function tabs() { var s = mgraphics.size, tw = 25; return { x: s[0] - NTABS * tw - (NTABS - 1) * 2, y: 0, w: tw, h: 11 }; }
function drawTabs() {
    var t = tabs(), lab = ["Wave", "Mix", "Feel"];
    for (var k = 0; k < NTABS; k++) {
        var x = t.x + k * (t.w + 2), on = view === k;
        if (on) { col(ACCENT); mgraphics.rectangle_rounded(x, t.y, t.w, t.h, 1, 1); mgraphics.fill(); }
        else { col(TRACK); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, t.y + 0.5, t.w - 1, t.h - 1, 1, 1); mgraphics.stroke(); }
        text(lab[k], x, t.y + 8.2, 6.6, on ? INK : LABEL, 1, "c", t.w, on ? FONTB : FONT);
    }
}
// Carbon section title: an accent bar (2 x 10) before the text; no rule under it
// a section title (Carbon v2): bold 7.5, upper case, letter spacing 1.2 (as the panel views draw theirs)
function titleText(s, x, y) {
    mgraphics.select_font_face("Ableton Sans Bold"); mgraphics.set_font_size(7.5); col(TEXT);
    for (var i = 0; i < s.length; i++) { mgraphics.move_to(x, y); mgraphics.show_text(s.charAt(i)); x += mgraphics.text_measure(s.charAt(i))[0] + 1.2; }
    return x - 1.2;
}
function titleBar() { col(ACCENT); mgraphics.rectangle(0, 0, 2, 10); mgraphics.fill(); }
function dbText(v) { return (v > 0 ? "+" : "") + v.toFixed(1) + " dB"; }

function paint() {
    var s = mgraphics.size, a = area();
    col(BG); mgraphics.rectangle(0, 0, s[0], s[1]); mgraphics.fill();
    drawTabs();
    var t = tabs();
    if (view === 2) { paintQuant(a, t); return; }
    if (view === 1) {
        titleBar();
        titleText("MIX", 6, 8.5);
        var right = fst[file] ? dbText(vol[file]) + " \u00b7 " + Math.round(wid[file]) + " %" : "", rw = right ? measure(right, 7.5, MONO) + 8 : 0;
        if (right) text(right, 0, 8.5, 7.5, TEXT, 1, "r", t.x - 6, MONO);
        text(fit((file + 1) + "  " + (fst[file] ? name : "empty slot"), 7.5, t.x - 6 - rw - 30), 30, 8.5, 7.5, LABEL);
        paintMix(a);
        return;
    }
    // header: number + name, then what the slot is doing
    var info = state === 1 ? ns + " slices" + (statusText && statusText.indexOf("slices") < 0 ? "  ·  " + statusText : "") : (STATES[state] || statusText);
    if (state === 1 && (rgS > 0.0005 || rgE < 0.9995 || rdrag)) {
        var rr = rdrag ? rdrag : { s: rgS, e: rgE };
        info = (rdrag ? "" : ns + " slices \u00b7 ") + mtime(rr.s) + "\u2013" + mtime(rr.e);
    }
    if (state === 0) info = "drop a file on the strip at the left";
    if (state === 1 && keyOn && hover >= 0 && hover < notes.length) {    // Key mode: the pointed slice's note
        var hn = noteName(notes[hover]);
        info += "  \u00b7  slice " + (hover + 1) + ": " + (hn || "no pitch");
    }
    var room = t.x - 6, iw = Math.min(measure(info, 7), room * 0.6);   // the name keeps at least 40 %
    text(fit(info, 7, iw + 0.5), 0, 8.5, 7, LABEL, 1, "r", room);
    titleBar();
    text(fit((file + 1) + "  " + (name || "empty slot"), 7.5, room - iw - 14, FONTB), 6, 8.5, 7.5, TEXT, 1, 0, 0, FONTB);
    // waveform: a display well, grid lines at the quarters and the middle
    col(WBG); mgraphics.rectangle_rounded(a.x, a.y, a.w, a.h, 1, 1); mgraphics.fill();
    var mid = a.y + a.h / 2;
    col(GRID); mgraphics.rectangle(a.x, mid, a.w, 0.6); mgraphics.fill();
    for (var gq = 1; gq < 4; gq++) { mgraphics.rectangle(a.x + a.w * gq / 4, a.y, 0.6, a.h); mgraphics.fill(); }
    if (state !== 1 || peaks.length < 4) return;
    var np = peaks.length / 2, half = a.h / 2 - 3;
    mgraphics.move_to(a.x, mid - peaks[0] * half);
    for (var i = 1; i < np; i++) mgraphics.line_to(a.x + i / (np - 1) * a.w, mid - Math.max(peaks[i * 2], 0.004) * half);
    for (i = np - 1; i >= 0; i--) mgraphics.line_to(a.x + i / (np - 1) * a.w, mid - Math.min(peaks[i * 2 + 1], -0.004) * half);
    mgraphics.close_path();
    // a waveform is mirrored, so is its gradient: 55 % at the peaks (top and bottom) fading to 8 % at the middle
    tintGrad(a.y + 3, a.y + a.h - 3, [[0, 0.55], [0.5, 0.08], [1, 0.55]]); mgraphics.fill_preserve();
    col(TINT, 0.9); mgraphics.set_line_width(0.9); mgraphics.stroke();
    // slices: off = darkened, hovered / just played = lit, weights at the bottom in Weighted order
    for (i = 0; i < ns; i++) {
        var x0 = sx(a, starts[i]), x1 = i + 1 < ns ? sx(a, starts[i + 1]) : a.x + rgE * a.w;
        if (!en[i]) { col(WBG, 0.72); mgraphics.rectangle(x0, a.y, x1 - x0, a.h); mgraphics.fill(); }
        if (i === hover) { col(TEXT, 0.07); mgraphics.rectangle(x0, a.y, x1 - x0, a.h); mgraphics.fill(); }
        if (i === flash && flashT > 0) { col(ACCENT, 0.3 * flashT); mgraphics.rectangle(x0, a.y, x1 - x0, a.h); mgraphics.fill(); }
        if (i > 0) { col(SECOND, 0.35); mgraphics.rectangle(x0, a.y, 0.6, a.h); mgraphics.fill(); }
        if (weighted) { var wh = Math.max(1.5, wts[i] * 22); col(TINT, 0.75); mgraphics.rectangle(x0 + 1.5, a.y + a.h - wh - 1.5, Math.max(1, x1 - x0 - 3), wh); mgraphics.fill(); }
        if (keyOn && i < notes.length) noteLabel(notes[i], en[i], x0, x1, a);
    }
    drawRange(a);
}
// the range: what lies outside is dimmed (never sliced or played); two markers with a handle at top and bottom
function rangeX(a) {
    var s0 = rdrag ? rdrag.s : rgS, e0 = rdrag ? rdrag.e : rgE;
    return { xs: a.x + s0 * a.w, xe: a.x + e0 * a.w };
}
function drawRange(a) {
    var r = rangeX(a);
    col(WBG, 0.72);
    if (r.xs > a.x + 0.5) { mgraphics.rectangle(a.x, a.y, r.xs - a.x, a.h); mgraphics.fill(); }
    if (r.xe < a.x + a.w - 0.5) { mgraphics.rectangle(r.xe, a.y, a.x + a.w - r.xe, a.h); mgraphics.fill(); }
    col(ACCENT);
    mgraphics.rectangle(r.xs, a.y, 1, a.h); mgraphics.fill();
    mgraphics.rectangle(r.xe - 1, a.y, 1, a.h); mgraphics.fill();
    mgraphics.rectangle(r.xs, a.y, 5, 8); mgraphics.fill(); mgraphics.rectangle(r.xs, a.y + a.h - 8, 5, 8); mgraphics.fill();
    mgraphics.rectangle(r.xe - 5, a.y, 5, 8); mgraphics.fill(); mgraphics.rectangle(r.xe - 5, a.y + a.h - 8, 5, 8); mgraphics.fill();
}
function markerAt(x, y) {
    var a = area();
    if (view !== 0 || state !== 1 || y < a.y) return null;
    var r = rangeX(a);
    if (Math.abs(x - r.xs) <= MARK_HIT || (x >= r.xs && x <= r.xs + 5 && (y <= a.y + 8 || y >= a.y + a.h - 8))) return "s";
    if (Math.abs(x - r.xe) <= MARK_HIT || (x <= r.xe && x >= r.xe - 5 && (y <= a.y + 8 || y >= a.y + a.h - 8))) return "e";
    return null;
}
function mtime(f) { var t = f * frames / Math.max(1, rgSR), m = Math.floor(t / 60), sec = t - m * 60; return m + ":" + (sec < 10 ? "0" : "") + sec.toFixed(1); }
function wregion(s0, l0, e0, sr0) { rgS = s0; rgL = l0; rgE = e0; if (sr0) rgSR = sr0; if (!rdrag) mgraphics.redraw(); }
// Key mode: a 2 px bar along the top of every slice (drawn however narrow it is) and the note at its top left where it
// fits. White = one clear note, alert red (label with "?") = unsure (chord, mix; the strongest note heard), nothing = no
// pitch. Grey on a switched-off slice (grey means off everywhere). The header names the pointed slice's note.
function noteName(v) {
    var st = ((v % 4) + 4) % 4;
    if (st === 0) return "";
    var m = (v - st) / 4;
    return NOTE_NAMES[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1) + (st === 1 ? "?" : "");
}
function noteLabel(v, on, x0, x1, a) {
    var st = ((v % 4) + 4) % 4;
    if (st === 0) return;
    var c = on ? (st === 2 ? TEXT : ALERT) : DIM, al = on ? 1 : 0.8;
    col(c, al); mgraphics.rectangle(x0 + 0.8, a.y + 0.5, Math.max(1, x1 - x0 - 1.6), 2); mgraphics.fill();
    var nm = noteName(v);
    if (measure(nm, 7.5) > x1 - x0 - 3) return;
    text(nm, x0 + 2, a.y + 10, 7.5, c, al);
}

// ---------------------------------------------------------------------------------------------------- Mix
function mixGeom(a) {
    var gap = 2, sw = (a.w - 15 * gap) / 16;
    return { gap: gap, sw: sw, numY: a.y, numH: 10, fy: a.y + 13, fh: a.h - 13 - 40, wY: a.y + a.h - 38, mY: a.y + a.h - 25, sY: a.y + a.h - 12, bh: 11 };
}
function volN(v) { return (v + 36) / 42; }
function anySolo() { for (var i = 0; i < 16; i++) if (fso[i]) return true; return false; }
function audible(f) { return fst[f] === 1 && !fmu[f] && (!anySolo() || fso[f]); }

function paintMix(a) {
    var m = mixGeom(a);
    for (var f = 0; f < 16; f++) {
        var x = a.x + f * (m.sw + m.gap), loaded = fst[f] === 1, on = audible(f);
        // number
        if (loaded) { col(CELLC); mgraphics.rectangle_rounded(x, m.numY, m.sw, m.numH, 1, 1); mgraphics.fill(); }
        else { col(DIVIDER); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, m.numY + 0.5, m.sw - 1, m.numH - 1, 1, 1); mgraphics.stroke(); }
        if (f === file) { col(TEXT); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, m.numY + 0.5, m.sw - 1, m.numH - 1, 1, 1); mgraphics.stroke(); }
        text("" + (f + 1), x, m.numY + 7.5, 6.8, loaded ? (on ? TEXT : LABEL) : DIM, loaded && !on ? 0.6 : 1, "c", m.sw, MONO);
        // fader: the file's Volume; a faint line at 0 dB; the light line inside shows what it plays
        col(WBG); mgraphics.rectangle_rounded(x, m.fy, m.sw, m.fh, 1, 1); mgraphics.fill();
        col(TRACK); mgraphics.rectangle(x, m.fy + m.fh * (1 - volN(0)), m.sw, 0.6); mgraphics.fill();
        if (fst[f] !== 0) {
            var lv = m.fy + m.fh * (1 - volN(vol[f]));
            tintGrad(lv, m.fy + m.fh, [[0, 0.55], [1, 0.08]], on ? 1 : 0.4);
            mgraphics.rectangle(x + 1.5, lv, m.sw - 3, m.fy + m.fh - lv); mgraphics.fill();
            col(on ? TEXT : LABEL, on ? 1 : 0.5); mgraphics.rectangle(x + 1, lv - 0.75, m.sw - 2, 1.5); mgraphics.fill();
            if (on && act[f] > 0.02) {
                var mh = (m.fy + m.fh - lv) * act[f];
                col(TEXT, 0.85); mgraphics.rectangle(x + m.sw / 2 - 0.5, m.fy + m.fh - mh, 1, mh); mgraphics.fill();
            }
        }
        // Stereo: the bar's width is the file's stereo image (a line = mono, half = 100 %, full = 200 %);
        // faint ticks mark 100 %
        col(WBG); mgraphics.rectangle_rounded(x, m.wY, m.sw, m.bh, 1, 1); mgraphics.fill();
        col(TRACK);
        mgraphics.rectangle(x + m.sw / 4 + 0.4, m.wY + 2, 0.5, m.bh - 4); mgraphics.fill();
        mgraphics.rectangle(x + 3 * m.sw / 4 - 0.9, m.wY + 2, 0.5, m.bh - 4); mgraphics.fill();
        if (fst[f] !== 0) {
            var half = Math.max(0.6, (m.sw / 2 - 1.5) * wid[f] / 200), plain = Math.round(wid[f]) === 100;
            col(ACCENT, on ? (plain ? 0.6 : 0.95) : 0.25);
            mgraphics.rectangle_rounded(x + m.sw / 2 - half, m.wY + 2.5, half * 2, m.bh - 5, 1, 1); mgraphics.fill();
        }
        // M and S
        // Carbon buttons: off = a track outline, label text; on = filled accent
        var bs = [["M", m.mY, fmu[f]], ["S", m.sY, fso[f]]];
        for (var k = 0; k < 2; k++) {
            var b = bs[k];
            if (b[2]) { col(ACCENT); mgraphics.rectangle_rounded(x, b[1], m.sw, m.bh, 1, 1); mgraphics.fill(); }
            else { col(loaded ? TRACK : DIVIDER); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, b[1] + 0.5, m.sw - 1, m.bh - 1, 1, 1); mgraphics.stroke(); }
            text(b[0], x, b[1] + 8, 7, b[2] ? INK : (loaded ? LABEL : DIM), 1, "c", m.sw, b[2] ? FONTB : FONT);
        }
    }
}

function mixAt(x, y) {
    var a = area(), m = mixGeom(a);
    if (y < a.y || x < a.x) return null;
    var f = Math.floor((x - a.x) / (m.sw + m.gap));
    if (f < 0 || f > 15) return null;
    var part = y < m.numY + m.numH ? "num" : (y >= m.sY ? "s" : (y >= m.mY ? "m" : (y >= m.wY ? (y < m.wY + m.bh ? "w" : null) : (y >= m.fy && y <= m.fy + m.fh ? "fader" : null))));
    return part ? { f: f, part: part, m: m } : null;
}
function faderTo(f, y, m) {
    var n = 1 - (y - m.fy) / m.fh;
    n = n < 0 ? 0 : (n > 1 ? 1 : n);
    var v = Math.round((n * 42 - 36) * 2) / 2;
    if (v !== vol[f]) { vol[f] = v; outlet(0, "fvol", f, v); mgraphics.redraw(); }
}

function stereoTo(f, y) {
    var v = Math.round((wdrag.w0 + (wdrag.y0 - y) * 1.5) / 5) * 5;
    v = v < 0 ? 0 : (v > 200 ? 200 : v);
    if (v !== wid[f]) { wid[f] = v; outlet(0, "fstereo", f, v); mgraphics.redraw(); }
}

// ---------------------------------------------------------------------------------------------------- Quant
// Two rows of 16 sliders on the Mix view's columns: Quant (the file's own tightness; 100 = always on the grid, lower =
// hits drift early / late; the master Quant in Groove only loosens drifting files further) and Swing (the file's
// offbeat 16ths later; moved here from the Clock page). Each row has a reset (Quant 100, Swing 0).
// This view takes its own clicks (no overlays).
var QTO = ["1/4", "1/8", "1/16", "1/32"];
// 12-12c: three equal rows (Quant, Swing, Drift: each locked hit wanders a little from pass to pass)
var QROWS = [{ k: "quant", lab: "QUANT", hint: "100 = on the grid; Master loosens the rest", ry: 30, rh: 23, def: 100 },
             { k: "swing", lab: "SWING", hint: "offbeat 16ths later", ry: 64, rh: 23, def: 0 },
             { k: "drift", lab: "DRIFT", hint: "locked hits wander each pass", ry: 98, rh: 23, def: 0 }];
var QMSG = { quant: "fquant", swing: "fswing", drift: "fdrift" };
function qvals(r) { return r.k === "quant" ? fol : (r.k === "swing" ? swg : drf); }
function paintQuant(a, t) {
    var s = mgraphics.size, m = mixGeom(a);
    titleBar();
    var qx = titleText("FEEL", 6, 8.5) + 8;
    text("master " + Math.round(qm) + " % \u00b7 drift " + Math.round(qdm) + " %", qx, 8.5, 7, LABEL);
    for (var f = 0; f < 16; f++) {   // the numbers, as in Mix
        var x = a.x + f * (m.sw + m.gap), loaded = fst[f] !== 0;
        if (loaded) { col(CELLC); mgraphics.rectangle_rounded(x, m.numY, m.sw, m.numH, 1, 1); mgraphics.fill(); }
        else { col(DIVIDER); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, m.numY + 0.5, m.sw - 1, m.numH - 1, 1, 1); mgraphics.stroke(); }
        if (f === file) { col(TEXT); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, m.numY + 0.5, m.sw - 1, m.numH - 1, 1, 1); mgraphics.stroke(); }
        text("" + (f + 1), x, m.numY + 7.5, 6.8, loaded ? TEXT : DIM, 1, "c", m.sw, MONO);
    }
    for (var i = 0; i < QROWS.length; i++) {
        var r = QROWS[i], vals = qvals(r), rb = qreset(r, s);
        text(r.lab, 0, r.ry + 5.5, 6.3, LABEL, 1, 0, 0, FONTB);
        text(r.hint, measure(r.lab, 6.3, FONTB) + 5, r.ry + 5.5, 6, DIM);
        col(TRACK); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(rb.x + 0.5, rb.y + 0.5, rb.w - 1, rb.h - 1, 1, 1); mgraphics.stroke();
        text("reset", rb.x, rb.y + 6.3, 5.8, LABEL, 1, "c", rb.w);
        var fy = r.ry + 9, fh = r.rh;
        for (var f2 = 0; f2 < 16; f2++) {
            var x2 = a.x + f2 * (m.sw + m.gap), L = fst[f2] !== 0;
            col(WBG); mgraphics.rectangle_rounded(x2, fy, m.sw, fh, 1, 1); mgraphics.fill();
            if (!L) continue;
            var v = vals[f2], lv = fy + fh * (1 - v / 100);
            if (v > 0) { tintGrad(lv, fy + fh, [[0, 0.55], [1, 0.08]]); mgraphics.rectangle(x2 + 1.5, lv, m.sw - 3, fy + fh - lv); mgraphics.fill(); }
            col(TEXT); mgraphics.rectangle(x2 + 1, lv - 0.75, m.sw - 2, 1.5); mgraphics.fill();
            var ty = lv < fy + fh - 10 ? fy + fh - 2.5 : lv - 2.5;   // under a high handle, above a low one
            text("" + Math.round(v), x2, ty, 5.8, TEXT, 1, "c", m.sw, MONO);
        }
    }
}
function qreset(r, s) { return { x: s[0] - 26, y: r.ry - 1, w: 26, h: 8.5 }; }
function quantAt(x, y) {
    var a = area(), m = mixGeom(a), s = mgraphics.size;
    for (var i = 0; i < QROWS.length; i++) {
        var r = QROWS[i], rb = qreset(r, s);
        if (x >= rb.x && y >= rb.y && y <= rb.y + rb.h) return { part: "reset", r: r };
        if (y >= r.ry + 9 - 2 && y <= r.ry + 9 + r.rh + 2) {
            var f = Math.floor((x - a.x) / (m.sw + m.gap));
            if (f >= 0 && f < 16) return { part: "slider", r: r, f: f };
        }
    }
    if (y >= m.numY && y < m.numY + m.numH) {
        var f2 = Math.floor((x - a.x) / (m.sw + m.gap));
        if (f2 >= 0 && f2 < 16) return { part: "num", f: f2 };
    }
    return null;
}
function quantTo(r, f, y) {
    var n = 1 - (y - (r.ry + 9)) / r.rh;
    n = n < 0 ? 0 : (n > 1 ? 1 : n);
    var v = Math.round(n * 100), vals = qvals(r);
    if (v !== vals[f]) { vals[f] = v; outlet(0, QMSG[r.k], f, v); mgraphics.redraw(); }
}
function qmaster(q, to, d) { qm = q; qto = to; if (d !== undefined) qdm = d; if (view === 2) mgraphics.redraw(); }
function qdrift() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) drf[i] = a[i]; if (view === 2) mgraphics.redraw(); }
function qfile() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) fol[i] = a[i]; if (view === 2) mgraphics.redraw(); }
function qswing() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) swg[i] = a[i]; if (view === 2) mgraphics.redraw(); }

// the slicing range (12-12d): start, the length set, where the last slice ends (fractions), the sample rate
var rgS = 0, rgL = 1, rgE = 1, rgSR = 44100, rdrag = null;
var MARK_HIT = 4;                     // px either side of a marker that grab it
function sliceAt(x) {
    var a = area();
    if (state !== 1 || ns < 1) return -1;
    var fr = (x - a.x) / a.w * frames, k = 0;
    if (fr < rgS * frames || fr > rgE * frames) return -1;   // outside the range: no slice there
    while (k + 1 < ns && starts[k + 1] <= fr) k++;
    return k;
}

function onclick(x, y) {
    var a = area(), t = tabs();
    if (y <= t.y + t.h + 1 && x >= t.x) {
        var nv = Math.max(0, Math.min(NTABS - 1, Math.floor((x - t.x) / (t.w + 2))));
        if (nv !== view) { view = nv; showOverlays(view === 1); }
        mdrag = null; wdrag = null; drag = null; qdrag = null; mgraphics.redraw(); return;
    }
    if (view === 2) {
        var qh = quantAt(x, y);
        if (!qh) return;
        if (qh.part === "num") { outlet(0, "select", qh.f); return; }
        if (qh.part === "reset") { outlet(0, "qreset", qh.r.k); return; }
        if (fst[qh.f] === 0) return;
        qdrag = qh;
        if (qh.f !== file) outlet(0, "select", qh.f);
        quantTo(qh.r, qh.f, y);
        return;
    }
    if (view === 1) {
        var h = mixAt(x, y);
        if (!h) return;
        if (h.part === "num") { outlet(0, "select", h.f); return; }
        if (fst[h.f] === 0) return;
        if (h.part === "m") { fmu[h.f] = fmu[h.f] ? 0 : 1; outlet(0, "mmute", h.f, fmu[h.f]); mgraphics.redraw(); return; }
        if (h.part === "s") { fso[h.f] = fso[h.f] ? 0 : 1; outlet(0, "msolo", h.f, fso[h.f]); mgraphics.redraw(); return; }
        if (h.part === "w") { wdrag = { f: h.f, y0: y, w0: wid[h.f] }; if (h.f !== file) outlet(0, "select", h.f); return; }
        mdrag = { f: h.f, m: h.m };
        if (h.f !== file) outlet(0, "select", h.f);
        faderTo(h.f, y, h.m);
        return;
    }
    if (y < a.y) return;
    var mk = markerAt(x, y);
    if (mk) { rdrag = { which: mk, x0: x, s: rgS, e: rgE, s0: rgS, e0: rgE, moved: false }; return; }
    var k = sliceAt(x);
    if (k < 0) return;
    drag = { k: k, y0: y, moved: false, w0: wts[k] || 0.5 };
}
function ondrag(x, y, but) {
    if (view === 2) {
        if (qdrag && but) quantTo(qdrag.r, qdrag.f, y);
        if (!but) qdrag = null;
        return;
    }
    if (view === 1) {
        if (mdrag && but) faderTo(mdrag.f, y, mdrag.m);
        if (wdrag && but) stereoTo(wdrag.f, y);
        if (!but) { mdrag = null; wdrag = null; }
        return;
    }
    if (rdrag) {   // the range: the start moves the whole window (its length kept), the end sets the length
        var ar = area(), d = (x - rdrag.x0) / ar.w, len = rdrag.e0 - rdrag.s0;
        if (Math.abs(x - rdrag.x0) > 1) rdrag.moved = true;
        if (rdrag.which === "s") { rdrag.s = Math.max(0, Math.min(1 - len, rdrag.s0 + d)); rdrag.e = rdrag.s + len; }
        else { rdrag.e = Math.max(rdrag.s0 + Math.max(0.002, 2 / ar.w), Math.min(1, rdrag.e0 + d)); }
        if (!but) {
            if (rdrag.moved) { rgS = rdrag.s; rgE = rdrag.e; outlet(0, "region", rdrag.s, rdrag.e - rdrag.s); }
            rdrag = null;
        }
        mgraphics.redraw();
        return;
    }
    if (!drag) return;
    if (but) {
        if (weighted && Math.abs(y - drag.y0) > 2) {
            drag.moved = true;
            var a = area(), w = 1 - (y - a.y) / a.h;
            w = w < 0 ? 0 : (w > 1 ? 1 : w);
            wts[drag.k] = w;
            outlet(0, "sliceweight", drag.k, w);
            mgraphics.redraw();
        }
        return;
    }
    if (!drag.moved) { en[drag.k] = en[drag.k] ? 0 : 1; outlet(0, "slicetoggle", drag.k); mgraphics.redraw(); }
    drag = null;
}
function ondblclick(x, y) {
    if (view === 2) {
        var qh = quantAt(x, y);
        if (qh && qh.part === "slider" && fst[qh.f] !== 0) { qvals(qh.r)[qh.f] = qh.r.def; outlet(0, QMSG[qh.r.k], qh.f, qh.r.def); mgraphics.redraw(); }
        return;
    }
    if (view === 0 && markerAt(x, y)) { rdrag = null; outlet(0, "region"); return; }   // a marker: back to the default range
    if (view !== 1) return;
    var h = mixAt(x, y);
    if (h && h.part === "fader" && fst[h.f] !== 0) { vol[h.f] = 0; outlet(0, "fvol", h.f, 0); mgraphics.redraw(); }
    if (h && h.part === "w" && fst[h.f] !== 0) { wid[h.f] = 100; outlet(0, "fstereo", h.f, 100); mgraphics.redraw(); }
}
function onidle(x, y) { if (view !== 0) return; var k = y > HEAD ? sliceAt(x) : -1; if (k !== hover) { hover = k; mgraphics.redraw(); } }
function onidleout() { if (hover !== -1) { hover = -1; mgraphics.redraw(); } }

function fadeTick() {
    var busy = false;
    flashT -= 0.2;
    if (flashT <= 0) flashT = 0; else busy = true;
    for (var i = 0; i < 16; i++) if (act[i] > 0) { act[i] = act[i] < 0.03 ? 0 : act[i] * 0.72; busy = true; }
    if (!busy) fadeTask.cancel();
    mgraphics.redraw();
}

// ---------------------------------------------------------------------------------------------------- messages
function wave(f, st, fr, gen, n, wtd) {
    var a = arrayfromargs(arguments);
    file = Math.round(f); state = Math.round(st); frames = fr; ns = Math.round(n); weighted = wtd ? 1 : 0;
    name = a.length > 6 ? a.slice(6).join(" ") : "";
    if (state !== 1) { starts = []; en = []; wts = []; peaks = []; }
    mgraphics.redraw();
}
function wstarts() { starts = arrayfromargs(arguments); mgraphics.redraw(); }
function wen() { en = arrayfromargs(arguments); mgraphics.redraw(); }
function ww() { wts = arrayfromargs(arguments); mgraphics.redraw(); }
function wpeaks() { peaks = arrayfromargs(arguments); mgraphics.redraw(); }
function wnotes() { notes = arrayfromargs(arguments); mgraphics.redraw(); }
function key(k) { var on = Math.round(k) > 0 ? 1 : 0; if (on !== keyOn) { keyOn = on; mgraphics.redraw(); } }
function hit(f, k) {
    f = Math.round(f);
    if (f >= 0 && f < 16) act[f] = 1;
    if (f === file) { flash = Math.round(k); flashT = 1; }
    if (!fadeTask.running) fadeTask.repeat();
}
function setArr(dst, a, isNum) { for (var i = 0; i < 16 && i < a.length; i++) dst[i] = isNum ? a[i] : (a[i] ? 1 : 0); if (view === 1) mgraphics.redraw(); }
function files() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) fst[i] = Math.round(a[i]); if (view >= 1) mgraphics.redraw(); }
function fmutes() { var a = arrayfromargs(arguments), c = changedAll(diff(fmu, a, false)); setArr(fmu, a, false); syncOverlays("m", fmu, c); }
function fsolos() { setArr(fso, arrayfromargs(arguments), false); }
function mixvol() { var a = arrayfromargs(arguments), c = changedAll(diff(vol, a, true)); setArr(vol, a, true); syncOverlays("v", vol, c); }
function mixwid() { var a = arrayfromargs(arguments), c = changedAll(diff(wid, a, true)); setArr(wid, a, true); syncOverlays("w", wid, c); synced = true; }
function status(f) { var a = arrayfromargs(arguments); if (Math.round(f) === file) { statusText = a.slice(1).join(" "); mgraphics.redraw(); } }
function anything() { }
function bang() { mgraphics.redraw(); }
