// Menu bar clock text (shell/menubar/ClockFormat.js): node tools/tests/clock-format.test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
const src = readFileSync(new URL("../../shell/menubar/ClockFormat.js", import.meta.url), "utf8").replace(".pragma library", "");
const F = new Function(src + "; return { time, dateFormat, text }")();

const mac = { clock24h: false, clockAmPm: true, clockDate: true, clockDay: true, clockSeconds: false };
assert.equal(F.text("Wed Dec 23", 17, 48, 9, mac), "Wed Dec 23  5:48 PM");
assert.equal(F.time(0, 5, 0, mac), "12:05 AM");
assert.equal(F.time(12, 0, 0, mac), "12:00 PM");
assert.equal(F.time(17, 48, 9, { ...mac, clockSeconds: true }), "5:48:09 PM");
assert.equal(F.time(9, 5, 7, { ...mac, clock24h: true, clockSeconds: true }), "09:05:07");
assert.equal(F.time(0, 5, 0, { ...mac, clock24h: true }), "00:05");
assert.equal(F.time(17, 48, 9, { ...mac, clockAmPm: false }), "5:48");
assert.equal(F.dateFormat(mac), "ddd MMM d");
assert.equal(F.dateFormat({ ...mac, clockDate: false }), "ddd");
assert.equal(F.dateFormat({ ...mac, clockDay: false }), "MMM d");
assert.equal(F.dateFormat({ ...mac, clockDay: false, clockDate: false }), "");
assert.equal(F.text("", 9, 5, 0, mac), "9:05 AM");
console.log("clock format ok");
