// Unit tests for shell/spotlight/Actions.js (Spotlight's actions, Settings results, section jumps), run with Node.
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const load = (path, names) => new Function(readFileSync(fileURLToPath(new URL(path, import.meta.url)), "utf8")
  .replace(".pragma library", "") + `\nreturn { ${names} };`)();
const A = load("../../shell/spotlight/Actions.js", "catalog, search, settings, sectionStep");
const P = load("../../apps/settings/qml/Panes.js", "panes, subpanes, settings, filter, split, find");
const R = load("../../apps/settings/qml/SearchIndex.js", "rows").rows;
const ids = (q, states, hidden) => A.search(q, states, hidden).map((a) => a.id);

assert.equal(ids("").length, A.catalog.length);
assert.equal(ids("dark")[0], "darkmode");
assert.equal(A.search("dark", { darkmode: true })[0].name, "Turn Off Dark Mode");
assert.equal(ids("restart")[0], "restart");
assert.equal(ids("reboot")[0], "restart");
assert.equal(ids("screenshot")[0], "screenshot-area");   // the name starts with it
assert.ok(!ids("bluetooth", {}, ["bluetooth"]).includes("bluetooth"));
assert.deepEqual(ids("zzz"), []);
assert.equal(new Set(A.catalog.map((a) => a.id)).size, A.catalog.length);

// every action has a branch in SystemActions.qml (or is a session action) and a symbol that exists
const runner = readFileSync(fileURLToPath(new URL("../../shell/spotlight/SystemActions.qml", import.meta.url)), "utf8");
for (const a of A.catalog) {
  assert.ok(runner.includes(`case "${a.id}"`) || ["lock", "sleep", "restart", "shutdown", "logout"].includes(a.id), a.id);
  readFileSync(fileURLToPath(new URL(`../../shelfkit/symbols/${a.symbol}.svg`, import.meta.url)));
}

const pane = (q) => A.settings(q, P, R, 4).map((s) => s.id);
assert.equal(pane("wi-fi")[0], "wifi");
assert.equal(pane("night shift")[0], "displays/nightshift");
assert.ok(pane("resolution").includes("displays"));
assert.deepEqual(pane("d"), []);
assert.ok(pane("alert volume").includes("sound#Alert volume"));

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
console.log("spotlight actions: ok");
