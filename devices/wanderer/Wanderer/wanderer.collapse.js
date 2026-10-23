// wanderer.collapse.js — folds the Page panel away: hides it, slides everything to its right to the left and
// narrows the device (js, Max 8 / ES5).
// in:  "config <pageX> <pageW> <rightX> <shift> <fullW>"  (once at load, from the patch)
//      <0 / 1>  1 = collapsed
// out: "setwidth <px>" for [live.thisdevice]
// Boxes are found by their presentation position, not by name: nothing is renamed, so Live's parameter names stay.
// The positions in the patch file are always the expanded layout; a set opens expanded and this re-applies the saved state.

inlets = 1;
outlets = 1;

var cfg = null, want = 0, applied = 0, grp = null;

function config(pageX, pageW, rightX, shift, fullW) {
    cfg = { pageX: pageX, pageW: pageW, rightX: rightX, shift: shift, fullW: fullW };
    run();
}

function msg_int(v) {
    want = v ? 1 : 0;
    run();
}

function first(v) { return (v !== null && typeof v === "object" && v.length !== undefined) ? v[0] : v; }

// Sort the boxes into groups once, while the layout is still the expanded one (the patch always loads expanded).
// Later the right part sits on top of the Page panel's old area, so position alone could no longer tell them apart.
function build() {
    grp = { right: [], page: [], errs: 0, firsterr: "" };
    var b = this.patcher.firstobject;
    while (b) {
        try {
            if (first(b.getboxattr("presentation")) === 1) {
                var r = b.getboxattr("presentation_rect");
                if (r && r.length >= 4) {
                    if (r[0] >= cfg.rightX - 0.5) grp.right.push({ box: b, r: [r[0], r[1], r[2], r[3]] });
                    else if (r[0] >= cfg.pageX - 0.5 && r[0] + r[2] <= cfg.pageX + cfg.pageW + 0.5) grp.page.push(b);
                }
            }
        } catch (e) {
            grp.errs++;
            if (!grp.firsterr) grp.firsterr = "" + e;
        }
        b = b.nextobject;
    }
}

function run() {
    if (!cfg || want === applied) return;
    if (!grp) build();
    var errs = grp.errs, firsterr = grp.firsterr, i;
    var dx = want ? -cfg.shift : 0;
    for (i = 0; i < grp.right.length; i++) {
        try {
            var o = grp.right[i];
            o.box.setboxattr("presentation_rect", o.r[0] + dx, o.r[1], o.r[2], o.r[3]);
        } catch (e) { errs++; if (!firsterr) firsterr = "" + e; }
    }
    for (i = 0; i < grp.page.length; i++) {
        try { grp.page[i].hidden = want ? 1 : 0; } catch (e2) { errs++; if (!firsterr) firsterr = "" + e2; }
    }
    applied = want;
    outlet(0, "setwidth", want ? cfg.fullW - cfg.shift : cfg.fullW);
    post("wanderer: page " + (want ? "folded" : "open") + " (moved " + grp.right.length + ", hidden " + grp.page.length + (errs ? ", errors " + errs + ": " + firsterr : "") + ")\n");
}
