// Browser side of tools/preview/render.mjs: draws a generated device's presentation view on a canvas.
// Live objects (live.dial, .tab, .text, .menu, .numbox, .comment, .drop, .meter~, panel) are approximated from their
// saved attributes; every jsui runs its real .js file through a small mgraphics -> canvas shim, fed with demo
// messages. An approximation for checking colours and layout before a Live test, not a pixel copy of Live.
/* global PATCH, JSFILES, DEMO, SCALE */
(function () {
    var S = SCALE;
    var FONTMAP = function (name, size, face) {
        name = name || "Arial";
        var fam = /Menlo|Mono/i.test(name) ? '"DejaVu Sans Mono", monospace' : 'Inter, Arial, sans-serif';
        var w = /Bold/i.test(name) || face === 1 ? 700 : (/Medium/i.test(name) ? 500 : 400);
        return w + " " + size + "px " + fam;
    };
    function css(c, fallback) {
        if (!c) c = fallback || [1, 0, 1, 1];
        return "rgba(" + Math.round(c[0] * 255) + "," + Math.round(c[1] * 255) + "," + Math.round(c[2] * 255) + "," + (c.length > 3 ? c[3] : 1) + ")";
    }
    function rr(ctx, x, y, w, h, r) {
        r = Math.max(0, Math.min(r || 0, w / 2, h / 2));
        ctx.beginPath(); ctx.moveTo(x + r, y); ctx.arcTo(x + w, y, x + w, y + h, r); ctx.arcTo(x + w, y + h, x, y + h, r);
        ctx.arcTo(x, y + h, x, y, r); ctx.arcTo(x, y, x + w, y, r); ctx.closePath();
    }
    function textAt(ctx, s, x, y, w, font, color, align) {
        ctx.font = font; ctx.fillStyle = color;
        var m = ctx.measureText(s).width, tx = align === 1 ? x + (w - m) / 2 : (align === 2 ? x + w - m : x);
        ctx.fillText(s, tx, y);
    }
    var a = function (b, k, d) { return b[k] !== undefined ? b[k] : d; };
    function valueOf(b) {
        var v = b.saved_attribute_attributes && b.saved_attribute_attributes.valueof;
        return v || {};
    }
    function initial(b) {
        var v = valueOf(b), name = v.parameter_longname || b.varname;
        if (name && DEMO.params[name] !== undefined) return DEMO.params[name];
        return v.parameter_initial ? v.parameter_initial[0] : (v.parameter_mmin || 0);
    }
    function fmtParam(b, val) {
        var v = valueOf(b), us = v.parameter_unitstyle, u = v.parameter_units;
        if (v.parameter_enum) return v.parameter_enum[Math.round(val)];
        if (u) return u.replace("%d", Math.round(val));
        if (us === 0) return "" + Math.round(val);
        if (us === 4) return val.toFixed(1) + " dB";
        if (us === 5) return Math.round(val) + " %";
        if (us === 7) return Math.round(val) + " st";
        return val.toFixed(2);
    }

    // ------------------------------------------------------------------ Live objects
    var draw = {};
    draw.panel = function (ctx, b, r) { ctx.fillStyle = css(b.bgcolor); rr(ctx, r[0], r[1], r[2], r[3], a(b, "rounded", 0)); ctx.fill(); };
    draw["live.comment"] = function (ctx, b, r) {
        var fs = a(b, "fontsize", 10);
        textAt(ctx, b.text, r[0] + 2, r[1] + 2 + fs * 0.85, r[2] - 4, FONTMAP(b.fontname, fs, b.fontface), css(b.textcolor, [0.9, 0.9, 0.9, 1]), a(b, "textjustification", 0));
    };
    draw["live.dial"] = function (ctx, b, r) {
        // Live's dial as measured in Live (knob probe, 12-13a): a fixed ring at the top of the box, centred, whatever
        // the box size: Vertical (appearance 0) r 12.2, the value 17.3 under the centre; Large (3) and Free (4) r 17.25,
        // the value 25.5 under. A thin 1.6 px line, the arc from the minimum, a thick round-ended pointer from the centre.
        var v = valueOf(b), val = initial(b), lo = v.parameter_mmin, hi = v.parameter_mmax, app = a(b, "appearance", 0);
        var big = app === 3 || app === 4, rad = big ? 17.25 : 12.2, top2c = big ? 18 : 12.8, c2v = big ? 25.5 : 17.3;
        // measured (13a screenshot): Vertical's ring is centred, 0.75 under the box top; Large's starts 7 in from the
        // box's left edge and 2.25 under its top
        var fs = a(b, "fontsize", 9), cx = big ? r[0] + 7 + rad + 0.75 : r[0] + r[2] / 2, cy = r[1] + (big ? 2.25 : 0.75) + top2c;
        var t0 = 0.75 * Math.PI, t1 = 2.25 * Math.PI, n = (val - lo) / (hi - lo), tv = t0 + (t1 - t0) * n;
        ctx.lineWidth = 1.6; ctx.lineCap = "butt";
        ctx.strokeStyle = css(b.activefgdialcolor, [0.3, 0.3, 0.3, 1]); ctx.beginPath(); ctx.arc(cx, cy, rad, t0, t1); ctx.stroke();
        if (tv - t0 > 0.01) { ctx.strokeStyle = css(b.activedialcolor); ctx.beginPath(); ctx.arc(cx, cy, rad, t0, tv); ctx.stroke(); }
        ctx.lineWidth = 1.8; ctx.lineCap = "round"; ctx.strokeStyle = css(b.activeneedlecolor, [0.9, 0.9, 0.9, 1]);
        ctx.beginPath(); ctx.moveTo(cx + Math.cos(tv) * rad * 0.08, cy + Math.sin(tv) * rad * 0.08); ctx.lineTo(cx + Math.cos(tv) * rad * 0.98, cy + Math.sin(tv) * rad * 0.98); ctx.stroke();
        ctx.lineCap = "butt";
        if (b.shownumber !== 0) textAt(ctx, fmtParam(b, val), r[0] - 6, cy + c2v, r[2] + 12, FONTMAP(b.fontname, fs), css(b.textcolor), 1);
    };
    function buttonCell(ctx, b, x, y, w, h, on, label) {
        rr(ctx, x, y, w, h, a(b, "rounded", 0));
        if (on) { ctx.fillStyle = css(b.activebgoncolor || b.bgoncolor); ctx.fill(); }
        else {
            ctx.fillStyle = css(b.activebgcolor || b.bgcolor, [0.2, 0.2, 0.2, 1]); ctx.fill();
            if (b.bordercolor) { ctx.lineWidth = 1; ctx.strokeStyle = css(b.bordercolor); rr(ctx, x + 0.5, y + 0.5, w - 1, h - 1, a(b, "rounded", 0)); ctx.stroke(); }
        }
        var fs = a(b, "fontsize", 9);
        textAt(ctx, label, x, y + h / 2 + fs * 0.36, w, FONTMAP(b.fontname, fs, on ? 1 : 0),
            css(on ? (b.activetextoncolor || b.textoncolor) : (b.activetextcolor || b.textcolor), [0.85, 0.85, 0.85, 1]), 1);
    }
    draw["live.tab"] = function (ctx, b, r) {
        var items = valueOf(b).parameter_enum || ["?"], n = items.length, lines = a(b, "num_lines_presentation", 1);
        var cols = Math.ceil(n / lines), sx = a(b, "spacing_x", 0), sy = a(b, "spacing_y", 0);
        var w = (r[2] - (cols - 1) * sx) / cols, h = (r[3] - (lines - 1) * sy) / lines, on = Math.round(initial(b));
        for (var i = 0; i < n; i++) buttonCell(ctx, b, r[0] + (i % cols) * (w + sx), r[1] + Math.floor(i / cols) * (h + sy), w, h, i === on, items[i]);
    };
    draw["live.text"] = function (ctx, b, r) {
        var on = DEMO.on[b.varname || b.text] ? true : false;
        buttonCell(ctx, b, r[0], r[1], r[2], r[3], on, on ? b.texton : b.text);
    };
    draw["live.menu"] = function (ctx, b, r) {
        ctx.fillStyle = css(b.activebgcolor || b.bgcolor, [0.2, 0.2, 0.2, 1]); rr(ctx, r[0], r[1], r[2], r[3], 1); ctx.fill();
        var fs = a(b, "fontsize", 9), val = valueOf(b).parameter_enum[Math.round(initial(b))];
        textAt(ctx, val, r[0] + 3, r[1] + r[3] / 2 + fs * 0.36, r[2], FONTMAP(b.fontname, fs), css(b.activetextcolor || b.textcolor), 0);
        var ax = r[0] + r[2] - 6, ay = r[1] + r[3] / 2;
        ctx.fillStyle = css(b.arrowcolor); ctx.beginPath(); ctx.moveTo(ax - 2.5, ay - 1.2); ctx.lineTo(ax + 2.5, ay - 1.2); ctx.lineTo(ax, ay + 1.8); ctx.closePath(); ctx.fill();
    };
    draw["live.numbox"] = function (ctx, b, r) {
        var v = valueOf(b), val = initial(b);
        ctx.fillStyle = css(b.activebgcolor || b.bgcolor, [0.2, 0.2, 0.2, 1]); rr(ctx, r[0], r[1], r[2], r[3], 1); ctx.fill();
        if (b.appearance === 1) { ctx.fillStyle = css(b.activeslidercolor); ctx.fillRect(r[0], r[1], r[2] * (val - v.parameter_mmin) / (v.parameter_mmax - v.parameter_mmin), r[3]); }
        if (b.bordercolor) { ctx.lineWidth = 1; ctx.strokeStyle = css(b.bordercolor); rr(ctx, r[0] + 0.5, r[1] + 0.5, r[2] - 1, r[3] - 1, 1); ctx.stroke(); }
        var fs = a(b, "fontsize", 9);
        textAt(ctx, fmtParam(b, val), r[0], r[1] + r[3] / 2 + fs * 0.36, r[2], FONTMAP(b.fontname, fs), css(b.activetextcolor || b.textcolor), 1);
    };
    draw["live.drop"] = function (ctx, b, r) {
        ctx.setLineDash([2, 2]); ctx.lineWidth = 1; ctx.strokeStyle = css(b.bordercolor); rr(ctx, r[0] + 0.5, r[1] + 0.5, r[2] - 1, r[3] - 1, 1); ctx.stroke(); ctx.setLineDash([]);
        var fs = a(b, "fontsize", 9);
        textAt(ctx, b.legend, r[0], r[1] + r[3] / 2 + fs * 0.36, r[2], FONTMAP(b.fontname, fs), css(b.textcolor), 1);
    };
    draw["live.meter~"] = function (ctx, b, r) {
        ctx.fillStyle = css(b.offcolor); ctx.fillRect(r[0], r[1], r[2], r[3]);
        var lv = DEMO.meter; ctx.fillStyle = css(b.coldcolor); ctx.fillRect(r[0], r[1], r[2] * lv * 0.8, r[3]);
        ctx.fillStyle = css(b.warmcolor); ctx.fillRect(r[0] + r[2] * lv * 0.8, r[1], r[2] * lv * 0.2, r[3]);
    };

    // ------------------------------------------------------------------ jsui through an mgraphics shim
    function runJsui(ctx, b, r, src, msgs) {
        var path = null, fontSpec = { name: "Arial", size: 10 }, lineCap = "butt";
        function font() { return FONTMAP(fontSpec.name, fontSpec.size); }
        var mg = {
            init: function () {}, redraw: function () {},
            set_source_rgba: function (R, G, B, A) { ctx.fillStyle = ctx.strokeStyle = "rgba(" + Math.round(R * 255) + "," + Math.round(G * 255) + "," + Math.round(B * 255) + "," + (A === undefined ? 1 : A) + ")"; },
            rectangle: function (x, y, w, h) { if (!path) ctx.beginPath(); path = 1; ctx.rect(x, y, w, h); },
            rectangle_rounded: function (x, y, w, h, rx) {
                if (!path) ctx.beginPath(); path = 1;
                var q = Math.max(0, Math.min(rx, w / 2, h / 2));
                ctx.moveTo(x + q, y); ctx.arcTo(x + w, y, x + w, y + h, q); ctx.arcTo(x + w, y + h, x, y + h, q); ctx.arcTo(x, y + h, x, y, q); ctx.arcTo(x, y, x + w, y, q); ctx.closePath();
            },
            move_to: function (x, y) { if (!path) ctx.beginPath(); path = 1; ctx.moveTo(x, y); this._cx = x; this._cy = y; },
            line_to: function (x, y) { ctx.lineTo(x, y); },
            close_path: function () { ctx.closePath(); },
            arc: function (cx, cy, rad, t0, t1) { if (!path) ctx.beginPath(); path = 1; ctx.arc(cx, cy, rad, t0, t1); },
            fill: function () { ctx.fill(); path = null; ctx.beginPath(); },
            fill_preserve: function () { ctx.fill(); },
            stroke: function () { ctx.lineCap = lineCap; ctx.stroke(); path = null; ctx.beginPath(); },
            pattern_create_linear: function (x0, y0, x1, y1) {
                var g = ctx.createLinearGradient(x0, y0, x1, y1);
                return { g: g, add_color_stop_rgba: function (o, R, G, B, A) { g.addColorStop(o, "rgba(" + Math.round(R * 255) + "," + Math.round(G * 255) + "," + Math.round(B * 255) + "," + A + ")"); } };
            },
            set_source: function (p) { ctx.fillStyle = ctx.strokeStyle = p.g; },
            set_line_width: function (w) { ctx.lineWidth = w; },
            set_line_cap: function (c) { lineCap = c; },
            select_font_face: function (n) { fontSpec.name = n; },
            set_font_size: function (s) { fontSpec.size = s; },
            text_measure: function (s) { ctx.font = font(); return [ctx.measureText(s).width, fontSpec.size]; },
            show_text: function (s) { ctx.font = font(); ctx.fillText(s, this._cx, this._cy); path = null; ctx.beginPath(); }
        };
        Object.defineProperty(mg, "size", { get: function () { return [r[2], r[3]]; } });
        function Task() { this.interval = 0; this.running = false; this.repeat = function () {}; this.cancel = function () {}; }
        var host = { patcher: null, box: {} };
        var call = new Function("mgraphics", "post", "outlet", "arrayfromargs", "Task",
            "var inlets, outlets, messagename;\n" + src + "\n;return function (n, args) {" +
            " if (n === '__paint') { paint(); return; }" +
            " var f; try { f = eval(n); } catch (e) { f = null; }" +
            " if (typeof f === 'function') { f.apply(this, args); } else { messagename = n; anything.apply(this, args); } };");
        var fn = call.call(host, mg, function () {}, function () {}, function (args) { return Array.prototype.slice.call(args); }, Task);
        for (var i = 0; i < msgs.length; i++) fn.call(host, msgs[i][0], msgs[i].slice(1));
        ctx.save(); ctx.translate(r[0], r[1]); ctx.beginPath(); ctx.rect(0, 0, r[2], r[3]); ctx.clip(); ctx.beginPath();
        fn.call(host, "__paint", []);
        ctx.restore();
    }

    // ------------------------------------------------------------------ the device
    var P = PATCH.patcher, W = P.openrect[2], H = P.openrect[3];
    var cv = document.getElementById("c");
    cv.width = W * S; cv.height = H * S; cv.style.width = W * S + "px";
    var ctx = cv.getContext("2d");
    ctx.scale(S, S);
    ctx.fillStyle = DEMO.deviceBg; ctx.fillRect(0, 0, W, H);
    var unknown = {};
    P.boxes.forEach(function (bb) {
        var b = bb.box, r = b.presentation_rect;
        if (!b.presentation || !r || b.hidden) return;
        ctx.save();
        try {
            if (b.maxclass === "jsui" && b.filename === "wanderer.knob.js") {   // a knob drawing: fed like the patch feeds it
                var dial = null;                                                 // (its dial's range, unit and value)
                P.boxes.forEach(function (o) { if (o.box.maxclass === "live.dial" && String(o.box.presentation_rect) === String(r)) dial = o.box; });
                var dv = dial ? valueOf(dial) : null, us = dv ? dv.parameter_unitstyle : 5;
                var un = us === 4 ? "db" : us === 7 ? "st" : us === 5 ? "pct" : "int";
                runJsui(ctx, b, r, JSFILES[b.filename], dv ? [["cfg", dv.parameter_mmin, dv.parameter_mmax, un], ["v", initial(dial)]] : []);
            }
            else if (b.maxclass === "jsui" && b.filename === "wanderer.fstrip.js") {   // its loadmess cells + a demo state
                var cm = null;
                P.boxes.forEach(function (o) { var t = o.box.text || ""; if (t.indexOf("loadmess cells ") === 0) cm = t.split(" ").slice(1); });
                runJsui(ctx, b, r, JSFILES[b.filename], (cm ? [[cm[0]].concat(cm.slice(1).map(Number))] : []).concat([["state", 1, 1, 0]]));
            }
            else if (b.maxclass === "jsui") runJsui(ctx, b, r, JSFILES[b.filename], DEMO.jsui[b.filename] || []);
            else if (draw[b.maxclass]) draw[b.maxclass](ctx, b, r);
            else unknown[b.maxclass] = 1;
        } catch (e) { document.getElementById("err").textContent += b.maxclass + " " + (b.filename || b.varname || "") + ": " + e + "\n"; }
        ctx.restore();
    });
    if (Object.keys(unknown).length) document.getElementById("err").textContent += "not drawn: " + Object.keys(unknown).join(", ") + "\n";
    window.DONE = true;
})();
