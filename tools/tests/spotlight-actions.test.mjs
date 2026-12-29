// Unit tests for shell/spotlight/Actions.js (Spotlight's actions, Settings results, section jumps), run with Node.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const load = (path, names) => new Function(readFileSync(fileURLToPath(new URL(path, import.meta.url)), "utf8")
  .replace(".pragma library", "") + `\nreturn { ${names} };`)();
const A = load("../../shell/spotlight/Actions.js", "catalog, search, rank, settings, sectionStep, definition, definitionLines, definitionPlace");
const P = load("../../apps/settings/qml/Panes.js", "panes, subpanes, settings, filter, split, find, shown");
const R = load("../../apps/settings/qml/SearchIndex.js", "rows").rows;
const ids = (q, states, hidden) => A.search(q, states, hidden).map((a) => a.id);

assert.equal(ids("").length, A.catalog.length);
assert.equal(ids("dark")[0], "darkmode");
assert.equal(A.search("dark", { darkmode: true })[0].name, "Turn Off Dark Mode");
assert.equal(ids("restart")[0], "restart");
assert.equal(ids("reboot")[0], "restart");
assert.equal(ids("screenshot")[0], "screenshot");
assert.equal(ids("wifi")[0], "wifi");
assert.equal(ids("dark mode")[0], "darkmode");
assert.equal(ids("lock")[0], "lock");
assert.equal(ids("screen saver")[0], "screensaver");
assert.ok(!ids("bluetooth", {}, ["bluetooth"]).includes("bluetooth"));
assert.deepEqual(ids("zzz"), []);
assert.equal(new Set(A.catalog.map((a) => a.id)).size, A.catalog.length);

// every action has a branch in SystemActions.qml (or is a session action) and a symbol that exists
const runner = readFileSync(fileURLToPath(new URL("../../shell/spotlight/SystemActions.qml", import.meta.url)), "utf8");
for (const a of A.catalog) {
  assert.ok(runner.includes(`case "${a.id}"`) || ["lock", "screensaver", "switch-user", "sleep", "restart", "shutdown", "logout"].includes(a.id), a.id);
  readFileSync(fileURLToPath(new URL(`../../shelfkit/symbols/${a.symbol}.svg`, import.meta.url)));
}

const pane = (q) => A.settings(q, P, R, 4).map((s) => s.id);
assert.equal(pane("wi-fi")[0], "wifi");
assert.equal(pane("night shift")[0], "displays/nightshift");
assert.ok(pane("resolution").includes("displays"));
assert.deepEqual(pane("d"), []);
assert.ok(pane("alert volume").includes("sound#Alert volume"));

// Apps and actions together: AppsModel's scores are 1000 same name, ~890 prefix, ~690 a word, 500 inside, 100 comment
const top = (q, ...apps) => A.rank(apps.map(([name, score]) => ({ name, score })), A.search(q, {}, [])).map((r) => r.name);
assert.equal(top("lock", ["Clocks", 500], ["Some App", 100])[0], "Lock Screen");
assert.equal(top("restart", ["Restarter", 891])[0], "Restart\u2026");
assert.equal(top("dark mode", ["Darktable", 100])[0], "Turn On Dark Mode");
assert.equal(top("wifi", ["Wifi Analyzer", 887])[0], "Turn On Wi-Fi");
assert.equal(top("sleep", ["Sleepy", 894])[0], "Sleep");
assert.equal(top("screenshot", ["Screenshot", 1000])[0], "Screenshot");   // an app of that very name
assert.equal(top("sc", ["Screenshot", 890])[0], "Screenshot");
assert.equal(top("mis", ["Missive", 893])[0], "Missive");
// every setting once
for (const q of ["lock", "lock screen", "wi-fi", "wifi", "night shift", "display", "sound", "clock"]) {
  const names = A.settings(q, P, R, 8).map((s) => s.name.toLowerCase().replace(/[^a-z0-9]/g, ""));
  assert.equal(new Set(names).size, names.length, q + ": " + names);
}
assert.deepEqual(pane("lock")[0], "lock-screen");
assert.equal(pane("wifi")[0], "wifi");

// System Settings' own search: a setting is listed under its pane and leads to the row
const side = (q, bat, pad) => P.filter(q, bat, pad, R);
assert.equal(side("").length, P.panes.filter((p) => !p.needsBattery && !p.needsTouchpad).length);
const hits = side("alert vol");
assert.deepEqual([hits[0].id, hits[0].sub, hits[1].id, hits[1].sub], ["sound", false, "sound#Alert volume", true]);
assert.ok(side("software up").some((r) => r.id === "general/update"));
assert.ok(!side("tap to click", false, false).some((r) => r.id.startsWith("trackpad")));
assert.ok(side("tap to click", false, true).some((r) => r.id.startsWith("trackpad")));
assert.deepEqual(side("zzzz"), []);
for (const r of R) {
  assert.ok(P.find(r.pane), r.pane);
  assert.ok(P.settings(R, r.label, true, true, 400).some((h) => h.label === r.label.replace(/:$/, "")), r.label);   // every label can be found
}
assert.deepEqual(P.split("x-shelf-settings://sound#Alert%20volume"), { pane: "sound", label: "Alert volume" });
assert.deepEqual(P.split("general/about"), { pane: "general/about", label: "" });
assert.deepEqual(P.split("sound#100% x"), { pane: "sound", label: "100% x" });

const rows = ["app", "app", "setting", "file", "file", "web"].map((kind) => ({ kind }));
assert.equal(A.sectionStep(rows, 0, 1), 2);
assert.equal(A.sectionStep(rows, 2, 1), 3);
assert.equal(A.sectionStep(rows, 5, 1), 5);
assert.equal(A.sectionStep(rows, 4, -1), 3);
assert.equal(A.sectionStep(rows, 3, -1), 2);
assert.equal(A.sectionStep(rows, 0, -1), 0);
assert.equal(A.sectionStep([], 0, 1), 0);
// the Definition row and card
const sense = (d, ...examples) => ({ definition: d, examples });
const run = { word: "run", pronunciation: "r\u028cn", parts: [
  { pos: "verb", pronunciation: "", senses: [sense("move fast", "don't run"), sense("flee"), sense("extend"), sense("direct")] },
  { pos: "noun", pronunciation: "", senses: [sense("a score"), sense("a trip")] }] };
assert.equal(A.definition({}), null);
assert.equal(A.definition({ asked: false, entries: [] }), null);
const row = A.definition({ asked: false, entries: [run] });
assert.deepEqual([row.kind, row.name, row.full, row.detail], ["definition", "run", false, "verb \u00b7 move fast"]);
assert.equal(A.definition({ asked: true, entries: [run] }).full, true);
const lines = A.definitionLines([run], 5);
assert.deepEqual(lines.map((l) => l.definition), ["move fast", "flee", "extend", "a score", "a trip"]);   // something of every part
assert.deepEqual(lines.map((l) => l.word), ["run", "", "", "", ""]);
assert.deepEqual(lines.map((l) => l.pos), ["verb", "", "", "noun", ""]);
assert.deepEqual(lines.map((l) => l.number), [1, 2, 3, 1, 2]);
assert.equal(lines[0].example, "don't run");
const many = Array.from({ length: 9 }, () => run);
assert.equal(A.definitionLines(many, 5).length, 5);
assert.equal(A.definitionLines([{ word: "x", pronunciation: "", parts: [{ pos: "noun", pronunciation: "", senses: [sense("y")] }] }], 5)[0].number, 0);
assert.equal(A.definitionPlace("report", ["Report.pdf", "report 2.txt", "my report.txt"]), 2);   // files called that first
assert.equal(A.definitionPlace("report", ["my report.txt"]), 0);
assert.equal(A.definitionPlace("report", []), 0);

// panes of hardware: found where it is there, not where it isn't
{
  const panes = (q, ...have) => A.settings(q, P, R, 8, ...have).map((s) => s.id.split(/[#/]/)[0]);
  assert.ok(!panes("battery").includes("battery") && panes("battery", true).includes("battery"));
  assert.ok(!panes("trackpad").includes("trackpad") && panes("trackpad", false, true).includes("trackpad"));
  assert.ok(panes("bluetooth").includes("bluetooth") && !panes("bluetooth", false, false, ["bluetooth"]).includes("bluetooth"));
  assert.ok(P.filter("", false, false, R, []).some((r) => r.id === "wifi") && !P.filter("", false, false, R, ["wifi"]).some((r) => r.id === "wifi"));
}
console.log("spotlight actions: ok");
