// App menu > Services and the menus' actions (shell/menubar/Menus.js): node tools/tests/menus.test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
const read = (f) => readFileSync(new URL("../../shell/" + f, import.meta.url), "utf8");
const M = new Function(read("menubar/Menus.js").replace(".pragma library", "") + "; return { usersMenu, services, appMenu, own, items, titlesFor, musicDock, withAlternates }")();

// Switch User only where a second person can log in (UserSwitch.available)
const apple = (switching) => M.items("apple", "Finder", "Tanner", null, "", null, switching).map((i) => i.action);
assert.ok(!apple(false).includes("switch-user") && !apple(undefined).includes("switch-user"));
assert.equal(apple(true).filter((a) => a !== "switch-user").length, apple(false).length);
assert.equal(apple(true)[apple(true).indexOf("switch-user") - 1], "lock");
assert.ok(read("menubar/MenuPopup.qml").includes('"switch-user"'));
const who = M.usersMenu([{ login: "me", name: "Me", current: true }, { login: "sam", name: "Sam Lee", current: false }]);
assert.deepEqual([who[0].checked, who[0].disabled, who[0].action], [true, true, undefined]);
assert.deepEqual([who[1].text, who[1].action], ["Sam Lee", "switch-user"]);
assert.equal(who.at(-1).action, "users-settings");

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

// Shelf's own apps: nothing greyed out, and every chord is one the app listens to
const dir = { "Finder": null, "Calculator": "calculator/qml/Main.qml", "Activity Monitor": "activity-monitor/src/mainwindow.cpp", "App Store": "appstore/qml/Main.qml",
              "System Settings": "settings/qml/Main.qml", "Jarvis": "jarvis/qml/Main.qml" };
const field = /^ctrl\+(shift\+)?[zxcva]$/;   // text fields know these themselves
const named = { "ctrl+f": /StandardKey\.Find/, "ctrl+n": /StandardKey\.New/, "ctrl+r": /StandardKey\.Refresh/, "ctrl+c": /StandardKey\.Copy/, "ctrl+v": /StandardKey\.Paste/ };
for (const [app, menus] of Object.entries(M.own)) {
    assert.ok(app in dir, app);
    assert.deepEqual(M.titlesFor(app, ""), Object.keys(menus));
    const source = dir[app] ? readFileSync(new URL("../../apps/" + dir[app], import.meta.url), "utf8") : "";
    for (const i of Object.values(menus).flat()) {
        if (i.separator) continue;
        assert.ok(!i.disabled && i.action, app + ": " + i.text);
        const kind = i.action.split(":")[0];
        assert.ok(popup.includes(`"${i.action}"`) || popup.includes(`startsWith("${kind}:")`), i.action);
        if (kind !== "key" || !source) continue;
        const chord = i.action.slice(4), qml = chord.split("+").map((k) => k[0].toUpperCase() + k.slice(1)).join("+");
        const cpp = chord.split("+").map((k) => k === "ctrl" ? "Qt::CTRL" : k === "alt" ? "Qt::ALT" : "Qt::Key_" + k.toUpperCase()).join(" | ");
        assert.ok(field.test(chord) || source.includes(`"${qml}"`) || source.includes(cpp) || (named[chord] && named[chord].test(source)), app + ": " + chord);
    }
    assert.ok(!M.appMenu(app).some((i) => i.text === "Settings\u2026"), app);
}
// Music: YouTube Music in Zen, known by its app id and not by its name
assert.deepEqual(M.titlesFor("Music", "music"), ["Controls", "Window"]);
assert.deepEqual(M.titlesFor("Music", ""), ["File", "Edit", "View", "Window", "Help"]);
const wired = (i) => popup.includes(`"${i.action}"`) || popup.includes(`startsWith("${i.action.split(":")[0]}:")`);
const app = M.items("app", "Music", "", null, "music").filter((i) => !i.separator);
assert.deepEqual(app.map((i) => i.text), ["About Music", "Lyrics and Themes\u2026", "Services", "Hide Music", "Hide Others", "Show All", "Quit Music"]);
assert.equal(app.find((i) => i.text === "Quit Music").action, "music-quit");
const playing = { available: true, title: "Song", artist: "Ann", album: "LP", playing: true, canPlayPause: true, canNext: true, canPrevious: false };
const controls = (m) => M.items("Controls", "Music", "", null, "music", m).filter((i) => !i.separator).map((i) => [i.text, !i.disabled]);
assert.deepEqual(controls(playing), [["Pause", true], ["Next", true], ["Previous", false]]);
assert.deepEqual(controls({ ...playing, playing: false }), [["Play", true], ["Next", true], ["Previous", false]]);
for (const none of [undefined, { available: false }]) assert.ok(controls(none).every(([, on]) => !on));
for (const i of app.concat(M.items("Controls", "Music", "", null, "music", playing), M.items("Window", "Music", "", null, "music")))
    assert.ok(i.separator || i.submenu || wired(i), i.text);
const dock = M.musicDock(playing).filter((i) => !i.separator);
assert.deepEqual(dock.map((i) => i.text), ["Now Playing", "Song", "Ann \u2014 LP", "Pause", "Next", "Previous"]);
assert.ok(dock.slice(0, 3).every((i) => i.disabled));
assert.deepEqual(M.musicDock({ available: false }), []);
const long = M.musicDock({ ...playing, title: "\u{1F600}".repeat(200) })[1].text;
assert.ok(long.isWellFormed() && Array.from(long).length === 48);

// Option swaps items in place; Music's menus keep theirs, a tab's Close stays a tab's, submenus and separators are left alone
const alts = (items, kind = "") => Object.fromEntries(M.withAlternates(items, kind).filter((i) => i.alt).map((i) => [i.text, [i.alt.text, i.alt.shortcut, i.alt.action]]));
assert.deepEqual(alts([{ text: "&Close" }, { separator: true }, { text: "Mi&nimize" }, { text: "Zoom" }, { text: "Close", submenu: [] }]),
                 { "&Close": ["Close All", "\u2325\u2318W", "close-all"], "Mi&nimize": ["Minimize All", "\u2325\u2318M", "minimize-all"] });
assert.deepEqual(Object.keys(alts([{ text: "Close" }, { text: "Close Window" }])), ["Close Window"]);
assert.deepEqual(alts([{ text: "Close" }, { text: "Minimize" }], "music"), {});
const about = M.items("apple", "Finder", "Tanner", null, "", null, false).find((i) => i.action === "about");
assert.equal(about.alt.action, "system-info");
for (const a of ["close-all", "minimize-all", "system-info"]) assert.ok(popup.includes(`"${a}"`), a);
console.log("menus ok");
