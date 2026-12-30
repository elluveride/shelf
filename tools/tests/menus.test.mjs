// App menu > Services and the menus' actions (shell/menubar/Menus.js): node tools/tests/menus.test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
const read = (f) => readFileSync(new URL("../../shell/" + f, import.meta.url), "utf8");
const M = new Function(read("menubar/Menus.js").replace(".pragma library", "") + "; return { usersMenu, services, appMenu, own, items, titlesFor, musicDock, withAlternates, withEditItems }")();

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
// the desktop in front: all of Finder's menus, and View and Window say how things are
assert.deepEqual(M.titlesFor("Finder", ""), ["File", "Edit", "View", "Go", "Window", "Help"]);
const desk = (menu, state) => M.items(menu, "Finder", "", null, "", null, false, null, false, state);
const sorts = [["none", "None"], ["name", "Name"]];
const view = desk("View", { sortBy: "name", sorts, windows: [] });
assert.deepEqual(view[0].children.map((i) => [i.text, i.checked, i.action]), [["None", false, "desk:sort:none"], ["Name", true, "desk:sort:name"]]);
assert.ok(!view[0].disabled && view[1].disabled && !desk("View", { sortBy: "none", sorts })[1].disabled);   // sorted: nothing to clean up
assert.ok(desk("View", undefined).every((i) => i.disabled));                                                    // no icons on the desktop
const wins = desk("Window", { windows: [{ uuid: "a", title: "Documents" }, { uuid: "b", title: "", closed: true }] });
assert.deepEqual(wins.filter((i) => !i.separator && !i.disabled).map((i) => [i.text, i.action]), [["Bring All to Front", "activate-app:org.shelf.finder"], ["Documents", "activate-window:a"]]);
assert.ok(desk("Window", undefined).every((i) => i.separator || i.disabled));
for (const i of [...view, ...view[0].children, ...wins, ...desk("Help")]) if (i.action) assert.ok(popup.includes(`"${i.action}"`) || popup.includes(`startsWith("${i.action.split(":")[0]}:")`), i.action);
// Emoji & Symbols ends every Edit menu, once
const emojis = (items) => items.filter((i) => i.action === "emoji" || /Emoji/.test(i.text)).length;
for (const kind of ["", "firefox", "chromium", "electron"]) assert.equal(emojis(M.items("Edit", "Kate", "", null, kind)), 1, kind);
for (const name of ["Activity Monitor", "App Store", "System Settings", "Jarvis"]) assert.equal(emojis(M.items("Edit", name, "")), 1, name);
assert.equal(emojis(M.withEditItems([{ text: "&Copy", dbus: true }])), 1);
assert.equal(emojis(M.withEditItems([{ text: "Emoji && Symbols", dbus: true }])), 1);
assert.ok(popup.includes('"emoji") EmojiPicker.Show()'));
// Music: YouTube Music in Zen, known by its app id and not by its name
assert.deepEqual(M.titlesFor("Music", "music"), ["File", "Edit", "Song", "View", "Controls", "Account", "Window", "Help"]);
assert.deepEqual(M.titlesFor("Music", ""), ["File", "Edit", "View", "Window", "Help"]);
const wired = (i) => popup.includes(`"${i.action}"`) || popup.includes(`startsWith("${i.action.split(":")[0]}:")`);
const app = M.items("app", "Music", "", null, "music").filter((i) => !i.separator);
assert.deepEqual(app.map((i) => i.text), ["About Music", "Lyrics and Themes\u2026", "Services", "Hide Music", "Hide Others", "Show All", "Quit Music"]);
assert.equal(app.find((i) => i.text === "Quit Music").action, "music-quit");
const playing = { available: true, title: "Song", artist: "Ann", album: "LP", playing: true, canPlayPause: true, canNext: true, canPrevious: false };
const controls = (m) => M.items("Controls", "Music", "", null, "music", m).filter((i) => !i.separator).slice(0, 3).map((i) => [i.text, !i.disabled]);
assert.deepEqual(controls(playing), [["Pause", true], ["Next", true], ["Previous", false]]);
assert.deepEqual(controls({ ...playing, playing: false }), [["Play", true], ["Next", true], ["Previous", false]]);
for (const none of [undefined, { available: false }]) assert.ok(controls(none).every(([, on]) => !on));
// every item does something, or is greyed out; what the page is asked is in the contract (companion/api.js PAGE_COMMANDS)
const flat = (items) => items.flatMap((i) => i.children ? [i, ...flat(i.children)] : [i]);
const titles = M.titlesFor("Music", "music");
const all = (state, mini, m = playing) => titles.flatMap((t) => flat(M.items(t, "Music", "", null, "music", m, false, state, mini)));
const find = (text, state, mini) => all(state, mini).find((i) => i.text === text);
const api = readFileSync(new URL("../../session/music/companion/api.js", import.meta.url), "utf8");
const commands = new Set(JSON.parse("[" + api.match(/PAGE_COMMANDS = new Set\(\[([^\]]+)\]/)[1] + "]"));
const known = { ready: true, signedIn: true, page: "home", shuffle: false, repeat: "all", liked: true, lyrics: false, upNext: true, volume: 40, fullPlayer: false };
const asked = new Set();
for (const state of [undefined, {}, { ready: true }, known, { ...known, signedIn: false }])
    for (const i of app.concat(all(state, false), all(state, true), all(state, false, undefined))) {
        assert.ok(i.separator || i.submenu || i.search || i.disabled || wired(i), i.text);
        if (i.submenu && !i.disabled && !i.services) assert.ok(i.children.length, i.text);   // an open submenu that is empty
        if (i.action && i.action.startsWith("music-page:")) { asked.add(i.action.slice(11)); assert.ok(commands.has(i.action.slice(11)), i.action); }
    }
assert.deepEqual([...commands].filter((c) => !asked.has(c)), ["repeat"]);   // through MusicLink.setRepeat
for (const state of [undefined, {}])   // no word from the page: nothing that needs it can be chosen
    for (const i of all(state)) if (/^music-(page|repeat|shuffle|app):/.test(i.action || "") && !["Off", "All", "One"].includes(i.text)) assert.ok(i.disabled, i.text);
assert.ok(find("Repeat", {}).disabled && find("Go To", {}).disabled && !find("Repeat", known).disabled);
const ticks = (state) => all(state).filter((i) => i.checked).map((i) => i.text);
assert.deepEqual(ticks(known), ["Favorite", "Show Up Next", "Off", "All"]);
assert.deepEqual(ticks({ ...known, shuffle: true, repeat: "one", lyrics: true, liked: false, upNext: false }), ["Show Lyrics", "On", "One"]);
assert.deepEqual(ticks({ ready: true }), []);
assert.equal(find("Shuffle", { ready: true }).action, "music-page:shuffle");   // the page can't tell whether it is on
assert.deepEqual([find("Sign In\u2026", known).disabled, find("Sign In\u2026", { ready: true }).disabled, find("Sign In\u2026", { ...known, signedIn: false }).disabled], [true, true, false]);
assert.deepEqual([find("Artists", known).disabled, find("Artists", { ...known, signedIn: false }).disabled, find("Home", { ...known, signedIn: false }).disabled], [false, true, false]);
assert.ok(find("Switch to MiniPlayer", known, false) && find("Switch from MiniPlayer", known, true));
assert.equal(find("Close Window", known).action, "music-close");   // "close-window" would end Music
const chord = Object.fromEntries(all(known, false, { ...playing, canPrevious: true }).filter((i) => i.shortcut && !i.disabled).map((i) => [i.text, i.shortcut]));
assert.deepEqual(["Pause", "Next", "Previous", "Increase Volume", "Decrease Volume", "Go to Current Song", "Find", "Show Up Next", "Switch to MiniPlayer"].map((t) => chord[t]),
                 ["Space", "\u2318\u2192", "\u2318\u2190", "\u2318\u2191", "\u2318\u2193", "\u2318L", "\u2318F", "\u2318U", "\u2325\u2318M"]);
// Spotify: its own app, asked through its own shortcuts; nothing goes to the page of a web player. Apple Music: only what its page knows
const spot = { ...playing, service: "spotify" }, core = { ...playing, service: "apple" };
for (const i of all(known, false, spot)) {
    assert.ok(!/^music-(page|repeat|shuffle|app):/.test(i.action || "") || i.disabled, i.text);
    assert.ok(i.separator || i.submenu || i.search || i.disabled || wired(i), i.text);
}
const byText = (m, text, state = known) => all(state, false, m).find((i) => i.text === text);
assert.deepEqual(["Find", "Shuffle", "Repeat", "Home", "Songs", "Favorite"].map((t) => byText(spot, t, {}).action),
                 ["key:ctrl+k", "key:ctrl+s", "key:ctrl+r", "key:alt+shift+h", "key:alt+shift+s", "key:alt+shift+b"]);
assert.ok(["Show Lyrics", "Increase Volume", "Full Screen Player", "Radio", "Sign In\u2026"].every((t) => byText(spot, t).disabled));
assert.equal(byText(spot, "Next").action, "music:next");
assert.equal(M.items("app", "Music", "", null, "music", spot).find((i) => /^Settings/.test(i.text)).action, "key:ctrl+comma");
assert.ok(M.items("app", "Music", "", null, "music", core).find((i) => /^Settings/.test(i.text)).disabled);
assert.ok(!byText(core, "Radio").disabled && byText(core, "Show Lyrics").disabled && byText(core, "Favorite").disabled && byText(core, "Home", {}).disabled);
const dock = M.musicDock(playing).filter((i) => !i.separator);
assert.deepEqual(dock.map((i) => i.text), ["Now Playing", "Song", "Ann \u2014 LP", "Pause", "Next", "Previous"]);
assert.ok(dock.slice(0, 3).every((i) => i.disabled));
assert.ok(M.musicDock(playing).every((i) => !i.shortcut));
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
