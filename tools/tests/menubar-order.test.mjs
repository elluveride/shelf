// Unit tests for shell/menubar/BarOrder.js (Cmd+drag in the menu bar), run with Node.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const B = new Function(readFileSync(fileURLToPath(new URL("../../shell/menubar/BarOrder.js", import.meta.url)), "utf8")
  .replace(".pragma library", "") + "\nreturn { defaults, order, moved, movable, removable };")();
const usual = ["more", ...B.defaults];
assert.deepEqual(B.order([], []), usual);
assert.deepEqual(B.order([], ["tray:a", "tray:b", "wifi", "clock"]), ["more", "tray:a", "tray:b", ...B.defaults]);

// moved and moved back
let s = B.moved([], ["tray:a", "wifi"], "wifi", "tray:a");
assert.deepEqual(B.order(s, ["tray:a", "wifi"]), ["more", "wifi", "tray:a", "recording", "focus", "users", "input", "battery", "spotlight", "controlcenter", "jarvis", "clock"]);
s = B.moved(s, ["tray:a", "wifi"], "wifi", "spotlight");
assert.deepEqual(B.order(s, ["tray:a"]), ["more", "tray:a", ...B.defaults]);
// nothing gets past the clock or before the chevron
assert.equal(B.order(B.moved([], [], "battery", "clock"), []).at(-1), "clock");
assert.equal(B.order(B.moved([], [], "battery", "clock"), []).at(-2), "battery");
assert.equal(B.order(B.moved([], [], "battery", "more"), [])[0], "more");
// an app that isn't running keeps its place; a new one comes in on the left; broken saves are harmless
s = B.moved([], ["tray:a"], "tray:a", "spotlight");
assert.ok(B.order(s, []).indexOf("tray:a") === B.order(s, []).indexOf("spotlight") - 1);
assert.equal(B.order(s, ["tray:new"])[1], "tray:new");
assert.deepEqual(B.order(["wifi", "wifi", "clock", "more"], []).filter((i) => i === "wifi" || i === "clock" || i === "more"), ["more", "wifi", "clock"]);
// an id saved by a version that didn't know another item yet
assert.ok(B.order(["jarvis", "wifi"], []).includes("battery"));
assert.ok(!B.movable("clock") && B.movable("tray:a") && B.movable("controlcenter"));
assert.ok(B.removable("wifi") && !B.removable("controlcenter") && !B.removable("tray:a") && !B.removable("clock"));
console.log("menu bar order: ok");
