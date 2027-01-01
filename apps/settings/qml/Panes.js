.pragma library
// System Settings panes in Golden Gate's sidebar order; `section` starts a new block (13 pt gap). `file` is the
// pane's QML. needsBattery / needsTouchpad panes are listed only when the hardware is there.
var panes = [
    { id: "wifi", title: "Wi-Fi", icon: "wifi", tint: "blue", section: 0, file: "WifiPane.qml", keywords: "wireless network internet wlan ssid" },
    { id: "bluetooth", title: "Bluetooth", icon: "bluetooth", tint: "blue", section: 0, file: "BluetoothPane.qml", keywords: "devices headphones keyboard mouse pair" },
    { id: "network", title: "Network", icon: "globe", tint: "blue", section: 0, file: "NetworkPane.qml", keywords: "ethernet ip address firewall vpn internet" },
    { id: "battery", title: "Battery", icon: "battery.100", tint: "green", section: 0, file: "BatteryPane.qml", keywords: "power energy charge", needsBattery: true },
    { id: "general", title: "General", icon: "gearshape", tint: "grey", section: 1, file: "GeneralPane.qml", hero: true, keywords: "about software update sharing startup disk storage date time language region login items phone android continuity airdrop handoff" },
    { id: "accessibility", title: "Accessibility", icon: "accessibility", tint: "blue", section: 1, file: "AccessibilityPane.qml", keywords: "zoom voiceover reduce motion transparency contrast pointer cursor size" },
    { id: "appearance", title: "Appearance", icon: "circle.lefthalf.filled", tint: "black", section: 1, file: "AppearancePane.qml", keywords: "dark light mode auto accent colour color theme liquid glass icon widget style highlight" },
    { id: "jarvis", title: "Jarvis", icon: "jarvis", tint: "indigo", section: 1, file: "JarvisPane.qml", keywords: "siri assistant ai claude opus api key spend cap personality ask" },
    { id: "desktop-dock", title: "Desktop & Dock", icon: "menubar.dock.rectangle", tint: "black", section: 1, file: "DesktopDockPane.qml", keywords: "dock size magnification position stacks downloads minimise minimize stage manager" },
    { id: "displays", title: "Displays", icon: "sun.max", tint: "blue", section: 1, file: "DisplaysPane.qml", keywords: "resolution brightness screen monitor night shift refresh rate" },
    { id: "menubar", title: "Menu Bar", icon: "switch.2", tint: "grey", section: 1, file: "MenuBarPane.qml", keywords: "battery percentage background clock control center status controls gallery" },
    { id: "spotlight", title: "Spotlight", icon: "magnifyingglass", tint: "grey", section: 1, file: "SpotlightPane.qml", keywords: "search results baloo index files shortcut" },
    { id: "wallpaper", title: "Wallpaper", icon: "camera.macro", tint: "cyan", section: 1, file: "WallpaperPane.qml", keywords: "background desktop picture photo dynamic screen saver" },
    { id: "notifications", title: "Notifications", icon: "bell.badge.fill", tint: "red", section: 2, file: "NotificationsPane.qml", keywords: "alerts banners badges previews" },
    { id: "sound", title: "Sound", icon: "speaker.wave.3.fill", tint: "pink", section: 2, file: "SoundPane.qml", keywords: "volume output input alert mute speakers" },
    { id: "focus", title: "Focus", icon: "moon.fill", tint: "indigo", section: 2, file: "FocusPane.qml", keywords: "do not disturb sleep schedule work study allowed apps mode" },
    { id: "lock-screen", title: "Lock Screen", icon: "lock.fill", tint: "black", section: 3, file: "LockScreenPane.qml", keywords: "screen saver password sleep login window message clock" },
    { id: "privacy", title: "Privacy & Security", icon: "hand.raised.fill", tint: "blue", section: 3, file: "PrivacyPane.qml", keywords: "permissions location camera microphone firewall encryption filevault luks screen recording" },
    { id: "users", title: "Users & Groups", icon: "person.2.fill", tint: "blue", section: 3, file: "UsersPane.qml", keywords: "account login password admin automatic" },
    { id: "keyboard", title: "Keyboard", icon: "keyboard", tint: "grey", section: 4, file: "KeyboardPane.qml", keywords: "shortcuts key repeat layout input sources typing spelling autocorrect smart quotes dashes capitals accents dictionary" },
    { id: "mouse", title: "Mouse", icon: "computermouse.fill", tint: "grey", section: 4, file: "MousePane.qml", keywords: "tracking speed natural scrolling secondary click double-click pointer acceleration" },
    { id: "printers", title: "Printers & Scanners", icon: "printer.fill", tint: "grey", section: 4, file: "PrintersPane.qml", keywords: "print scan cups queue default printer" },
    { id: "trackpad", title: "Trackpad", icon: "rectangle.and.hand.point.up.left.fill", tint: "grey", section: 4, file: "TrackpadPane.qml", keywords: "tap to click gestures tracking scrolling touchpad", needsTouchpad: true }
]

// Sub-panes (back button returns to the parent)
var subpanes = {
    "general/about": { title: "About", file: "AboutPane.qml", parent: "general" },
    "network/vpn": { title: "VPN", file: "VpnPane.qml", parent: "network" },
    "general/storage": { title: "Storage", file: "StoragePane.qml", parent: "general" },
    "general/datetime": { title: "Date & Time", file: "DateTimePane.qml", parent: "general" },
    "general/language": { title: "Language & Region", file: "LanguagePane.qml", parent: "general" },
    "general/update": { title: "Software Update", file: "SoftwareUpdatePane.qml", parent: "general" },
    "general/login": { title: "Login Items & Extensions", file: "LoginItemsPane.qml", parent: "general" },
    "general/sharing": { title: "Sharing", file: "SharingPane.qml", parent: "general" },
    "general/startup": { title: "Startup Disk", file: "StartupDiskPane.qml", parent: "general" },
    "wallpaper/screen-saver": { title: "Screen Saver", file: "ScreenSaverPane.qml", parent: "wallpaper" },
    "wallpaper/clock": { title: "Clock Appearance", file: "ClockAppearancePane.qml", parent: "wallpaper" },
    "accessibility/display": { title: "Display", file: "AccessibilityDisplayPane.qml", parent: "accessibility" },
    "accessibility/motion": { title: "Motion", file: "AccessibilityMotionPane.qml", parent: "accessibility" },
    "accessibility/voiceover": { title: "VoiceOver", file: "VoiceOverPane.qml", parent: "accessibility" },
    "accessibility/speak": { title: "Read & Speak", file: "SpeakPane.qml", parent: "accessibility" },
    "accessibility/zoom": { title: "Zoom", file: "AccessibilityZoomPane.qml", parent: "accessibility" },
    "focus/dnd": { title: "Do Not Disturb", file: "FocusDndPane.qml", parent: "focus" },
    "privacy/location": { title: "Location Services", file: "PrivacyListPane.qml", parent: "privacy" },
    "privacy/camera": { title: "Camera", file: "PrivacyListPane.qml", parent: "privacy" },
    "privacy/microphone": { title: "Microphone", file: "PrivacyListPane.qml", parent: "privacy" },
    "privacy/screenshot": { title: "Screen & System Audio Recording", file: "PrivacyListPane.qml", parent: "privacy" },
    "privacy/background": { title: "Allow in the Background", file: "PrivacyListPane.qml", parent: "privacy" },
    "mouse/advanced": { title: "Advanced", file: "MouseAdvancedPane.qml", parent: "mouse" },
    "keyboard/shortcuts": { title: "Keyboard Shortcuts", file: "KeyboardShortcutsPane.qml", parent: "keyboard" },
    "displays/nightshift": { title: "Night Shift", file: "NightShiftPane.qml", parent: "displays" }
}

// Settings > Notifications > <app>: "notifications/app/<key>"; the Notifications pane records each app's display
// name here before opening it (the title bar shows it)
var appTitles = {}
var appPrefix = "notifications/app/"
// Settings > Focus > <custom mode>: "focus/mode/<id>", titled like the apps above
var focusTitles = {}
var focusPrefix = "focus/mode/"

// PopupButton options for the full hours, plus `also` when it was set to something in between
function hours(also, format) {
    var out = []
    for (var h = 0; h < 24; ++h)
        out.push({ value: (h < 10 ? "0" : "") + h + ":00", text: Qt.formatTime(new Date(2000, 0, 1, h, 0), format) })
    if (also && !out.some(function (o) { return o.value === also }))
        out.push({ value: also, text: also })
    return out
}

function find(id) {
    for (var i = 0; i < panes.length; ++i)
        if (panes[i].id === id)
            return panes[i]
    var s = subpanes[id]
    if (s)
        return { id: id, title: s.title, file: s.file, parent: s.parent, hero: false }
    if (id.indexOf(appPrefix) === 0 && id.length > appPrefix.length) {
        var key = id.slice(appPrefix.length)
        return { id: id, title: appTitles[key] || key, file: "NotificationAppPane.qml", parent: "notifications", hero: false }
    }
    if (id.indexOf(focusPrefix) === 0 && id.length > focusPrefix.length)
        return { id: id, title: focusTitles[id.slice(focusPrefix.length)] || "Focus", file: "FocusModePane.qml", parent: "focus", hero: false }
    return null
}

// Sidebar rows for a search query: the matching panes, then the settings inside panes (sub: true) under the pane they are
// in. gap marks the first row of a new block.
// gone: ids of panes whose hardware isn't in this computer ("wifi", "bluetooth")
function filter(query, hasBattery, hasTouchpad, index, gone) {
    var q = (query || "").trim().toLowerCase()
    var out = []
    var lastSection = -1
    var hits = index ? settings(index, q, hasBattery, hasTouchpad, 40, gone) : []
    for (var i = 0; i < panes.length; ++i) {
        var p = panes[i]
        if (!shown(p.id, hasBattery, hasTouchpad, gone))
            continue
        var inside = hits.filter(function (h) { return h.pane.split("/")[0] === p.id })
        if (q !== "" && !inside.length && p.title.toLowerCase().indexOf(q) < 0 && p.keywords.indexOf(q) < 0)
            continue
        var own = q === "" ? 0 : 10 * score(p.title, q)
        var best = inside.reduce(function (m, h) { return Math.max(m, h.score) }, own)
        out.push({ order: best, rows: [{ id: p.id, title: p.title, icon: p.icon, tint: p.tint, sub: false,
                   gap: q === "" && lastSection >= 0 && p.section !== lastSection }].concat(inside.map(function (h) {
                   return { id: h.id, title: h.label, icon: "", tint: "", sub: true, gap: false } })) })
        lastSection = p.section
    }
    if (q !== "")
        out.sort(function (a, b) { return b.order - a.order })
    return out.reduce(function (l, g) { return l.concat(g.rows) }, [])
}

// "pane#Label": a setting inside a pane (search results, deep links)
function split(id) {
    id = String(id).replace(/^x-shelf-settings:(\/\/)?/, "").replace(/\/$/, "")
    var i = id.indexOf("#")
    var label = i < 0 ? "" : id.slice(i + 1)
    try { label = decodeURIComponent(label) } catch (e) { }   // a label with a bare % in it
    return { pane: i < 0 ? id : id.slice(0, i), label: label }
}

// 3 = the text starts with the query, 2 = every word of the query starts a word in it, 1 = it is somewhere inside, 0 = no
function score(text, q) {
    text = text.toLowerCase()
    if (text.indexOf(q) === 0) return 3
    var words = text.split(/[^a-z0-9\u00c0-\uffff]+/)
    if (q.split(/\s+/).every(function (p) { return words.some(function (w) { return w.indexOf(p) === 0 }) })) return 2
    return text.indexOf(q) >= 0 ? 1 : 0
}

function shown(paneId, hasBattery, hasTouchpad, gone) {
    var top = paneId.split("/")[0]
    if (gone && gone.indexOf(top) >= 0)
        return false
    for (var i = 0; i < panes.length; ++i)
        if (panes[i].id === top)
            return !(panes[i].needsBattery && !hasBattery) && !(panes[i].needsTouchpad && !hasTouchpad)
    return false
}

// Settings (rows is SearchIndex.js's list) and sub-panes that match, best first: { id: "pane#Label", pane, label, where }
function settings(rows, query, hasBattery, hasTouchpad, limit, gone) {
    var q = (query || "").trim().toLowerCase(), out = []
    if (q.length < 2)
        return out
    for (var id in subpanes) {
        var t = score(subpanes[id].title, q)
        if (t && shown(id, hasBattery, hasTouchpad, gone))
            out.push({ id: id, pane: id, label: subpanes[id].title, where: find(subpanes[id].parent).title, score: 10 * t + 1 })
    }
    for (var i = 0; i < rows.length; ++i) {
        var r = rows[i]
        var s = 10 * score(r.label, q) || (score(r.words, q) >= 2 || score(r.section, q) >= 2 ? 1 : 0)
        if (!s || !shown(r.pane, hasBattery, hasTouchpad, gone))
            continue
        if (out.some(function (o) { return o.label === r.label && find(o.pane).parent === r.pane }))
            continue   // the row that only opens a sub-pane already listed
        out.push({ id: r.pane + "#" + r.label, pane: r.pane, label: r.label.replace(/:$/, ""), where: find(r.pane).title, score: s })
    }
    out.sort(function (a, b) { return b.score - a.score })
    return out.slice(0, limit)
}

// Every pane and sub-pane id (the --tour smoke test opens each one)
function allIds() {
    const ids = panes.map(function (p) { return p.id })
    for (const k in subpanes)
        ids.push(k)
    ids.push(appPrefix + "org.shelf.finder")   // an app that never notified: defaults
    ids.push(focusPrefix + "work", focusPrefix + "gone")   // settings-smoke.sh seeds "work"; the other doesn't exist
    return ids
}
