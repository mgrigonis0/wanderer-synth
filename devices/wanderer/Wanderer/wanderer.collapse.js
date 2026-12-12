// wanderer.collapse.js — the device's fold tabs (js, Max 8 / ES5). Each fold hides one panel, slides everything to its
// right to the left and narrows the device. Fold 0: the Page panel (file settings). Fold 1: the Random slot panel.
// in:  "config <fullW> then per fold: <panelX> <panelW> <rightX> <shift>"  (once at load, from the patch)
//      "fold <i> <0 / 1>"  1 = folded
// out: "setwidth <px>" for [live.thisdevice]
// Boxes are found by their presentation position, not by name: nothing is renamed, so Live's parameter names stay.
// The positions in the patch file are always the expanded layout (every fold open); a set opens expanded and this
// re-applies the saved state. A box moves left by the shifts of every folded fold whose sliding part it is in.

inlets = 1;
outlets = 1;

var cfg = null, want = [], applied = null, boxes = null, errs = 0, firsterr = "";

// the fold tabs' saved (or initial: folded) values, read straight from the tabs at load (12-12c): a "bang" to a
// Toggle-mode live.text flips it, so the load bang opened both folds whatever was saved
var TABNAMES = ["Page Folded", "Random Slots Folded"];
function readTabs() {
    var b = this.patcher.firstobject;
    while (b) {
        try {
            var k = TABNAMES.indexOf("" + b.varname);
            if (k >= 0 && want[k] === undefined) { var v = first(b.getvalueof()); want[k] = (v === undefined || v === null) ? 1 : (v ? 1 : 0); }
        } catch (err) { }
        b = b.nextobject;
    }
    for (var i = 0; i < TABNAMES.length; i++) if (want[i] === undefined) want[i] = 1;   // not found: folded, the default
}

function config() {
    var a = arrayfromargs(arguments);
    cfg = { fullW: a[0], folds: [] };
    for (var i = 1; i + 3 < a.length + 0; i += 4) cfg.folds.push({ x: a[i], w: a[i + 1], rightX: a[i + 2], shift: a[i + 3] });
    readTabs();
    run();
}

function fold(i, v) {
    want[i] = v ? 1 : 0;
    run();
}

function first(v) { return (v !== null && typeof v === "object" && v.length !== undefined) ? v[0] : v; }

// Sort the boxes once, while the layout is still the expanded one: which folds move each box, which fold hides it.
function build() {
    boxes = [];
    var b = this.patcher.firstobject;
    while (b) {
        try {
            if (first(b.getboxattr("presentation")) === 1) {
                var r = b.getboxattr("presentation_rect");
                if (r && r.length >= 4) {
                    var e = { box: b, r: [r[0], r[1], r[2], r[3]], moves: [], hideBy: -1 };
                    for (var k = 0; k < cfg.folds.length; k++) {
                        var f = cfg.folds[k];
                        if (r[0] >= f.rightX - 0.5) e.moves.push(k);
                        else if (r[0] >= f.x - 0.5 && r[0] + r[2] <= f.x + f.w + 0.5) e.hideBy = k;
                    }
                    if (e.moves.length || e.hideBy >= 0) boxes.push(e);
                }
            }
        } catch (err) {
            errs++;
            if (!firsterr) firsterr = "" + err;
        }
        b = b.nextobject;
    }
}

function state(k) { return want[k] ? 1 : 0; }

function run() {
    if (!cfg) return;
    var k, i, same = applied !== null;
    for (k = 0; k < cfg.folds.length; k++) if (applied === null || applied[k] !== state(k)) same = false;
    if (same) return;
    if (!boxes) build();
    var moved = 0, hidden = 0, e2 = errs, fe = firsterr;
    for (i = 0; i < boxes.length; i++) {
        var o = boxes[i];
        try {
            var dx = 0;
            for (k = 0; k < o.moves.length; k++) if (state(o.moves[k])) dx -= cfg.folds[o.moves[k]].shift;
            if (o.moves.length) { o.box.setboxattr("presentation_rect", o.r[0] + dx, o.r[1], o.r[2], o.r[3]); if (dx) moved++; }
            if (o.hideBy >= 0) { o.box.hidden = state(o.hideBy); if (state(o.hideBy)) hidden++; }
        } catch (err) { e2++; if (!fe) fe = "" + err; }
    }
    applied = [];
    var w = cfg.fullW, names = ["page", "random slots"], txt = "";
    for (k = 0; k < cfg.folds.length; k++) {
        applied[k] = state(k);
        if (state(k)) w -= cfg.folds[k].shift;
        txt += (k ? ", " : "") + (names[k] || ("fold " + k)) + " " + (state(k) ? "folded" : "open");
    }
    outlet(0, "setwidth", w);
    post("wanderer: " + txt + " (moved " + moved + ", hidden " + hidden + (e2 ? ", errors " + e2 + ": " + fe : "") + ")\n");
}
