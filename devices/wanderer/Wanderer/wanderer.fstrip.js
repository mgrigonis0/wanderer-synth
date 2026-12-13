// wanderer.fstrip.js — draws the selected file's Free / Lock / Mute / Solo buttons under the waveform (13e; jsui,
// Max 8 / ES5). Transparent, non-parameter live.text buttons lie over it and take the clicks (Live draws its controls
// above a front jsui, as with the knobs). Why: as parameters (12-12c) the device set them itself whenever the file
// changed, and Live then counted the set as changed; as visible non-parameters Live never showed them lit.
// Messages: "cells <x> <w> x 4" (the four buttons, this view's coordinates), "state <lock> <mute> <solo>".

inlets = 1;
outlets = 0;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var FONT = "Ableton Sans Medium";
var ACCENT = [0.584, 0.518, 0.824];      // #9584d2
var TRACK = [0.294, 0.298, 0.306];       // #4b4c4e
var LABEL = [0.718, 0.718, 0.722];       // #b7b7b8
var BG = [0.098, 0.094, 0.102];          // #19181a
var NAMES = ["Free", "Lock", "Mute", "Solo"];
var cellx = [], cellw = [], lit = [true, false, false, false];

function col(c) { mgraphics.set_source_rgba(c[0], c[1], c[2], 1); }
function paint() {
    var h = mgraphics.size[1];
    mgraphics.select_font_face(FONT); mgraphics.set_font_size(7.5);
    for (var i = 0; i < cellx.length; i++) {
        var x = cellx[i], w = cellw[i];
        if (lit[i]) { col(ACCENT); mgraphics.rectangle_rounded(x, 0, w, h, 1, 1); mgraphics.fill(); }
        else { col(TRACK); mgraphics.set_line_width(1); mgraphics.rectangle_rounded(x + 0.5, 0.5, w - 1, h - 1, 1, 1); mgraphics.stroke(); }
        var tw = mgraphics.text_measure(NAMES[i])[0];
        col(lit[i] ? BG : LABEL); mgraphics.move_to(x + (w - tw) / 2, h / 2 + 2.7); mgraphics.show_text(NAMES[i]);
    }
}
function cells() {
    var a = arrayfromargs(arguments);
    cellx = []; cellw = [];
    for (var i = 0; i + 1 < a.length; i += 2) { cellx.push(a[i]); cellw.push(a[i + 1]); }
    mgraphics.redraw();
}
function state(lk, mu, so) { lit = [!lk, !!lk, !!mu, !!so]; mgraphics.redraw(); }
