.pragma library
// Static menus until the DBusMenu/appmenu bridge lands (IDEA.md 5.1). Golden Gate: text-only items
// (icons removed, HIG menus 2026), shortcuts right-aligned with ⌘⌥⇧⌃ glyphs.
// item: { text, shortcut, action, disabled, separator, submenu }

function appleMenu(user) {
    return [
        { text: "About This Computer", action: "about" },
        { separator: true },
        { text: "System Settings…", action: "launch:org.shelf.settings" },
        { text: "App Store…", action: "launch:org.shelf.appstore" },
        { separator: true },
        { text: "Recent Items", submenu: true, disabled: true },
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

// Synthesized app-name menu for every app (IDEA.md 5.1).
function appMenu(app) {
    return [
        { text: "About " + app, action: "about-app" },
        { separator: true },
        { text: "Settings…", shortcut: "⌘,", action: "key:ctrl+comma" },
        { separator: true },
        { text: "Services", submenu: true, disabled: true },
        { separator: true },
        { text: "Hide " + app, shortcut: "⌘H", action: "hide" },
        { text: "Hide Others", shortcut: "⌥⌘H", action: "hide-others" },
        { text: "Show All", action: "show-all", disabled: true },
        { separator: true },
        { text: "Quit " + app, shortcut: "⌘Q", action: "quit", disabled: app === "Finder" }
    ]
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
        { separator: true },
        { text: "Recents", shortcut: "⇧⌘F", disabled: true },
        { text: "Documents", shortcut: "⇧⌘O", disabled: true },
        { text: "Desktop", shortcut: "⇧⌘D", disabled: true },
        { text: "Downloads", shortcut: "⌥⌘L", disabled: true },
        { text: "Home", shortcut: "⇧⌘H", disabled: true },
        { text: "Applications", shortcut: "⇧⌘A", disabled: true },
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

function titlesFor(app) {
    return app === "Finder" ? ["File", "Edit", "View", "Go", "Window", "Help"]
                            : ["File", "Edit", "View", "Window", "Help"]
}

function items(menu, app, user) {
    if (menu === "apple") return appleMenu(user)
    if (menu === "app") return appMenu(app)
    return generic[menu] || []
}
