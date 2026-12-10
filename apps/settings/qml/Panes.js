.pragma library
// System Settings panes in Golden Gate's sidebar order; `section` starts a new block (13 pt gap). `file` is the
// pane's QML. needsBattery / needsTouchpad panes are listed only when the hardware is there.
var panes = [
    { id: "wifi", title: "Wi-Fi", icon: "wifi", tint: "blue", section: 0, file: "WifiPane.qml", keywords: "wireless network internet wlan ssid" },
    { id: "bluetooth", title: "Bluetooth", icon: "bluetooth", tint: "blue", section: 0, file: "BluetoothPane.qml", keywords: "devices headphones keyboard mouse pair" },
    { id: "network", title: "Network", icon: "globe", tint: "blue", section: 0, file: "NetworkPane.qml", keywords: "ethernet ip address firewall vpn internet" },
    { id: "battery", title: "Battery", icon: "battery.100", tint: "green", section: 0, file: "BatteryPane.qml", keywords: "power energy charge", needsBattery: true },
    { id: "general", title: "General", icon: "gearshape", tint: "grey", section: 1, file: "GeneralPane.qml", hero: true, keywords: "about software update storage date time language region login items" },
    { id: "accessibility", title: "Accessibility", icon: "accessibility", tint: "blue", section: 1, file: "AccessibilityPane.qml", keywords: "zoom voiceover reduce motion transparency contrast pointer cursor size" },
    { id: "appearance", title: "Appearance", icon: "circle.lefthalf.filled", tint: "black", section: 1, file: "AppearancePane.qml", keywords: "dark light mode auto accent colour color theme liquid glass icon widget style highlight" },
    { id: "jarvis", title: "Jarvis", icon: "jarvis", tint: "indigo", section: 1, file: "JarvisPane.qml", keywords: "siri assistant ai claude opus api key spend cap personality ask" },
    { id: "desktop-dock", title: "Desktop & Dock", icon: "menubar.dock.rectangle", tint: "black", section: 1, file: "DesktopDockPane.qml", keywords: "dock size magnification position stacks downloads minimise minimize stage manager" },
    { id: "displays", title: "Displays", icon: "sun.max", tint: "blue", section: 1, file: "DisplaysPane.qml", keywords: "resolution brightness screen monitor night shift refresh rate" },
    { id: "menubar", title: "Menu Bar", icon: "switch.2", tint: "grey", section: 1, file: "MenuBarPane.qml", keywords: "battery percentage background clock control center status controls gallery" },
    { id: "spotlight", title: "Spotlight", icon: "magnifyingglass", tint: "grey", section: 1, file: "SpotlightPane.qml", keywords: "search results baloo index files shortcut" },
    { id: "wallpaper", title: "Wallpaper", icon: "camera.macro", tint: "cyan", section: 1, file: "WallpaperPane.qml", keywords: "background desktop picture photo dynamic" },
    { id: "notifications", title: "Notifications", icon: "bell.badge.fill", tint: "red", section: 2, file: "NotificationsPane.qml", keywords: "alerts banners badges previews" },
    { id: "sound", title: "Sound", icon: "speaker.wave.3.fill", tint: "pink", section: 2, file: "SoundPane.qml", keywords: "volume output input alert mute speakers" },
    { id: "focus", title: "Focus", icon: "moon.fill", tint: "indigo", section: 2, file: "FocusPane.qml", keywords: "do not disturb sleep schedule" },
    { id: "lock-screen", title: "Lock Screen", icon: "lock.fill", tint: "black", section: 3, file: "LockScreenPane.qml", keywords: "screen saver password sleep login window message clock" },
    { id: "privacy", title: "Privacy & Security", icon: "hand.raised.fill", tint: "blue", section: 3, file: "PrivacyPane.qml", keywords: "permissions location camera microphone firewall encryption filevault luks screen recording" },
    { id: "users", title: "Users & Groups", icon: "person.2.fill", tint: "blue", section: 3, file: "UsersPane.qml", keywords: "account login password admin automatic" },
    { id: "keyboard", title: "Keyboard", icon: "keyboard", tint: "grey", section: 4, file: "KeyboardPane.qml", keywords: "shortcuts key repeat layout input sources typing" },
    { id: "mouse", title: "Mouse", icon: "computermouse.fill", tint: "grey", section: 4, file: "MousePane.qml", keywords: "tracking speed natural scrolling secondary click double-click pointer acceleration" },
    { id: "trackpad", title: "Trackpad", icon: "rectangle.and.hand.point.up.left.fill", tint: "grey", section: 4, file: "TrackpadPane.qml", keywords: "tap to click gestures tracking scrolling touchpad", needsTouchpad: true }
]

// Sub-panes (back button returns to the parent)
var subpanes = {
    "general/about": { title: "About", file: "AboutPane.qml", parent: "general" },
    "general/storage": { title: "Storage", file: "StoragePane.qml", parent: "general" },
    "general/datetime": { title: "Date & Time", file: "DateTimePane.qml", parent: "general" },
    "general/language": { title: "Language & Region", file: "LanguagePane.qml", parent: "general" },
    "wallpaper/clock": { title: "Clock Appearance", file: "ClockAppearancePane.qml", parent: "wallpaper" },
    "accessibility/display": { title: "Display", file: "AccessibilityDisplayPane.qml", parent: "accessibility" },
    "accessibility/motion": { title: "Motion", file: "AccessibilityMotionPane.qml", parent: "accessibility" },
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
    return null
}

// Sidebar rows for a search query; gap marks the first row of a new block.
function filter(query, hasBattery, hasTouchpad) {
    var q = (query || "").trim().toLowerCase()
    var out = []
    var lastSection = -1
    for (var i = 0; i < panes.length; ++i) {
        var p = panes[i]
        if ((p.needsBattery && !hasBattery) || (p.needsTouchpad && !hasTouchpad))
            continue
        if (q !== "" && p.title.toLowerCase().indexOf(q) < 0 && p.keywords.indexOf(q) < 0)
            continue
        out.push({ id: p.id, title: p.title, icon: p.icon, tint: p.tint,
                   gap: q === "" && lastSection >= 0 && p.section !== lastSection })
        lastSection = p.section
    }
    return out
}

// Every pane and sub-pane id (the --tour smoke test opens each one)
function allIds() {
    const ids = panes.map(function (p) { return p.id })
    for (const k in subpanes)
        ids.push(k)
    ids.push(appPrefix + "org.shelf.finder")   // an app that never notified: defaults
    return ids
}
