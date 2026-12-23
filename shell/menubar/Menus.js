.pragma library
// Static menus until the DBusMenu/appmenu bridge lands (IDEA.md 5.1). Golden Gate removed most menu glyphs: only
// the Apple menu's top 3, the app menu's Settings…/Empty Trash… and the Go menu's locations keep an SF symbol
// (`icon`). Shortcuts use ⌘⌥⇧⌃ glyphs; MenuPanel splits modifiers and key into columns.
// item: { text, shortcut, action, disabled, separator, submenu, icon }; action "open:<url or ~/path>" opens a location

// recent = { apps: [{ appId, name, icon }], docs: [{ url, name, icon }] } (RecentItems, at most the Settings > Menu Bar
// count each): Apple menu > Recent Items lists Applications then Documents, then Clear Menu (macOS; no Servers in Shelf).
function recentItems(recent) {
    const apps = (recent && recent.apps) || [], docs = (recent && recent.docs) || []
    const out = [{ text: "Applications", disabled: true }]
    for (const a of apps) out.push({ text: a.name, appIcon: a.icon || a.appId, action: "launch:" + a.appId })
    out.push({ separator: true }, { text: "Documents", disabled: true })
    for (const d of docs) out.push(Object.assign({ text: d.name, action: "openfile:" + d.url },
                                              d.docIcon ? { appIcon: d.docIcon } : { icon: d.icon || "doc" }))
    out.push({ separator: true }, { text: "Clear Menu", action: "recent:clear", disabled: !apps.length && !docs.length })
    return out
}

function appleMenu(user, recent) {
    return [
        { text: "About This Computer", action: "about", icon: "laptopcomputer" },
        { separator: true },
        { text: "System Settings…", action: "launch:org.shelf.settings", icon: "gearshape" },
        { text: "App Store", action: "launch:org.shelf.appstore", icon: "appstore" },
        { separator: true },
        { text: "Recent Items", submenu: true, children: recentItems(recent) },
        { separator: true },
        { text: "Force Quit…", shortcut: "⌥⌘⎋", action: "forcequit" },
        { separator: true },
        { text: "Sleep", action: "sleep" },
        { text: "Restart…", action: "restart" },
        { text: "Shut Down…", action: "shutdown" },
        { separator: true },
        { text: "Lock Screen", shortcut: "⌃⌘Q", action: "lock" },
        { text: "Log Out " + user + "…", shortcut: "⇧⌘Q", action: "logout" }
    ]
}

// App menu > Services: what can be done with the text selected in the front app (Wayland's primary selection, read when
// the submenu opens). The search names the text, because an app may leave an older selection behind.
function services(selection) {
    // half an emoji (cut here, or by the app itself) would make encodeURIComponent throw
    const whole = (s) => s.replace(/[\uD800-\uDBFF](?![\uDC00-\uDFFF])|(^|[^\uD800-\uDBFF])[\uDC00-\uDFFF]/g, "$1")
    const text = whole(String(selection || "")).trim()
    if (!text) return [{ text: "No Services Apply", disabled: true }]
    const line = text.replace(/\s+/g, " ")
    const name = "\u201c" + (line.length > 24 ? whole(line.slice(0, 23)).trim() + "\u2026" : line) + "\u201d"
    const link = /^https?:\/\/\S+$/i.test(text)
    return [link ? { text: "Open " + name, action: "service:open", selection: text }
                 : { text: "Search the Web for " + name, action: "service:open", selection: "https://www.google.com/search?q=" + encodeURIComponent(whole(line.slice(0, 500))) },
            { text: "Search in Spotlight", action: "service:spotlight", selection: whole(line.slice(0, 200)) },
            { separator: true },
            { text: "Ask Jarvis\u2026", action: "service:ask", selection: line },
            { text: "Write with Jarvis\u2026", action: "service:write", selection: text }]
}

// Synthesized app-name menu for every app (IDEA.md 5.1). Finder's has Empty Trash… and no Quit (macOS).
function appMenu(app) {
    const finder = app === "Finder"
    const out = [
        { text: "About " + app, action: "about-app" },
        { separator: true },
        { text: "Settings…", shortcut: "⌘,", action: "key:ctrl+comma", icon: "gearshape" }
    ]
    if (finder) out.push({ separator: true }, { text: "Empty Trash…", shortcut: "⇧⌘⌫", action: "trash:empty", icon: "trash" })
    out.push({ separator: true },
             { text: "Services", submenu: true, services: true },
             { separator: true },
             { text: "Hide " + app, shortcut: "⌘H", action: "hide" },
             { text: "Hide Others", shortcut: "⌥⌘H", action: "hide-others" },
             { text: "Show All", action: "show-all" })
    if (!finder) out.push({ separator: true }, { text: "Quit " + app, shortcut: "⌘Q", action: "quit" })
    return out
}

// Fallback menus for apps without an exported menu: items send the matching shortcut (best-effort).
var generic = {
    "File": [
        { text: "New Window", shortcut: "⌘N", action: "key:ctrl+n" },
        { text: "New Tab", shortcut: "⌘T", action: "key:ctrl+t" },
        { text: "Open…", shortcut: "⌘O", action: "key:ctrl+o" },
        { separator: true },
        { text: "Close Window", shortcut: "⌘W", action: "key:ctrl+w" },
        { text: "Save", shortcut: "⌘S", action: "key:ctrl+s" },
        { separator: true },
        { text: "Print…", shortcut: "⌘P", action: "key:ctrl+p" }
    ],
    "Edit": [
        { text: "Undo", shortcut: "⌘Z", action: "key:ctrl+z" },
        { text: "Redo", shortcut: "⇧⌘Z", action: "key:ctrl+shift+z" },
        { separator: true },
        { text: "Cut", shortcut: "⌘X", action: "key:ctrl+x" },
        { text: "Copy", shortcut: "⌘C", action: "key:ctrl+c" },
        { text: "Paste", shortcut: "⌘V", action: "key:ctrl+v" },
        { text: "Select All", shortcut: "⌘A", action: "key:ctrl+a" },
        { separator: true },
        { text: "Find", shortcut: "⌘F", action: "key:ctrl+f" },
        { separator: true },
        { text: "Write with Jarvis…", shortcut: "⌥⌘J", action: "jarvis:write", icon: "sparkles" },
        { separator: true },
        { text: "Emoji & Symbols", shortcut: "fn E", disabled: true }
    ],
    "View": [
        { text: "Show Sidebar", shortcut: "⌃⌘S", disabled: true },
        { separator: true },
        { text: "Enter Full Screen", shortcut: "fn F", action: "fullscreen" }
    ],
    "Go": [
        { text: "Back", shortcut: "⌘[", action: "key:alt+left" },
        { text: "Forward", shortcut: "⌘]", action: "key:alt+right" },
        { text: "Enclosing Folder", shortcut: "⌘↑", disabled: true },
        { separator: true },
        { text: "Recents", shortcut: "⇧⌘F", action: "open:recentlyused:/", icon: "clock" },
        { text: "Documents", shortcut: "⇧⌘O", action: "open:~/Documents", icon: "doc" },
        { text: "Desktop", shortcut: "⇧⌘D", action: "open:~/Desktop", icon: "menubar.dock.rectangle" },
        { text: "Downloads", shortcut: "⌥⌘L", action: "open:~/Downloads", icon: "arrow.down.circle" },
        { text: "Home", shortcut: "⇧⌘H", action: "open:~", icon: "house" },
        { text: "Computer", shortcut: "⇧⌘C", action: "open:file:///", icon: "laptopcomputer" },
        { text: "AirDrop", shortcut: "⇧⌘R", disabled: true, icon: "airdrop" },
        { text: "Network", shortcut: "⇧⌘K", action: "open:remote:/", icon: "network" },
        { text: "iCloud Drive", shortcut: "⇧⌘I", disabled: true, icon: "icloud" },
        { text: "Shared", shortcut: "⇧⌘S", disabled: true, icon: "person.2" },
        { text: "Applications", shortcut: "⇧⌘A", action: "open:applications:/", icon: "appstore" },
        { text: "Utilities", shortcut: "⇧⌘U", disabled: true, icon: "wrench.and.screwdriver" },
        { separator: true },
        { text: "Recent Folders", submenu: true, disabled: true },
        { separator: true },
        { text: "Go to Folder…", shortcut: "⇧⌘G", disabled: true },
        { text: "Connect to Server…", shortcut: "⌘K", disabled: true }
    ],
    "Window": [
        { text: "Minimize", shortcut: "⌘M", action: "minimize" },
        { text: "Zoom", action: "zoom" },
        { separator: true },
        { text: "Move & Resize", submenu: true, disabled: true },
        { text: "Full Screen Tile", submenu: true, disabled: true },
        { separator: true },
        { text: "Bring All to Front", action: "front", disabled: true }
    ],
    "Help": [
        { text: "Search", search: true },
        { separator: true },
        { text: "Shelf Help", disabled: true }
    ]
}

// Browsers and Electron apps can't export a menu bar on Wayland (MenuKind, C++): the menus they show on a Mac, with
// the chords their Linux builds listen to.
function browserMenus(firefox) {
    return {
        "File": [
            { text: "New Tab", shortcut: "⌘T", action: "key:ctrl+t" },
            { text: "New Window", shortcut: "⌘N", action: "key:ctrl+n" },
            { text: firefox ? "New Private Window" : "New Incognito Window", shortcut: firefox ? "⇧⌘P" : "⇧⌘N",
              action: firefox ? "key:ctrl+shift+p" : "key:ctrl+shift+n" },
            { separator: true },
            { text: "Open File…", shortcut: "⌘O", action: "key:ctrl+o" },
            { text: "Open Location…", shortcut: "⌘L", action: "key:ctrl+l" },
            { separator: true },
            { text: "Close Tab", shortcut: "⌘W", action: "key:ctrl+w" },
            { text: "Close Window", shortcut: "⇧⌘W", action: "close-window" },
            { text: "Save Page As…", shortcut: "⌘S", action: "key:ctrl+s" },
            { separator: true },
            { text: "Print…", shortcut: "⌘P", action: "key:ctrl+p" }
        ],
        "Edit": generic["Edit"],
        "View": [
            { text: "Reload Page", shortcut: "⌘R", action: "key:ctrl+r" },
            { separator: true },
            { text: "Actual Size", shortcut: "⌘0", action: "key:ctrl+0" },
            { text: "Zoom In", shortcut: "⌘+", action: "key:ctrl+equal" },
            { text: "Zoom Out", shortcut: "⌘-", action: "key:ctrl+minus" },
            { separator: true },
            { text: "Enter Full Screen", shortcut: "fn F", action: "fullscreen" }
        ],
        "History": [
            { text: "Back", shortcut: "⌘[", action: "key:alt+left" },
            { text: "Forward", shortcut: "⌘]", action: "key:alt+right" },
            { separator: true },
            { text: "Reopen Closed Tab", shortcut: "⇧⌘T", action: "key:ctrl+shift+t" },
            { separator: true },
            { text: "Show All History", shortcut: "⌘Y", action: firefox ? "key:ctrl+shift+h" : "key:ctrl+h" }
        ],
        "Bookmarks": [
            { text: "Bookmark This Tab…", shortcut: "⌘D", action: "key:ctrl+d" },
            { separator: true },
            { text: firefox ? "Manage Bookmarks" : "Bookmark Manager", action: "key:ctrl+shift+o" }
        ],
        "Tools": [
            { text: "Downloads", action: firefox ? "key:ctrl+shift+y" : "key:ctrl+j" },
            { separator: true },
            { text: "Developer Tools", action: "key:ctrl+shift+i" }
        ],
        "Window": generic["Window"],
        "Help": generic["Help"]
    }
}
var electron = {
    "File": [
        { text: "New", shortcut: "⌘N", action: "key:ctrl+n" },
        { separator: true },
        { text: "Close Window", shortcut: "⌘W", action: "close-window" }
    ],
    "Edit": generic["Edit"],
    "View": [
        { text: "Reload", shortcut: "⌘R", action: "key:ctrl+r" },
        { separator: true },
        { text: "Actual Size", shortcut: "⌘0", action: "key:ctrl+0" },
        { text: "Zoom In", shortcut: "⌘+", action: "key:ctrl+shift+equal" },
        { text: "Zoom Out", shortcut: "⌘-", action: "key:ctrl+minus" },
        { separator: true },
        { text: "Enter Full Screen", shortcut: "fn F", action: "fullscreen" }
    ],
    "Window": generic["Window"],
    "Help": generic["Help"]
}
var kinds = { firefox: browserMenus(true), chromium: browserMenus(false), electron: electron }

// kind: WindowTracker.activeMenuKind ("" = generic)
function titlesFor(app, kind) {
    if (kinds[kind]) return Object.keys(kinds[kind])
    return app === "Finder" ? ["File", "Edit", "View", "Go", "Window", "Help"]
                            : ["File", "Edit", "View", "Window", "Help"]
}

// Appended to an app's own (DBusMenu) Edit menu: Write with Jarvis works on any app's selection (IDEA.md 7.3).
// Copy first: the panel reads the primary selection, then the clipboard.
var jarvisEditItems = [
    { separator: true },
    { text: "Write with Jarvis…", shortcut: "⌥⌘J", action: "jarvis:write", icon: "sparkles" }
]

function items(menu, app, user, recent, kind) {
    if (menu === "apple") return appleMenu(user, recent)
    if (menu === "app") return appMenu(app)
    return (kinds[kind] || generic)[menu] || []
}
