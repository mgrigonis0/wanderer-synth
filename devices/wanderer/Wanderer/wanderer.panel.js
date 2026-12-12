// wanderer.panel.js — the static background of a section panel (jsui, Max 8 / ES5; RULEBOOK "Split the view").
// One instance per panel (files, master, random, memory, out; each panel has its own width, which picks its part of SPEC,
// as sshaper.adsr.js tells its two instances apart), in Max's background layer, under
// the Live controls. It draws the panel, the titles, the 0.8 px dividers, the labels, and the knobs: Live's own
// live.dial draws a fixed ~24 px ring and thin Max panels come out ~4 px thick in Live (12-12a), so every knob here
// is drawn to the Carbon v2 sizes under a see-through live.slider (relative: dragged up / down like a dial) that
// holds the parameter. The sliders' values come in as "<name> <value>"; nothing goes back out.
// The layout (SPEC) is written by tools/build_device.py between the markers below: edit the generator, not SPEC.

inlets = 1;
outlets = 0;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

var FONT = "Ableton Sans Medium", FONTB = "Ableton Sans Bold", MONO = "Menlo";
var ACCENT = [0.584, 0.518, 0.824];
var PANEL = [0.122, 0.122, 0.125];       // #1f1f20
var TRACK = [0.294, 0.298, 0.306];       // #4b4c4e
var DIVIDER = [0.18, 0.18, 0.188];       // #2e2e30
var TEXT = [0.937, 0.933, 0.937];        // #efeeef
var LABEL = [0.718, 0.718, 0.722];       // #b7b7b8
var RING = { small: [9.5, 2.8], mid: [13, 3.0], big: [18, 3.4] };   // radius, track width (THEME.md Carbon v2)

/*SPEC*/var SPEC = {"files":{"w":167.0,"items":[{"k":"title","x":4.5,"y":4,"s":"FILES"},{"k":"title","x":118.5,"y":4,"s":"SLICING"},{"k":"line","x0":113.5,"y0":20,"x1":113.5,"y1":157,"c":"div"},{"k":"knob","n":"msens","cx":140.5,"base":26,"sz":"small","lo":-50,"hi":50,"v":0,"u":"int","lab":"SENS"},{"k":"knob","n":"mlen","cx":140.5,"base":86.5,"sz":"small","lo":-100,"hi":100,"v":0,"u":"int","lab":"MIN LEN"}]},"master":{"w":290,"items":[{"k":"title","x":6.0,"y":4,"s":"GROOVE"},{"k":"title","x":168.5,"y":4,"s":"SHAPE"},{"k":"line","x0":163.5,"y0":4,"x1":163.5,"y1":157,"c":"div"},{"k":"line","x0":6.0,"y0":84,"x1":158.5,"y1":84,"c":"div"},{"k":"line","x0":168.5,"y0":84,"x1":284.0,"y1":84,"c":"div"},{"k":"knob","n":"gdensity","cx":26.75,"base":26,"sz":"big","lo":-100,"hi":100,"v":0,"u":"int","lab":"DENSITY"},{"k":"knob","n":"glen","cx":69.5,"base":26,"sz":"small","lo":-100,"hi":100,"v":0,"u":"int","lab":"LENGTH"},{"k":"knob","n":"gsteps","cx":106.5,"base":26,"sz":"small","lo":-32,"hi":32,"v":0,"u":"int","lab":"STEPS"},{"k":"knob","n":"gfine","cx":143.5,"base":26,"sz":"small","lo":-50,"hi":50,"v":0,"u":"pct","lab":"FINE"},{"k":"line","x0":88.0,"y0":21,"x1":88.0,"y1":62,"c":"track"},{"k":"knob","n":"gattack","cx":26.75,"base":97,"sz":"small","lo":-100,"hi":100,"v":0,"u":"pct","lab":"ATTACK"},{"k":"knob","n":"grelease","cx":69.5,"base":97,"sz":"small","lo":0,"hi":100,"v":0,"u":"pct","lab":"RELEASE"},{"k":"knob","n":"gfilter","cx":106.5,"base":97,"sz":"small","lo":-100,"hi":100,"v":0,"u":"pct","lab":"FILTER"},{"k":"knob","n":"quant","cx":143.5,"base":97,"sz":"small","lo":0,"hi":100,"v":100,"u":"pct","lab":"QUANT"},{"k":"knob","n":"macro","cx":189.25,"base":26,"sz":"big","lo":0,"hi":175,"v":100,"u":"pct","lab":"MACRO"},{"k":"knob","n":"chaos","cx":232.0,"base":26,"sz":"small","lo":0,"hi":100,"v":50,"u":"pct","lab":"CHAOS"},{"k":"knob","n":"mutate","cx":269.0,"base":26,"sz":"small","lo":0,"hi":100,"v":0,"u":"pct","lab":"MUTATE"},{"k":"knob","n":"gpitch","cx":189.25,"base":97,"sz":"mid","lo":-24,"hi":24,"v":0,"u":"st","lab":"PITCH"},{"k":"label","s":"BARS","x":65.0,"y":152,"al":"c"},{"k":"label","s":"KEY","x":223.75,"y":97,"al":"c"},{"k":"label","s":"SCALE","x":261.875,"y":97,"al":"c"},{"k":"label","s":"ALLOW","x":247.375,"y":120,"al":"c"}]},"random":{"w":80.0,"items":[{"k":"title","x":6.0,"y":4,"s":"RANDOM"},{"k":"knob","n":"rdall","cx":62.75,"base":17,"sz":"small","lo":0,"hi":100,"v":100,"u":"pct","lab":""},{"k":"knob","n":"rdsound","cx":62.75,"base":56,"sz":"small","lo":0,"hi":100,"v":100,"u":"pct","lab":""},{"k":"knob","n":"rdrhythm","cx":62.75,"base":95,"sz":"small","lo":0,"hi":100,"v":100,"u":"pct","lab":""},{"k":"line","x0":6.0,"y0":138,"x1":74.0,"y1":138,"c":"div"}]},"memory":{"w":79,"items":[{"k":"title","x":4.0,"y":4,"s":"MEMORY"},{"k":"label","s":"SLIDE","x":39.5,"y":121,"al":"c"}]},"out":{"w":92,"items":[{"k":"title","x":4.0,"y":4,"s":"OUT"},{"k":"knob","n":"volume","cx":24.0,"base":26,"sz":"big","lo":-70,"hi":6,"v":0,"u":"db","lab":"VOLUME"},{"k":"knob","n":"stereo","cx":61.5,"base":26,"sz":"small","lo":0,"hi":200,"v":100,"u":"pct","lab":"STEREO"},{"k":"line","x0":4.0,"y0":84,"x1":75.0,"y1":84,"c":"div"},{"k":"knob","n":"even","cx":22.5,"base":97,"sz":"small","lo":0,"hi":100,"v":0,"u":"pct","lab":"EVEN"},{"k":"knob","n":"comp","cx":56.5,"base":97,"sz":"small","lo":0,"hi":100,"v":0,"u":"pct","lab":"COMP"}]}};/*END SPEC*/

var items = null, vals = {};
function pick() {             // this view's part of SPEC: the panel whose width is this box's
    var w = mgraphics.size[0];
    items = [];
    for (var k in SPEC) if (SPEC.hasOwnProperty(k) && Math.abs(SPEC[k].w - w) < 0.6) items = SPEC[k].items;
    for (var i = 0; i < items.length; i++) if (items[i].k === "knob" && !vals.hasOwnProperty(items[i].n)) vals[items[i].n] = items[i].v;
}

function col(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a === undefined ? 1 : a); }
function measure(s, size, font, ls) {
    mgraphics.select_font_face(font); mgraphics.set_font_size(size);
    return mgraphics.text_measure(s)[0] + (ls ? ls * (s.length - 1) : 0);
}
// text at baseline y; align "c" centres on x, "r" ends at x; ls = letter spacing (titles)
function text(s, x, y, size, c, align, font, ls) {
    font = font || FONT;
    var w = measure(s, size, font, ls), tx = align === "c" ? x - w / 2 : (align === "r" ? x - w : x);
    col(c);
    if (!ls) { mgraphics.move_to(tx, y); mgraphics.show_text(s); return; }
    for (var i = 0; i < s.length; i++) {
        var ch = s.charAt(i);
        mgraphics.move_to(tx, y); mgraphics.show_text(ch);
        tx += mgraphics.text_measure(ch)[0] + ls;
    }
}
function arc(cx, cy, r, a0, a1) {   // degrees, 0 = up, clockwise
    mgraphics.arc(cx, cy, r, (a0 - 90) * Math.PI / 180, (a1 - 90) * Math.PI / 180);
}
function fmt(it, v) {
    var u = it.u;
    if (u === "db") return (v <= it.lo + 0.001 ? "-inf" : v.toFixed(1)) + " dB";
    if (u === "st") { var s = Math.round(v); return (s > 0 ? "+" : "") + s + " st"; }
    if (u === "pct") return Math.round(v) + " %";
    return "" + Math.round(v);
}
function knob(it) {
    var rg = RING[it.sz], r = rg[0], lw = rg[1], v = vals[it.n];
    if (v === undefined || v === null || isNaN(v)) v = it.v;
    var cy = it.base + 4 + r + lw / 2, cx = it.cx;
    if (it.lab) text(it.lab, cx, it.base, 6.8, LABEL, "c");
    var n = Math.max(0, Math.min(1, (v - it.lo) / (it.hi - it.lo)));
    var a = -135 + 270 * n;
    var a0 = (it.lo < 0 && Math.abs(it.lo + it.hi) < 0.001) ? 0 : -135;   // a range around 0 (-x .. x) grows from the top
    mgraphics.set_line_cap("butt");
    mgraphics.set_line_width(lw);
    col(TRACK); arc(cx, cy, r, -135, 135); mgraphics.stroke();
    if (Math.abs(a - a0) > 0.5) { col(ACCENT); arc(cx, cy, r, Math.min(a0, a), Math.max(a0, a)); mgraphics.stroke(); }
    var t = (a - 90) * Math.PI / 180;
    mgraphics.set_line_width(1.5); col(TEXT);
    mgraphics.move_to(cx + Math.cos(t) * r * 0.25, cy + Math.sin(t) * r * 0.25);
    mgraphics.line_to(cx + Math.cos(t) * r * 0.95, cy + Math.sin(t) * r * 0.95); mgraphics.stroke();
    text(fmt(it, v), cx, cy + r + lw / 2 + 9, 7.5, TEXT, "c", MONO);
}

function paint() {
    if (!items || !items.length) pick();
    var s = mgraphics.size;
    col(PANEL); mgraphics.rectangle_rounded(0, 0, s[0], s[1], 1, 1); mgraphics.fill();   // = the panels' rounded 1
    for (var i = 0; i < items.length; i++) {
        var it = items[i];
        if (it.k === "title") {          // Carbon title: 2 x 10 accent bar, 7.5 bold upper case, letter spacing 1.2
            col(ACCENT); mgraphics.rectangle(it.x, it.y, 2, 10); mgraphics.fill();
            text(it.s, it.x + 6, it.y + 8.5, 7.5, TEXT, 0, FONTB, 1.2);
        } else if (it.k === "line") {
            col(it.c === "track" ? TRACK : DIVIDER); mgraphics.set_line_width(0.8);
            mgraphics.move_to(it.x0, it.y0); mgraphics.line_to(it.x1, it.y1); mgraphics.stroke();
        } else if (it.k === "label") {
            text(it.s, it.x, it.y, 6.8, LABEL, it.al || "c");
        } else if (it.k === "knob") {
            knob(it);
        }
    }
}

function anything() {
    var v = arguments[0];
    if (!items) pick();
    if (typeof v !== "number" || !vals.hasOwnProperty(messagename)) return;
    if (vals[messagename] !== v) { vals[messagename] = v; mgraphics.redraw(); }
}
function msg_float(v) { }
function msg_int(v) { }
