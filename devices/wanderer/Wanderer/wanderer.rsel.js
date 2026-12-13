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

var FONT = "Ableton Sans Bold", MONO = "Menlo";
// theme "Carbon v2" (Rshaper THEME.md): greys carry the layout; the accent (Wanderer violet) only marks what is set or
// moves. The same values in every wanderer.*.js view and in tools/build_device.py.
var ACCENT = [0.584, 0.518, 0.824];
var BG = [0.122, 0.122, 0.125], INK = [0.098, 0.094, 0.102], TRACK = [0.294, 0.298, 0.306], DIVIDER = [0.18, 0.18, 0.188];
var TEXT = [0.937, 0.933, 0.937], LABEL = [0.718, 0.718, 0.722], DIM = [0.369, 0.373, 0.376], SECOND = [0.804, 0.804, 0.812];
var CELLC = [0.165, 0.165, 0.173];      // a filled cell (loaded file, stored slot)
var HEAD = 14;
var on = [], loaded = [], tinted = -1;
for (var i = 0; i < 16; i++) { on[i] = 1; loaded[i] = 0; }

function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
// a section title (Carbon v2): bold 7.5, upper case, letter spacing 1.2 (as the panel views draw theirs)
function titleText(s, x, y) {
    mgraphics.select_font_face("Ableton Sans Bold"); mgraphics.set_font_size(7.5); col(TEXT);
    for (var i = 0; i < s.length; i++) { mgraphics.move_to(x, y); mgraphics.show_text(s.charAt(i)); x += mgraphics.text_measure(s.charAt(i))[0] + 1.2; }
    return x - 1.2;
}
function text(s, x, y, size, c, a, w, font) {
    mgraphics.select_font_face(font || FONT);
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
    col(ACCENT); mgraphics.rectangle(0, 0, 2, 10); mgraphics.fill();      // Carbon title on the shared line: bar 8..18, baseline 16.5
    titleText("RND", 6, 8.5);   // 13f (user): was SLOTS; it picks which files Random may change
    for (var i = 0; i < 16; i++) {
        var c = cell(i), has = loaded[i], fg;
        mgraphics.set_line_width(1);
        if (on[i]) {   // Carbon On button: filled accent
            col(ACCENT, has ? 1 : 0.3); mgraphics.rectangle_rounded(c.x, c.y, c.w, c.h, 1, 1); mgraphics.fill();
            fg = has ? INK : LABEL;
        } else {       // off: a track outline
            col(has ? TRACK : DIVIDER); mgraphics.rectangle_rounded(c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 1, 1); mgraphics.stroke();
            fg = has ? LABEL : DIM;
        }
        text("" + (i + 1), c.x, c.y + c.h / 2 + 2.7, 7.5, fg, 1, c.w, MONO);
    }
}

function tint() {
    var any = 0;
    for (var i = 0; i < 16; i++) if (!on[i]) any = 1;
    if (any === tinted) return;
    tinted = any;
    // the tab shows its "on" colours while folded: filled accent when Random is selective, plain otherwise
    var bgc = any ? ACCENT : BG, tc = any ? INK : LABEL;
    outlet(1, "activebgoncolor", bgc[0], bgc[1], bgc[2], 1); outlet(1, "bgoncolor", bgc[0], bgc[1], bgc[2], 1);
    outlet(1, "activetextoncolor", tc[0], tc[1], tc[2], 1);   // (live.text has no "textoncolor": 13e, Max window error)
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
