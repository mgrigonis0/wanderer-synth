// wanderer.gr.js — the gain reduction of Comp and Limit together as a small bar growing from the right (jsui, Max 8 / ES5).
// in: "meter <gr dB> <level L> <level R> <tempo>"

inlets = 1;
outlets = 0;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var gr = 0, shown = -1;

function paint() {
    var s = mgraphics.size, w = s[0], h = 2.5;   // the box is 8 px tall (Live drew a tinier jsui as a big black box); the bar is its top 2.5 px
    mgraphics.set_source_rgba(0.063, 0.059, 0.067, 1);          // Carbon: a display well ...
    mgraphics.rectangle_rounded(0, 0, w, h, 1, 1); mgraphics.fill();
    var f = Math.min(1, gr / 12);
    if (f > 0.005) {
        mgraphics.set_source_rgba(0.584, 0.518, 0.824, 1);      // ... the reduction in the accent (it moves)
        mgraphics.rectangle_rounded(w - w * f, 0, w * f, h, 1, 1); mgraphics.fill();
    }
}

function meter(g) {
    gr = g > 0 ? g : 0;
    var q = Math.round(gr * 4);
    if (q !== shown) { shown = q; mgraphics.redraw(); }
}
function anything() { }
