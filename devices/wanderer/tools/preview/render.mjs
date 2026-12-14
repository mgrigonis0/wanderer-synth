// Renders the generated Wanderer device to a PNG for checking colours and layout before a Live test.
//   node tools/preview/render.mjs [out.png] [--ref <git rev>] [--mix] [--tab <0-8>] [--scale <n>]
// --ref draws that revision's Wanderer.maxpat and views (e.g. --ref HEAD for "before"); --mix / --quant show those views.
// Needs Playwright (global npm) and Chrome; fonts: Inter stands in for Ableton Sans, DejaVu Sans Mono for Menlo.
import { readFileSync, writeFileSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { createRequire } from "node:module";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const dev = path.resolve(here, "../..");
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const out = args[0] && !args[0].startsWith("--") ? args[0] : path.join(dev, "design/preview.png");
const ref = opt("--ref", null), scale = +opt("--scale", 3), tab = +opt("--tab", 3), mix = args.includes("--mix"), quant = args.includes("--quant");

const read = (rel) => ref
    ? execFileSync("git", ["show", `${ref}:./${rel}`], { cwd: dev, maxBuffer: 64 << 20 }).toString()
    : readFileSync(path.join(dev, rel), "utf8");
const patch = JSON.parse(read("Wanderer/Wanderer.maxpat"));
const js = {};
for (const b of patch.patcher.boxes) if (b.box.maxclass === "jsui") js[b.box.filename] = read("Wanderer/" + b.box.filename);

// ------------------------------------------------------------------ demo state (what the engine would send)
const names = ["kick_909", "snare_tight", "hat_open", "bass_upright", "pad_warm", "vox_chop", "perc_wood", "-",
    "-", "-", "-", "-", "-", "-", "-", "-"];
const loaded = names.map((n) => (n === "-" ? 0 : 1));
const ns = 14, frames = 96000;
const starts = Array.from({ length: ns }, (_, i) => Math.round(frames * (i / ns + (i ? 0.012 * Math.sin(i * 2.3) : 0))));
const peaks = [];
for (let i = 0; i < 250; i++) {
    const k = (i / 250) * ns, ph = k - Math.floor(k), env = Math.exp(-ph * 3.2) * (0.55 + 0.4 * Math.abs(Math.sin(Math.floor(k) * 1.7)));
    const v = env * (0.6 + 0.4 * Math.abs(Math.sin(i * 0.9)));
    peaks.push(v, -v * (0.85 + 0.1 * Math.cos(i)));
}
const notes = Array.from({ length: ns }, (_, i) => [33 * 4 + 2, 36 * 4 + 2, 0, 40 * 4 + 1, 33 * 4 + 2, 38 * 4 + 2, 31 * 4 + 2][i % 7]);
// page values: every parameter at its default (as wanderer.page.js's K table), some ranges
const pb = new Array(61).fill(0);   // NP (12-12c: + Drift; 12-12d: + the slicing range)
pb[60] = 1;                         // the range's length: the whole file
Object.assign(pb, { 0: 50, 3: 30, 4: 100, 6: 100, 9: 3, 11: 80, 14: 10, 15: 100, 18: 100, 19: 6000, 20: 35, 22: 150,
    25: 3, 27: -40, 29: 80, 30: 2, 31: 100, 32: 10, 35: 25, 36: 100, 39: 1, 40: 1, 41: 1 });
for (let i = 52; i < 58; i++) pb[i] = i === 57 ? 0 : 1;
const pr = new Array(34).fill(0); pr[9] = 25; pr[10] = 12; pr[0] = 20;
const pm = new Array(34).fill(0); pm[9] = 1; pm[10] = 2; pm[0] = 1;

const DEMO = {
    deviceBg: "#19181a",
    meter: 0.62,
    params: { "Lock Mode": 1, Quant: 75, Length: 20, Attack: -30, Release: 40, Density: 15, Steps: 0, Fine: 12,
        Macro: 100, Chaos: 50, Mutate: 10, Pitch: 0, Key: 3, Scale: 2, Slide: 2, "Random Depth": 60, "Sound Depth": 100,
        "Rhythm Depth": 25, Even: 30, Comp: 45, Stereo: 100, Volume: -3, Limiter: 10, "Detect Sens": 0, "Detect Min Len": 0,
        "Quant To": 2, Slot: 0 },
    on: { "Allow Trip": 1, "Allow Pitch": 1, "Allow Rep": 1, Lock: 1 },
    jsui: {
        "wanderer.files.js": [["files", ...loaded.map((l, i) => (i === 6 ? 2 : l))], ["fnames", ...names], ["flocks", 1, 0, 1, 1, 0, 0, 0, ...Array(9).fill(0)],
            ["fmutes", 0, 0, 0, 0, 1, ...Array(11).fill(0)], ["fsolos", ...Array(16).fill(0)], ["sel", 3], ["hit", 0]],
        "wanderer.wave.js": [["files", ...loaded], ["wave", 3, 1, frames, 0, ns, 0, "bass_upright"], ["wstarts", ...starts],
            ["wen", ...Array.from({ length: ns }, (_, i) => (i === 5 || i === 9 ? 0 : 1))], ["wpeaks", ...peaks], ["key", 3], ["wregion", +opt("--rs", 0), 1, +opt("--re", 1), 44100],
            ["wnotes", ...notes], ["hit", 3, 7], ["fmutes", 0, 0, 0, 0, 1, ...Array(11).fill(0)], ["fsolos", ...Array(16).fill(0)],
            ["mixvol", 0, -3, -6, 2, -12, -1.5, 0, ...Array(9).fill(0)], ["mixwid", 100, 100, 160, 40, 200, 100, 100, ...Array(9).fill(100)],
            ["qfile", 100, 100, 40, 0, 70, 100, 100, ...Array(9).fill(100)], ["qswing", 0, 30, 0, 55, 10, 0, 20, ...Array(9).fill(0)],
            ["qdrift", 0, 0, 35, 0, 60, 20, 0, ...Array(9).fill(0)], ["qmaster", 75, 2, 100],
            ...(mix ? [["onclick", 210, 4]] : []), ...(quant ? [["onclick", 237, 4]] : [])],
        "wanderer.page.js": [["wave", 3, 1, frames, 0, ns, 0, "bass_upright"], ["pb", ...pb], ["pr", ...pr], ["pm", ...pm], ["tab", tab, 60]],
        "wanderer.memory.js": [["slots", 1, 1, 1, 0, 1, 0, 0, 0, 1]],
        "wanderer.rsel.js": [["rsel", 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, ...loaded]],
        "wanderer.gr.js": [["meter", 4.5]],
    },
};

const html = `<!doctype html><html><head><meta charset="utf-8"><style>body{margin:0;background:#101010}canvas{display:block}
#err{color:#f88;font:12px monospace;white-space:pre}</style></head><body><canvas id="c"></canvas><div id="err"></div>
<script>var SCALE=${scale};var PATCH=${JSON.stringify(patch)};var JSFILES=${JSON.stringify(js)};var DEMO=${JSON.stringify(DEMO)};</script>
<script>${readFileSync(path.join(here, "preview.js"), "utf8")}</script></body></html>`;

const require = createRequire(import.meta.url);
let pw;
try { pw = require("playwright"); } catch { pw = require("/opt/npm-tools/node_modules/playwright"); }
const browser = await pw.chromium.launch({ executablePath: process.env.CHROME || "/usr/bin/google-chrome" });
const page = await browser.newPage({ viewport: { width: Math.ceil(patch.patcher.openrect[2] * scale), height: 169 * scale + 40 } });
await page.setContent(html);
await page.waitForFunction(() => window.DONE === true);
const err = await page.textContent("#err");
if (err.trim()) console.error(err.trim());
writeFileSync(out, await page.locator("#c").screenshot());
await browser.close();
console.log("wrote", out);
