import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";
const src = readFileSync(fileURLToPath(new URL("../RegionGeometry.js", import.meta.url)), "utf8").replace(".pragma library", "");
const g = new Function(src + "\nreturn { rect, canApply, centred, moved, resized, handles };")();
let n = 0;
const eq = (a, b) => { assert.deepEqual(a, b); ++n; };
// drag from either corner normalises
eq(g.rect(12, 20, 4, 7), { x: 4, y: 7, width: 8, height: 13 });
eq(g.rect(4, 7, 12, 20), { x: 4, y: 7, width: 8, height: 13 });
eq(g.canApply(g.rect(0, 0, 1, 30)), false);
eq(g.canApply(g.rect(0, 0, 30, 2)), true);
eq(g.rect(20, 30, 100, 80), { x: 20, y: 30, width: 80, height: 50 });
// default portion: fraction of the screen, centred
eq(g.centred(1440, 900, 0.5), { x: 360, y: 225, width: 720, height: 450 });
// move: clamped inside the bounds
const r = { x: 100, y: 100, width: 200, height: 100 };
eq(g.moved(r, 30, -20, 1440, 900), { x: 130, y: 80, width: 200, height: 100 });
eq(g.moved(r, -500, 5000, 1440, 900), { x: 0, y: 800, width: 200, height: 100 });
// resize by a handle: edges move, the opposite edge stays; min size and bounds respected; flips normalise
eq(g.resized(r, "r", 50, 0, 8, 1440, 900), { x: 100, y: 100, width: 250, height: 100 });
eq(g.resized(r, "tl", -20, -30, 8, 1440, 900), { x: 80, y: 70, width: 220, height: 130 });
eq(g.resized(r, "b", 0, -98, 8, 1440, 900), { x: 100, y: 100, width: 200, height: 8 });
eq(g.resized(r, "l", -400, 0, 8, 1440, 900), { x: 0, y: 100, width: 300, height: 100 });
eq(g.resized(r, "br", 5000, 5000, 8, 1440, 900), { x: 100, y: 100, width: 1340, height: 800 });
// eight handles: corners + edge midpoints, in window coordinates
const h = g.handles({ x: 0, y: 0, width: 100, height: 50 });
eq(h.length, 8);
eq(h.find(e => e.edge === "br"), { edge: "br", x: 100, y: 50 });
eq(h.find(e => e.edge === "t"), { edge: "t", x: 50, y: 0 });
console.log(`region geometry: ${n} assertions passed`);
