// wanderer.rsel.js — the Random slot panel (jsui, Max 8 / ES5): which of the 16 file slots Random All, Sound and Rhythm
// change. Laid out like the Files panel (two columns of eight). Filled = Random changes it, outlined = left alone;
// slots without a file are dimmer (they keep their setting for a file dropped in later).
// in:  "rsel <16 on flags> <16 loaded flags>"
// out 0: "rsel <slot>" (toggle)       out 1: colours for the fold tab (filled while any slot is left out)

inlets = 1;
outlets = 2;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var FONT = "Ableton Sans Medium";
var BG = [0.11, 0.114, 0.125];
var BLUE = [0.416, 0.659, 0.941], INK = [0.078, 0.078, 0.078], BTN = [0.165, 0.169, 0.184];
var HEAD = 14;
var on = [], loaded = [], tinted = -1;
for (var i = 0; i < 16; i++) { on[i] = 1; loaded[i] = 0; }

function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
function text(s, x, y, size, c, a, w) {
    mgraphics.select_font_face(FONT);
    mgraphics.set_font_size(size);
    var m = mgraphics.text_measure(s);
    col(c, a);
    mgraphics.move_to(w ? x + (w - m[0]) / 2 : x, y);
    mgraphics.show_text(s);
}
function cell(i) {
    // files 1-8 down the left column, 9-16 down the right: the same order as the SOURCE list
    var s = mgraphics.size, gx = 3, gy = 3, cw = (s[0] - gx) / 2, ch = (s[1] - HEAD - 2 - 7 * gy) / 8;
    return { x: Math.floor(i / 8) * (cw + gx), y: HEAD + 2 + (i % 8) * (ch + gy), w: cw, h: ch };
}

function paint() {
    var s = mgraphics.size;
    col(BG); mgraphics.rectangle(0, 0, s[0], s[1]); mgraphics.fill();
    text("SLOTS", 0, 10, 9.5, BLUE);
    col(BLUE, 0.55); mgraphics.rectangle_rounded(0, HEAD - 3, s[0], 2, 1, 1); mgraphics.fill();
    for (var i = 0; i < 16; i++) {
        var c = cell(i), has = loaded[i], fg;
        mgraphics.set_line_width(1.2);
        if (on[i]) {
            col(BLUE, has ? 1 : 0.28); mgraphics.rectangle_rounded(c.x, c.y, c.w, c.h, 2.5, 2.5); mgraphics.fill();
            fg = has ? INK : [0.43, 0.55, 0.69];
        } else {
            col(BTN); mgraphics.rectangle_rounded(c.x, c.y, c.w, c.h, 2.5, 2.5); mgraphics.fill();
            col(BLUE, has ? 1 : 0.4); mgraphics.rectangle_rounded(c.x + 0.6, c.y + 0.6, c.w - 1.2, c.h - 1.2, 2.5, 2.5); mgraphics.stroke();
            fg = has ? [0.6, 0.6, 0.63] : [0.33, 0.34, 0.36];
        }
        text("" + (i + 1), c.x, c.y + c.h / 2 + 3, 8, fg, 1, c.w);
    }
}

function tint() {
    var any = 0;
    for (var i = 0; i < 16; i++) if (!on[i]) any = 1;
    if (any === tinted) return;
    tinted = any;
    // the tab shows its "on" colours while folded: filled blue when Random is selective, plain otherwise
    if (any) { outlet(1, "activebgoncolor", BLUE[0], BLUE[1], BLUE[2], 1); outlet(1, "activetextoncolor", INK[0], INK[1], INK[2], 1); }
    else { outlet(1, "activebgoncolor", BTN[0], BTN[1], BTN[2], 1); outlet(1, "activetextoncolor", BLUE[0], BLUE[1], BLUE[2], 1); }
}

function onclick(x, y) {
    for (var i = 0; i < 16; i++) {
        var c = cell(i);
        if (x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h) {
            on[i] = on[i] ? 0 : 1;   // at once; the engine's answer confirms it
            outlet(0, "rsel", i);
            tint();
            mgraphics.redraw();
            return;
        }
    }
}

function rsel() {
    var a = arrayfromargs(arguments);
    for (var i = 0; i < 16; i++) {
        if (i < a.length) on[i] = a[i] ? 1 : 0;
        if (i + 16 < a.length) loaded[i] = a[i + 16] ? 1 : 0;
    }
    tint();
    mgraphics.redraw();
}
function anything() { }
function bang() { mgraphics.redraw(); }
