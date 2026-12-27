// Unit tests for shell/menubar/Overflow.js (what the menu bar folds away when it is too narrow), run with Node.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const { fit, pinned } = new Function(readFileSync(fileURLToPath(new URL("../../shell/menubar/Overflow.js", import.meta.url)), "utf8")
  .replace(".pragma library", "") + "\nreturn { fit, pinned };")();
const own = ["wifi", "spotlight", "controlcenter", "jarvis"].map((id) => ({ id, w: 28 })).concat([{ id: "clock", w: 150 }]);
const tray = (n) => Array.from({ length: n }, (_, i) => ({ id: "tray:" + i, w: 28 }));
const bar = (width, titles, items, more = {}) => ({ width, logo: 28, app: 60, appMin: 40, titles, titleGap: 4, fold: 30, items,
  itemGap: 2, chevron: 28, gap: 12, reserve: 0, max: 6, expanded: false, ...more });
// as in Golden Gate, the default: no chevron
const plain = (width, titles, items, more = {}) => bar(width, titles, items, { chevron: 0, ...more });
// what the two sides take up, counted independently
function used(o, r) {
  const shown = o.items.filter((i) => !r.hidden.includes(i.id)).map((i) => i.w).concat(r.chevron ? [o.chevron] : []);
  const left = [o.logo, r.app, ...o.titles.slice(0, r.titles)].concat(r.titles < o.titles.length ? [o.fold] : []);
  const sum = (a) => a.reduce((s, v) => s + v, 0);
  return sum(left) + (left.length - 1) * o.titleGap + sum(shown) + (shown.length - 1) * o.itemGap + o.reserve + o.gap;
}
const menus = [40, 40, 45, 70, 55];

// room for all: nothing folds, no chevron, an open chevron means nothing
for (const expanded of [false, true])
  assert.deepEqual(fit(bar(1440, menus, own, { expanded })), { titles: 5, app: 60, hidden: [], chevron: false });
// more than `max` extras fold even on a wide bar; open shows all and folds no menu
let r = fit(bar(1920, menus, [...tray(9), ...own]));
assert.deepEqual(r.hidden, ["tray:0", "tray:1", "tray:2"]); assert.ok(r.chevron && r.titles === 5);
r = fit(bar(1920, menus, [...tray(9), ...own], { expanded: true }));
assert.deepEqual(r, { titles: 5, app: 60, hidden: [], chevron: true });
// without the chevron every extra shows as long as there is room, then the leftmost go without a trace
r = fit(plain(1920, menus, [...tray(9), ...own]));
assert.deepEqual(r, { titles: 5, app: 60, hidden: [], chevron: false });
r = fit(plain(1000, menus, [...tray(25), ...own], { expanded: true }));   // left open when it was turned off
assert.ok(!r.chevron && r.titles === 5 && r.hidden.length > 10 && r.hidden.every((id, i) => id === "tray:" + i));
{   // no more go than have to
  const o = plain(1000, menus, [...tray(25), ...own]);
  assert.ok(used(o, r) <= 1000 && used(o, { ...r, hidden: r.hidden.slice(0, -1) }) > 1000);
}
// too narrow: the leftmost items go, the menus stay
r = fit(bar(700, menus, [...tray(4), ...own]));
assert.equal(r.titles, 5); assert.ok(r.hidden.length && r.hidden.every((id, i) => id === "tray:" + i));
// open: the items win and menus fold
r = fit(bar(700, menus, [...tray(4), ...own], { expanded: true }));
assert.deepEqual(r.hidden, []); assert.ok(r.titles < 5);
// very long menus: everything that may fold does, then the last menus
r = fit(bar(700, Array(14).fill(80), own));
assert.deepEqual(r.hidden, ["wifi", "spotlight", "jarvis"]); assert.ok(r.titles > 0 && r.titles < 14);
// a long app name is cut last
r = fit(bar(500, menus, own, { app: 400 }));
assert.equal(r.titles, 0); assert.ok(r.app < 400 && r.app >= 40);
// for any size: no overlap, pinned items stay, and closed + open together reach every item
for (let width = 460; width <= 2000; width += 35)
  for (const n of [0, 3, 8, 14])
    for (const titles of [[], menus, Array(20).fill(75)])
      for (const app of [30, 60, 260])
        for (const reserve of [0, 40]) {
          const o = bar(width, titles, [...tray(n), { id: "recording", w: 28 }, ...own], { app, reserve });
          const a = fit(o), b = fit({ ...o, expanded: true });
          for (const f of [a, b]) {
            assert.ok(used(o, f) <= width + 0.01, JSON.stringify([width, n, titles.length, app, reserve, used(o, f), f]));
            assert.ok(pinned.every((id) => !f.hidden.includes(id)));
          }
          const c = fit({ ...o, chevron: 0 });
          assert.ok(!c.chevron && used({ ...o, chevron: 0 }, c) <= width + 0.01 && pinned.every((id) => !c.hidden.includes(id)));
          if (n * 30 < width - 500) assert.ok(a.hidden.every((id) => !b.hidden.includes(id)), JSON.stringify([o.width, n, a, b]));
        }
console.log("menu bar overflow: ok");
