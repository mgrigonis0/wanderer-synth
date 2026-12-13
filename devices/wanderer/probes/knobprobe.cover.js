// knobprobe.cover.js: a Carbon knob drawn OVER a Live live.dial (knob probe, 13a). The dial underneath takes the mouse
// (this view ignores clicks); this view hides the dial's own drawing. Value in as "v <value>"; the arguments set the
// look from its width: a 50 px box covers a Large dial, a 30 px box a Vertical one. Range 0..100.
inlets = 1; outlets = 0;
mgraphics.init(); mgraphics.relative_coords = 0; mgraphics.autofill = 0;
var lo = 0, hi = 100;
var val = 30;
var PANEL = [0.122, 0.122, 0.125], TRACK = [0.294, 0.298, 0.306], ACCENT = [0.584, 0.518, 0.824], TEXT = [0.937, 0.933, 0.937];
function col(c) { mgraphics.set_source_rgba(c[0], c[1], c[2], 1); }
function arc(cx, cy, r, a0, a1) { mgraphics.arc(cx, cy, r, (a0 - 90) * Math.PI / 180, (a1 - 90) * Math.PI / 180); }
function paint() {
    var s = mgraphics.size, big = s[0] > 40;
    col(PANEL); mgraphics.rectangle(0, 0, s[0], s[1]); mgraphics.fill();
    // where Live puts its ring (measured): Vertical centred, 0.75 down; Large 7 in from the left, 2.25 down
    var r = big ? 17.25 : 12.2, cx = big ? 7 + 18 : s[0] / 2, cy = (big ? 2.25 + 18 : 0.75 + 12.8);
    var lw = big ? 3.4 : 2.8, n = Math.max(0, Math.min(1, (val - lo) / (hi - lo))), a = -135 + 270 * n;
    mgraphics.set_line_cap("butt"); mgraphics.set_line_width(lw);
    col(TRACK); arc(cx, cy, r, -135, 135); mgraphics.stroke();
    if (a > -134.5) { col(ACCENT); arc(cx, cy, r, -135, a); mgraphics.stroke(); }
    var t = (a - 90) * Math.PI / 180;
    mgraphics.set_line_width(1.5); col(TEXT);
    mgraphics.move_to(cx + Math.cos(t) * r * 0.25, cy + Math.sin(t) * r * 0.25);
    mgraphics.line_to(cx + Math.cos(t) * r * 0.95, cy + Math.sin(t) * r * 0.95); mgraphics.stroke();
    mgraphics.select_font_face("Menlo"); mgraphics.set_font_size(7.5);
    var txt = Math.round(val) + " %", w = mgraphics.text_measure(txt)[0];
    mgraphics.move_to(cx - w / 2, cy + (big ? 25.5 : 17.3)); mgraphics.show_text(txt);
}
function v(x) { val = x; mgraphics.redraw(); }
