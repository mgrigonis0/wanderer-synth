// wanderer.knob.js — one Carbon knob (jsui, Max 8 / ES5), the RULEBOOK's knob standard (13b): this view sits in the
// front layer and ignores clicks; a live.dial with every colour transparent lies exactly over it and takes the mouse
// (its ring and number), double-click and automation. Live draws its controls above a front jsui, so the dial is on
// top but invisible; this view draws what you see, on the dial's ring:
//   a 30 px wide box = Vertical: ring r 12.2, centred, 0.75 under the top, the value 17.3 under the centre
//   a 50 px wide box = Large:    ring r 17.25, 7 px in from the left, 2.25 under the top, the value 25.5 under
// The box is left transparent (it may reach over a panel's divider line).
// Messages: "cfg <lo> <hi> <unit>" (unit: int | pct | db | st), "v <value>".

inlets = 1;
outlets = 0;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var MONO = "Menlo";
var ACCENT = [0.584, 0.518, 0.824];      // #9584d2
var TRACK = [0.294, 0.298, 0.306];       // #4b4c4e
var TEXT = [0.937, 0.933, 0.937];        // #efeeef
var lo = 0, hi = 100, unit = "pct", val = 0, have = false;

function col(c) { mgraphics.set_source_rgba(c[0], c[1], c[2], 1); }
function arc(cx, cy, r, a0, a1) { mgraphics.arc(cx, cy, r, (a0 - 90) * Math.PI / 180, (a1 - 90) * Math.PI / 180); }
function fmt(v) {
    if (unit === "db") return (v <= lo + 0.001 ? "-inf" : v.toFixed(1)) + " dB";
    if (unit === "st") { var s = Math.round(v); return (s > 0 ? "+" : "") + s + " st"; }
    if (unit === "pct") return Math.round(v) + " %";
    return "" + Math.round(v);
}

function paint() {
    var s = mgraphics.size, big = s[0] > 40;
    var r = big ? 17.25 : 12.2, lw = big ? 3.4 : 2.8;
    var cx = big ? 7 + 17.25 + 0.75 : s[0] / 2, cy = big ? 2.25 + 18 : 0.75 + 12.8;
    var n = Math.max(0, Math.min(1, (val - lo) / (hi - lo))), a = -135 + 270 * n;
    var a0 = (lo < 0 && Math.abs(lo + hi) < 0.001) ? 0 : -135;   // a range around 0 grows from 12 o'clock (THEME.md)
    mgraphics.set_line_cap("butt");
    mgraphics.set_line_width(lw);
    col(TRACK); arc(cx, cy, r, -135, 135); mgraphics.stroke();
    if (Math.abs(a - a0) > 0.5) { col(ACCENT); arc(cx, cy, r, Math.min(a0, a), Math.max(a0, a)); mgraphics.stroke(); }
    var t = (a - 90) * Math.PI / 180;
    mgraphics.set_line_width(1.5); col(TEXT);
    mgraphics.move_to(cx + Math.cos(t) * r * 0.25, cy + Math.sin(t) * r * 0.25);
    mgraphics.line_to(cx + Math.cos(t) * r * 0.95, cy + Math.sin(t) * r * 0.95); mgraphics.stroke();
    mgraphics.select_font_face(MONO); mgraphics.set_font_size(7.5);
    var txt = fmt(val), w = mgraphics.text_measure(txt)[0];
    col(TEXT); mgraphics.move_to(cx - w / 2, cy + (big ? 25.5 : 17.3)); mgraphics.show_text(txt);
}

function cfg(l, h, u) { lo = l; hi = h; unit = "" + u; if (!have) val = lo < 0 && hi > 0 ? 0 : lo; mgraphics.redraw(); }
function v(x) { val = x; have = true; mgraphics.redraw(); }
