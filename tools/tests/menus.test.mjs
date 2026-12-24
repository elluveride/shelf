// App menu > Services and the menus' actions (shell/menubar/Menus.js): node tools/tests/menus.test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
const read = (f) => readFileSync(new URL("../../shell/" + f, import.meta.url), "utf8");
const M = new Function(read("menubar/Menus.js").replace(".pragma library", "") + "; return { services, appMenu }")();

const none = [{ text: "No Services Apply", disabled: true }];
for (const s of ["", "  \n", undefined, null]) assert.deepEqual(M.services(s), none);

const s = M.services("  Golden   Gate\nBridge & more ");
assert.equal(s[0].text, "Search the Web for \u201cGolden Gate Bridge & more\u201d".replace("Golden Gate Bridge & more", "Golden Gate Bridge & mo\u2026"));
assert.equal(s[0].selection, "https://www.google.com/search?q=Golden%20Gate%20Bridge%20%26%20more");
assert.equal(s.find((i) => i.action === "service:write").selection, "Golden   Gate\nBridge & more");   // rewriting keeps the lines
assert.equal(M.services("https://example.org/a?b=1")[0].selection, "https://example.org/a?b=1");
assert.ok(M.services("javascript:alert(1)")[0].selection.startsWith("https://www.google.com/"));   // only http links open
assert.ok(M.services("file:///etc/passwd")[0].selection.startsWith("https://www.google.com/"));

// an emoji where the text is cut
for (const n of [22, 199, 499]) {
    const t = M.services("a".repeat(n) + "\u{1F600}b");
    assert.ok(t[0].selection.endsWith("a") || t[0].selection.includes("%F0%9F%98%80"));
    for (const i of t) assert.ok(!i.text || i.text.isWellFormed());
}
assert.ok(M.services("\uDE00x\uD83D")[0].selection.endsWith("q=x"));

// no dead entry: every service has an action MenuPopup.qml carries out
const popup = read("menubar/MenuPopup.qml");
for (const i of s.concat(M.services("https://a.b"))) if (!i.separator) assert.ok(popup.includes(`"${i.action}"`), i.action);
assert.ok(M.appMenu("Kate").some((i) => i.text === "Services" && i.submenu && !i.disabled));
console.log("menus ok");
