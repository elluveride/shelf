// Unit tests for shell/desktop/DesktopLayout.js (where the desktop's icons go), run with Node.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const L = new Function(readFileSync(fileURLToPath(new URL("../../shell/desktop/DesktopLayout.js", import.meta.url)), "utf8")
  .replace(".pragma library", "") + "\nreturn { place, neighbour, cellAt };")();
const area = { x: 10, y: 30, width: 400, height: 300 }, cell = { width: 100, height: 100 };
const names = (n) => Array.from({ length: n }, (_, i) => "f" + i);
const xy = (list) => list.map((p) => p && [p.x, p.y]);

let p = L.place(names(4), {}, area, cell, []);
assert.deepEqual(xy(p), [[310, 30], [310, 130], [310, 230], [210, 30]]);   // top right, down, then left
p = L.place(names(20), {}, area, cell, []);
assert.equal(p.filter((q) => q).length, 12);   // full screen: one spot per cell, null for the rest
assert.equal(p.length, 20);
assert.equal(new Set(xy(p).filter((q) => q).map(String)).size, 12);
const widget = { x: 300, y: 100, width: 80, height: 60 };
p = L.place(names(3), { f1: { col: 0, row: 0 } }, area, cell, [widget]);
for (const q of p) assert.ok(q.x >= widget.x + widget.width || q.x + 100 <= widget.x || q.y >= widget.y + widget.height || q.y + 100 <= widget.y);
// a given place holds, whatever comes or goes around it
const saved = { f0: { col: 2, row: 1 }, f1: { col: 0, row: 1 }, f2: { col: 2, row: 1 }, f3: { col: 99, row: 0 } };
p = L.place(names(4), saved, area, cell, []);
assert.deepEqual(xy(p), [[110, 130], [310, 130], [310, 30], [310, 230]]);   // f2's place is taken, f3's is off the screen
assert.deepEqual(xy(L.place(["new", "f1"], saved, area, cell, [])), [[310, 30], [310, 130]]);
assert.equal(L.place(["constructor", "toString"], {}, area, cell, []).filter((q) => q).length, 2);   // names, not object members
assert.deepEqual(L.cellAt(area, cell, 409, 31), { col: 0, row: 0 });
assert.deepEqual(L.cellAt(area, cell, -50, 9999), { col: 3, row: 2 });

p = L.place(names(6), {}, area, cell, []);
assert.equal(L.neighbour(p, 0, 0, 1), 1);
assert.equal(L.neighbour(p, 0, -1, 0), 3);
assert.equal(L.neighbour(p, 0, 1, 0), 0);
assert.equal(L.neighbour(p, -1, 0, 1), 0);
assert.equal(L.neighbour([], -1, 0, 1), -1);
assert.equal(L.neighbour([null, p[1]], -1, 0, 1), 1);
console.log("desktop layout: ok");
