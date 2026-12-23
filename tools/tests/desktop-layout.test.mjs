// Unit tests for shell/desktop/DesktopLayout.js (where the desktop's icons go), run with Node.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const L = new Function(readFileSync(fileURLToPath(new URL("../../shell/desktop/DesktopLayout.js", import.meta.url)), "utf8")
  .replace(".pragma library", "") + "\nreturn { positions, neighbour };")();
const area = { x: 10, y: 30, width: 400, height: 300 }, cell = { width: 100, height: 100 };

let p = L.positions(4, area, cell, []);
assert.deepEqual(p, [{ x: 310, y: 30 }, { x: 310, y: 130 }, { x: 310, y: 230 }, { x: 210, y: 30 }]);   // top right, down, then left
assert.equal(L.positions(99, area, cell, []).length, 12);   // full screen: no icon outside it
const widget = { x: 300, y: 100, width: 80, height: 60 };
p = L.positions(3, area, cell, [widget]);
assert.deepEqual(p[0], { x: 310, y: 230 });
for (const q of p) assert.ok(q.x >= widget.x + widget.width || q.x + 100 <= widget.x || q.y >= widget.y + widget.height || q.y + 100 <= widget.y);
p = L.positions(6, area, cell, []);
assert.equal(L.neighbour(p, 0, 0, 1), 1);
assert.equal(L.neighbour(p, 0, -1, 0), 3);
assert.equal(L.neighbour(p, 0, 1, 0), 0);
assert.equal(L.neighbour(p, -1, 0, 1), 0);
assert.equal(L.neighbour([], -1, 0, 1), -1);
console.log("desktop layout: ok");
