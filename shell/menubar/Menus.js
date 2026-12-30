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

// While Option is held some items stand for more than the front window (`alt`, MenuPanel.qml shows it in place). Goes over any
// app's menu, its own (DBusMenu) or ours. Music keeps its shortcut for the MiniPlayer (kind).
function withAlternates(items, kind) {
    if (kind === "music") return items
    const closes = items.some((i) => /^Close Window$/.test(plain(i.text)))   // then "Close" is the tab's
    return items.map((i) => {
        if (i.separator || i.submenu || i.alt) return i
        const name = plain(i.text)
        const alt = name === "Close Window" || name === "Close" && !closes ? { text: "Close All", shortcut: "⌥⌘W", action: "close-all" }
                  : name === "Minimize" ? { text: "Minimize All", shortcut: "⌥⌘M", action: "minimize-all" } : null
        return alt ? Object.assign({}, i, { alt: Object.assign(alt, { dbus: false }) }) : i
    })
}
function plain(text) { return String(text || "").replace(/&/g, "") }

// switching: a second person can log in on this computer (UserSwitch.available)
function appleMenu(user, recent, switching) {
    return [
        { text: "About This Computer", action: "about", icon: "laptopcomputer", alt: { text: "System Information…", action: "system-info" } },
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
        { text: "Lock Screen", shortcut: "⌃⌘Q", action: "lock" }
    ].concat(switching ? [{ text: "Switch User…", action: "switch-user" }] : [], [
        { text: "Log Out " + user + "…", shortcut: "⇧⌘Q", action: "logout" }
    ])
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
    ]
    if (shelfApps.indexOf(app) < 0) out.push({ separator: true }, { text: "Settings…", shortcut: "⌘,", action: "key:ctrl+comma", icon: "gearshape" })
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
        { text: "Emoji & Symbols", shortcut: "⌃⌘Space", action: "emoji" }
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

// Shelf's own apps that have no menu bar of their own: only what each of them does (tools/tests/menus.test.mjs holds every
// chord against the app's source). Finder's is the desktop's: its windows export theirs.
const closeWindow = { text: "Close Window", shortcut: "⌘W", action: "close-window" }
const windowMenu = [{ text: "Minimize", shortcut: "⌘M", action: "minimize" }, { text: "Zoom", action: "zoom" }]
const textEdit = [
    { text: "Undo", shortcut: "⌘Z", action: "key:ctrl+z" },
    { text: "Redo", shortcut: "⇧⌘Z", action: "key:ctrl+shift+z" },
    { separator: true },
    { text: "Cut", shortcut: "⌘X", action: "key:ctrl+x" },
    { text: "Copy", shortcut: "⌘C", action: "key:ctrl+c" },
    { text: "Paste", shortcut: "⌘V", action: "key:ctrl+v" },
    { text: "Select All", shortcut: "⌘A", action: "key:ctrl+a" }
]
const editEnd = [{ separator: true }, { text: "Emoji & Symbols", shortcut: "⌃⌘Space", action: "emoji" }]
const find = { text: "Find", shortcut: "⌘F", action: "key:ctrl+f" }
var own = {
    "Finder": {
        "File": [{ text: "New Finder Window", shortcut: "⌘N", action: "open:~" }],
        // what the desktop's icons answer to
        "Edit": [{ text: "Undo", shortcut: "⌘Z", action: "key:ctrl+z" }, { separator: true }, { text: "Copy", shortcut: "⌘C", action: "key:ctrl+c" },
                 { text: "Paste", shortcut: "⌘V", action: "key:ctrl+v" }, { text: "Select All", shortcut: "⌘A", action: "key:ctrl+a" }],
        "View": [],     // finderView() and finderWindows(): they depend on the desktop and on Finder's windows
        "Go": generic["Go"].filter((i) => i.separator || !i.disabled).filter((i, n, all) => !i.separator || (n + 1 < all.length && !all[n + 1].separator)),
        "Window": [],
        "Help": [{ text: "Finder Help", shortcut: "⌘?", action: "finder-help" }]
    },
    "Calculator": {
        "File": [closeWindow],
        "Edit": [{ text: "Copy", shortcut: "⌘C", action: "key:ctrl+c" }, { text: "Paste", shortcut: "⌘V", action: "key:ctrl+v" }],
        "View": [{ text: "Basic", shortcut: "⌘1", action: "key:ctrl+1" }, { text: "Scientific", shortcut: "⌘2", action: "key:ctrl+2" },
                 { text: "Programmer", shortcut: "⌘3", action: "key:ctrl+3" }, { separator: true }, { text: "Convert", shortcut: "⌥⌘C", action: "key:ctrl+alt+c" },
                 { separator: true }, { text: "History", shortcut: "⌃⌘S", action: "key:ctrl+alt+s" }],
        "Window": [windowMenu[0]]
    },
    "Activity Monitor": {
        "File": [closeWindow],
        "Edit": textEdit.concat([{ separator: true }, find], editEnd),
        "View": [{ text: "Inspect Process", shortcut: "⌘I", action: "key:ctrl+i" }, { text: "Quit Process…", shortcut: "⌥⌘Q", action: "key:ctrl+alt+q" }],
        "Window": windowMenu.concat([{ separator: true }, { text: "GPU History", shortcut: "⌘4", action: "key:ctrl+4" }])
    },
    "App Store": {
        "File": [closeWindow],
        "Edit": textEdit.concat([{ separator: true }, find], editEnd),
        "Store": [{ text: "Reload Page", shortcut: "⌘R", action: "key:ctrl+r" }, { separator: true }, { text: "Back", shortcut: "⌘[", action: "key:alt+left" }],
        "Window": windowMenu
    },
    "System Settings": {
        "File": [closeWindow],
        "Edit": textEdit.concat(editEnd),
        "View": [{ text: "Back", shortcut: "⌘[", action: "key:alt+left" }, { text: "Forward", shortcut: "⌘]", action: "key:alt+right" },
                 { separator: true }, { text: "Search", shortcut: "⌘F", action: "key:ctrl+f" }],
        "Window": windowMenu
    },
    "Jarvis": {
        "File": [{ text: "New Conversation", shortcut: "⌘N", action: "key:ctrl+n" }, { separator: true }, closeWindow],
        "Edit": textEdit.concat([{ separator: true }, find], editEnd),
        "Window": windowMenu
    }
}
// Finder's View and Window while the desktop is in front. desk = { sortBy: how the desktop's icons lie ("" = none are shown),
// sorts: [[key, name]] (Widgets.js), windows: WindowTracker.windowsOf(Finder) }. Minimize and Zoom have no window: greyed, as on macOS.
function finderView(desk) {
    const by = (desk && desk.sortBy) || ""
    return [{ text: "Sort By", submenu: true, disabled: !by, children: ((desk && desk.sorts) || []).map((s) => ({ text: s[1], checked: by === s[0], action: "desk:sort:" + s[0] })) },
            { text: "Clean Up", action: "desk:cleanup", disabled: by !== "none" }]
}
function finderWindows(desk) {
    const open = ((desk && desk.windows) || []).filter((w) => !w.closed)
    return [Object.assign({ disabled: true }, windowMenu[0]), Object.assign({ disabled: true }, windowMenu[1]), { separator: true },
            { text: "Bring All to Front", action: "activate-app:org.shelf.finder", disabled: !open.length }]
        .concat(open.length ? [{ separator: true }] : [], open.map((w) => ({ text: w.title || "Finder", action: "activate-window:" + w.uuid })))
}
// without a Settings window of their own (Terminal and TextEdit have one)
const shelfApps = Object.keys(own).concat(["Preview", "Archive Utility", "Screenshot", "Quick Look", "Setup Assistant"])

// The Music app (docs/music.md: YouTube Music or Apple Music in Zen, or Spotify's own app) exports no menus either. music.service
// says which one it is. App id org.shelf.music; YouTube Music's windows are
// "app.zen_browser.zen.org.shelf.music" when Zen is the Flatpak, so WindowTracker's ids differ from the desktop file's. `music` = Media.music: the app's own
// player, also while another one is shown. There is none before the first song.
const musicApp = "org.shelf.music"
function musicControls(music) {
    const m = music || {}
    return [{ text: m.playing ? "Pause" : "Play", action: "music:playpause", disabled: !m.available || !m.canPlayPause },
            { separator: true },
            { text: "Next", action: "music:next", disabled: !m.available || !m.canNext },
            { text: "Previous", action: "music:previous", disabled: !m.available || !m.canPrevious }]
}
// its Dock menu, as on macOS: the song, then the controls ("" = nothing to show)
function musicDock(music) {
    if (!music || !music.available || !music.title) return []
    const from = [music.artist, music.album].filter((t) => t).join(" \u2014 ")
    return [{ text: "Now Playing", disabled: true, header: true }, { text: short(music.title), disabled: true, info: true }]
        .concat(from ? [{ text: short(from), disabled: true, info: true }] : [], [{ separator: true }], musicControls(music), [{ separator: true }])
}
function short(s) { const c = Array.from(s); return c.length > 48 ? c.slice(0, 47).join("").trim() + "\u2026" : s }
// The menus of macOS's Music. `state` = MusicLink.state: what YouTube Music's page says ({} = nothing, a field that isn't
// known is missing), `mini` = the MiniPlayer is open. An item YouTube Music has nothing for is there and greyed out, like
// one of macOS's that doesn't apply; none pretends to work. Go To stands for the sidebar (macOS's View menu has none).
// Spotify's app is asked through the shortcuts of its own list (support.spotify.com, "Spotify keyboard shortcuts"); a chord is shown
// only where Cmd reaches the app as it stands there. Apple Music's page knows the commands of session/music/apple/companion/page.js.
const spotifyKeys = { "search": ["ctrl+k", "⌘K"], "shuffle": ["ctrl+s", "⌘S"], "repeat": ["ctrl+r", "⌘R"], "like": ["alt+shift+b"],
    "current-song": ["alt+shift+j"], "up-next": ["alt+shift+q"], "go:home": ["alt+shift+h"], "go:new": ["alt+shift+n"],
    "go:playlists": ["alt+shift+1"], "go:artists": ["alt+shift+3"], "go:albums": ["alt+shift+4"], "go:songs": ["alt+shift+s"] }
const appleCommands = ["search", "shuffle", "repeat", "up-next", "volume-up", "volume-down", "go:home", "go:new", "go:radio", "go:recently-added", "go:artists", "go:albums", "go:songs"]
function musicMenus(music, state, mini) {
    const service = (music && music.service) || "youtube", spotify = service === "spotify"
    const s = spotify ? {} : state || {}, line = { separator: true }
    const no = (text, shortcut) => ({ text: text, shortcut: shortcut, disabled: true })
    const sub = (text) => ({ text: text, submenu: true, disabled: true })
    const page = (text, command, shortcut) => {
        const key = spotifyKeys[command]
        return spotify ? key ? { text: text, shortcut: key[1], action: "key:" + key[0] } : no(text)
                       : { text: text, shortcut: shortcut, action: "music-page:" + command, disabled: !s.ready || (service === "apple" && !appleCommands.includes(command)) }
    }
    const ticked = (item, on) => spotify ? item : Object.assign(item, { checked: on === true, disabled: item.disabled || on === undefined })
    const library = (text, command) => Object.assign(page(text, command), s.signedIn === false ? { disabled: true } : {})
    const keys = spotify ? { "music:playpause": "Space" } : { "music:playpause": "Space", "music:next": "⌘→", "music:previous": "⌘←" }
    const mode = (text, m) => ({ text: text, checked: s.repeat === m, action: "music-repeat:" + m, disabled: s.repeat === undefined })
    const shuffle = s.shuffle === undefined ? page("Shuffle", "shuffle")   // the page can't tell: only the button itself
        : { text: "Shuffle", submenu: true, children: [{ text: "On", checked: s.shuffle, action: "music-shuffle:on" }, { text: "Off", checked: !s.shuffle, action: "music-shuffle:off" }] }
    return {
        "File": [sub("New"), no("Open Stream URL…"), line, { text: "Close Window", shortcut: "⌘W", action: "music-close" }, line,
                 sub("Library"), no("Import…", "⌘O"), no("Burn Playlist to Disc…"), line, sub("Share"), line, no("Print…", "⌘P")],
        "Edit": textEdit.slice(0, -1).concat([no("Delete"), textEdit[textEdit.length - 1], no("Deselect All", "⇧⌘A"), line, page("Find", "search", "⌘F")], jarvisEditItems),
        "Song": [no("Add to Library"), sub("Add to Playlist"), line, no("Play Next"), no("Add to Queue"), no("Create Station"), line,
                 ticked(page("Favorite", "like"), s.liked), no("Suggest Less"), line, no("Get Info", "⌘I"), no("Show in Library"), no("Show in Finder", "⇧⌘R"), line,
                 no("Download"), no("Delete from Library", "⌘⌫")],
        "View": [{ text: "Go To", submenu: true, disabled: !s.ready && !spotify, children: [
                     page("Home", "go:home"), page("New", "go:new"), page("Radio", "go:radio"), line,
                     library("Recently Added", "go:recently-added"), library("Artists", "go:artists"), library("Albums", "go:albums"), library("Songs", "go:songs"), line,
                     library("Playlists", "go:playlists")] }, line,
                 ticked(page("Show Lyrics", "lyrics"), s.lyrics), ticked(page("Show Up Next", "up-next", "⌘U"), s.upNext), line,
                 sub("Sort By"), no("Show View Options", "⌘J"), no("Show Status Bar", "⌘/"), line,
                 { text: "Enter Full Screen", shortcut: "fn F", action: "fullscreen" }],
        "Controls": musicControls(music).map((i) => i.action ? Object.assign(i, { shortcut: keys[i.action] }) : i)
                 .concat([page("Go to Current Song", "current-song", "⌘L"), line,
                          page("Increase Volume", "volume-up", "⌘↑"), page("Decrease Volume", "volume-down", "⌘↓"), line, shuffle,
                          spotify ? page("Repeat", "repeat") : { text: "Repeat", submenu: true, disabled: s.repeat === undefined, children: [mode("Off", "off"), mode("All", "all"), mode("One", "one")] }]),
        "Account": [{ text: "Sign In…", action: "music-app:sign-in", disabled: s.signedIn !== false }, line,
                    no("Account Settings…"), sub("Authorizations"), line, no("Check for Available Downloads…")],
        "Window": windowMenu.concat([line, { text: mini ? "Switch from MiniPlayer" : "Switch to MiniPlayer", shortcut: "⌥⌘M", action: "music-mini" },
                                     ticked(page("Full Screen Player", "full-player", "⇧⌘F"), s.fullPlayer), no("Equalizer", "⌥⌘E"), line,
                                     { text: "Music", action: "music-show" }, line, no("Bring All to Front")]),
        "Help": [generic["Help"][0], line, no("Music Help")]
    }
}
function musicAppMenu(music) {
    const service = (music && music.service) || "youtube"   // Spotify has settings of its own (Cmd+,), Apple's player has none to open
    return appMenu("Music").map((i) => i.text === "Settings\u2026" ? service === "spotify" ? i : service === "apple" ? Object.assign({}, i, { disabled: true }) : { text: "Lyrics and Themes\u2026", shortcut: "⌘,", action: "music-lyrics", icon: "gearshape" }
                                     : i.action === "quit" ? Object.assign({}, i, { action: "music-quit" }   /* its lyrics window too */) : i)
}

// kind: WindowTracker.activeMenuKind ("" = generic)
function titlesFor(app, kind) {
    if (kind === "music") return Object.keys(musicMenus())
    if (kinds[kind]) return Object.keys(kinds[kind])
    return own[app] ? Object.keys(own[app]) : ["File", "Edit", "View", "Window", "Help"]
}

// Appended to an app's own (DBusMenu) Edit menu: Write with Jarvis works on any app's selection (IDEA.md 7.3).
// Copy first: the panel reads the primary selection, then the clipboard.
var jarvisEditItems = [
    { separator: true },
    { text: "Write with Jarvis…", shortcut: "⌥⌘J", action: "jarvis:write", icon: "sparkles" }
]
// macOS puts Emoji & Symbols into every app's Edit menu; Shelf's own have it already
function withEditItems(items) {
    return items.concat(jarvisEditItems, items.some((i) => /^Emoji\s+Symbols$/.test(plain(i.text))) ? [] : [editEnd[1]])
}

// The menu bar's user item. SDDM can't be told whom to ask for, so another person's name leads to the same login window.
function usersMenu(users) {
    return users.map((u) => u.current ? { text: u.name, checked: true, disabled: true } : { text: u.name, checked: false, action: "switch-user" })
        .concat([{ separator: true }, { text: "Login Window\u2026", action: "switch-user" },
                 { separator: true }, { text: "Users & Groups Settings\u2026", action: "users-settings" }])
}

function inputMenu(sources) {
    return sources.map((s, i) => ({ text: s.name, checked: s.current, action: "input:" + i }))
        .concat([{ separator: true }, { text: "Show Emoji & Symbols", action: "emoji" }, { separator: true }, { text: "Open Keyboard Settings\u2026", action: "keyboard-settings" }])
}

function items(menu, app, user, recent, kind, music, switching, link, mini, desk) {
    if (menu === "apple") return appleMenu(user, recent, switching)
    if (kind === "music") return menu === "app" ? musicAppMenu(music) : musicMenus(music, link, mini)[menu] || []
    if (menu === "app") return appMenu(app)
    if (app === "Finder" && !kinds[kind]) {
        if (menu === "View") return finderView(desk)
        if (menu === "Window") return finderWindows(desk)
    }
    return (kinds[kind] || own[app] || generic)[menu] || []
}
