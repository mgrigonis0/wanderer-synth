// wanderer.memory.js — the 8 memory slots (jsui, Max 8 / ES5). Click: recall that slot (and make it the one
// Store and Clear act on). Filled = stored, outlined = empty, outlined in white = selected.
// in: "slots <8 used flags> <current>"     out: "slot <i>"
// A click never touches the automatable "Slot" parameter: when it did (11-06a), Live sent the parameter's earlier
// value back and the selection jumped to an older slot, so Store wrote into the wrong one.

inlets = 1;
outlets = 1;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var FONT = "Menlo";
// theme "Carbon v2" (Rshaper THEME.md): greys carry the layout; the accent (Wanderer violet) only marks what is set or
// moves. The same values in every wanderer.*.js view and in tools/build_device.py.
var ACCENT = [0.584, 0.518, 0.824];
var BG = [0.122, 0.122, 0.125], INK = [0.098, 0.094, 0.102], TRACK = [0.294, 0.298, 0.306], DIVIDER = [0.18, 0.18, 0.188];
var TEXT = [0.937, 0.933, 0.937], LABEL = [0.718, 0.718, 0.722], DIM = [0.369, 0.373, 0.376], SECOND = [0.804, 0.804, 0.812];
var CELLC = [0.165, 0.165, 0.173];      // a filled cell (loaded file, stored slot)
var HEAD = 0;   // the title "MEMORY" is drawn by the patch now (it covered the Slot menu when drawn here)
var used = [0, 0, 0, 0, 0, 0, 0, 0], cur = 0;

function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
function cell(i) {
    var s = mgraphics.size, g = 3, cw = (s[0] - g) / 2, ch = (s[1] - HEAD - 2 - 3 * g) / 4;
    return { x: (i % 2) * (cw + g), y: HEAD + 2 + Math.floor(i / 2) * (ch + g), w: cw, h: ch };
}

function paint() {
    var s = mgraphics.size;
    col(BG); mgraphics.rectangle(0, 0, s[0], s[1]); mgraphics.fill();
    mgraphics.select_font_face(FONT);
    for (var i = 0; i < 8; i++) {
        var c = cell(i);
        mgraphics.set_line_width(1);
        if (used[i]) { col(CELLC); mgraphics.rectangle_rounded(c.x, c.y, c.w, c.h, 1, 1); mgraphics.fill(); }
        else { col(DIVIDER); mgraphics.rectangle_rounded(c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 1, 1); mgraphics.stroke(); }
        if (i === cur) { col(TEXT); mgraphics.rectangle_rounded(c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 1, 1); mgraphics.stroke(); }
        mgraphics.set_font_size(7.5);
        var t = "" + (i + 1), m = mgraphics.text_measure(t);
        col(used[i] ? TEXT : DIM);
        mgraphics.move_to(c.x + (c.w - m[0]) / 2, c.y + c.h / 2 + 2.6); mgraphics.show_text(t);
    }
}

function onclick(x, y) {
    for (var i = 0; i < 8; i++) {
        var c = cell(i);
        if (x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h) { cur = i; outlet(0, "slot", i); mgraphics.redraw(); return; }
    }
}

function slots() {
    var a = arrayfromargs(arguments);
    for (var i = 0; i < 8 && i < a.length; i++) used[i] = a[i] ? 1 : 0;
    if (a.length > 8) cur = Math.round(a[8]);
    mgraphics.redraw();
}
function anything() { }
function bang() { mgraphics.redraw(); }
