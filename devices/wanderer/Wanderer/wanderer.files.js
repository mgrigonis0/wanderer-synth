// wanderer.files.js — the 16 file slots in the SOURCE panel (jsui, Max 8 / ES5): number + name, two columns.
// Click: select (a missing file asks where it went). Filled = loaded, outlined = empty, alert red = missing, dim =
// loading / slicing; the selected one is outlined in white. Left edge mark: accent = locked, white = soloed, grey = muted.
// Silent files (muted, or not soloed while another is) are dimmed. A slot glows (accent) briefly when it plays. The title "FILES" is drawn by the patch (header()).
// in:  "files <16 states>", "fnames <16 names>", "flocks <16>", "fmutes <16>", "fsolos <16>", "sel <f>", "hit <f> <slice>"
// out: "select <f>"

inlets = 1;
outlets = 1;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var FONT = "Ableton Sans Medium", MONO = "Menlo";
// theme "Carbon v2" (Rshaper THEME.md): greys carry the layout; the accent (Wanderer violet) only marks what is set or
// moves. The same values in every wanderer.*.js view and in tools/build_device.py.
var ACCENT = [0.584, 0.518, 0.824];
var BG = [0.122, 0.122, 0.125], INK = [0.098, 0.094, 0.102], TRACK = [0.294, 0.298, 0.306], DIVIDER = [0.18, 0.18, 0.188];
var TEXT = [0.937, 0.933, 0.937], LABEL = [0.718, 0.718, 0.722], DIM = [0.369, 0.373, 0.376], SECOND = [0.804, 0.804, 0.812];
var CELLC = [0.165, 0.165, 0.173];      // a filled cell (loaded file, stored slot)
var ALERT = [0.91, 0.502, 0.431];
var HEAD = 0;   // title drawn by the patch
var st = [], lk = [], mu = [], so = [], glow = [], nm = [], sel = 0;
for (var i = 0; i < 16; i++) { st[i] = 0; lk[i] = 0; mu[i] = 0; so[i] = 0; glow[i] = 0; nm[i] = ""; }
function anySolo() { for (var i = 0; i < 16; i++) if (so[i]) return true; return false; }
var glowTask = new Task(glowTick, this);
glowTask.interval = 50;

function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
function text(s, x, y, size, c, a, w, font) {
    mgraphics.select_font_face(font || FONT);
    mgraphics.set_font_size(size);
    var m = mgraphics.text_measure(s);
    col(c, a);
    mgraphics.move_to(w ? x + (w - m[0]) / 2 : x, y);
    mgraphics.show_text(s);
}
function measure(t, size) { mgraphics.select_font_face(FONT); mgraphics.set_font_size(size); return mgraphics.text_measure(t)[0]; }
// t cut with "…" so it is at most maxw wide
function fit(t, size, maxw) {
    if (measure(t, size) <= maxw) return t;
    var lo = 0, hi = t.length;
    while (lo < hi) { var mid = Math.floor((lo + hi + 1) / 2); if (measure(t.slice(0, mid) + "\u2026", size) <= maxw) lo = mid; else hi = mid - 1; }
    return t.slice(0, lo).replace(/\s+$/, "") + "\u2026";
}
// files 1-8 in the left column, 9-16 in the right (reads like a list)
function cell(i) {
    var s = mgraphics.size, gx = 3, gy = 2, cw = (s[0] - gx) / 2, ch = (s[1] - HEAD - 7 * gy) / 8;
    return { x: Math.floor(i / 8) * (cw + gx), y: HEAD + (i % 8) * (ch + gy), w: cw, h: ch };
}

function paint() {
    var s = mgraphics.size;
    col(BG); mgraphics.rectangle(0, 0, s[0], s[1]); mgraphics.fill();
    var solo = anySolo();
    for (var i = 0; i < 16; i++) {
        var c = cell(i), state = st[i], fg, silent = mu[i] || (solo && !so[i]);
        mgraphics.set_line_width(1);
        if (state === 2) { col(ALERT); mgraphics.rectangle_rounded(c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 1, 1); mgraphics.stroke(); fg = ALERT; }
        else if (state === 1 || state >= 3) {
            col(CELLC, state === 1 && !silent ? 1 : 0.55); mgraphics.rectangle_rounded(c.x, c.y, c.w, c.h, 1, 1); mgraphics.fill();
            if (glow[i] > 0) { col(ACCENT, 0.4 * glow[i]); mgraphics.rectangle_rounded(c.x, c.y, c.w, c.h, 1, 1); mgraphics.fill(); }
            fg = silent ? LABEL : TEXT;
        } else {
            col(DIVIDER); mgraphics.rectangle_rounded(c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 1, 1); mgraphics.stroke();
            fg = DIM;
        }
        if (i === sel) { col(TEXT); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 1, 1); mgraphics.stroke(); }
        var ty = c.y + c.h / 2 + 2.6, nx = c.x + 13;
        text("" + (i + 1), c.x + 2, ty, 6.5, fg, state === 0 ? 1 : 0.6, 9, MONO);
        var label = state === 0 ? "" : nm[i];
        if (label) text(fit(label, 6.8, c.w - (nx - c.x) - 3), nx, ty, 6.8, fg, state >= 3 || silent ? 0.6 : 1);
        if (so[i] || lk[i] || mu[i]) { col(so[i] ? TEXT : (lk[i] ? ACCENT : TRACK)); mgraphics.rectangle(c.x, c.y, 2, c.h); mgraphics.fill(); }
    }
}

function onclick(x, y) {
    for (var i = 0; i < 16; i++) {
        var c = cell(i);
        if (x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h) { sel = i; outlet(0, "select", i); mgraphics.redraw(); return; }
    }
}

function glowTick() {
    var any = false;
    for (var i = 0; i < 16; i++) if (glow[i] > 0) { glow[i] = Math.max(0, glow[i] - 0.25); any = true; }
    if (!any) glowTask.cancel();
    mgraphics.redraw();
}

function files() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) st[i] = Math.round(a[i]); mgraphics.redraw(); }
function flocks() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) lk[i] = a[i] ? 1 : 0; mgraphics.redraw(); }
// names: drop the folder and the extension ("-" = no file)
function fnames() {
    var a = arrayfromargs(arguments);
    for (var i = 0; i < 16 && i < a.length; i++) {
        var t = "" + a[i];
        if (t === "-") { nm[i] = ""; continue; }
        t = t.replace(/^.*[\/:]/, "").replace(/\.(wav|aif|aiff|flac|mp3|ogg|m4a)$/i, "");
        nm[i] = t;
    }
    mgraphics.redraw();
}
function fsolos() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) so[i] = a[i] ? 1 : 0; mgraphics.redraw(); }
function fmutes() { var a = arrayfromargs(arguments); for (var i = 0; i < 16 && i < a.length; i++) mu[i] = a[i] ? 1 : 0; mgraphics.redraw(); }
function hit(f) { f = Math.round(f); if (f >= 0 && f < 16) { glow[f] = 1; if (!glowTask.running) glowTask.repeat(); } }
function anything() { if (messagename === "sel") { sel = Math.round(arguments[0]); mgraphics.redraw(); } }
function bang() { mgraphics.redraw(); }
