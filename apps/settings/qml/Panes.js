.pragma library
// System Settings panes in Golden Gate's sidebar order; `section` starts a new block (13 pt gap). `file` is the
// pane's QML; GenericPane shows the disabled stand-ins for settings Shelf can't change yet.
var panes = [
    { id: "wifi", title: "Wi-Fi", icon: "wifi", tint: "blue", section: 0, file: "WifiPane.qml", keywords: "wireless network internet wlan ssid" },
    { id: "bluetooth", title: "Bluetooth", icon: "bluetooth", tint: "blue", section: 0, file: "BluetoothPane.qml", keywords: "devices headphones keyboard mouse pair" },
    { id: "network", title: "Network", icon: "globe", tint: "blue", section: 0, file: "NetworkPane.qml", keywords: "ethernet ip address firewall vpn internet" },
    { id: "battery", title: "Battery", icon: "battery.100", tint: "green", section: 0, file: "BatteryPane.qml", keywords: "power energy charge", needsBattery: true },
    { id: "general", title: "General", icon: "gearshape", tint: "grey", section: 1, file: "GeneralPane.qml", hero: true, keywords: "about software update storage date time language region login items" },
    { id: "accessibility", title: "Accessibility", icon: "accessibility", tint: "blue", section: 1, file: "GenericPane.qml", keywords: "zoom voiceover reduce motion transparency contrast" },
    { id: "appearance", title: "Appearance", icon: "circle.lefthalf.filled", tint: "black", section: 1, file: "AppearancePane.qml", keywords: "dark light mode auto accent colour color theme liquid glass icon widget style highlight" },
    { id: "jarvis", title: "Jarvis", icon: "jarvis", tint: "indigo", section: 1, file: "JarvisPane.qml", keywords: "siri assistant ai claude opus api key spend cap personality ask" },
    { id: "desktop-dock", title: "Desktop & Dock", icon: "menubar.dock.rectangle", tint: "black", section: 1, file: "DesktopDockPane.qml", keywords: "dock size magnification position stacks downloads minimise minimize stage manager" },
    { id: "displays", title: "Displays", icon: "sun.max", tint: "blue", section: 1, file: "DisplaysPane.qml", keywords: "resolution brightness screen monitor night shift refresh rate" },
    { id: "menubar", title: "Menu Bar", icon: "switch.2", tint: "grey", section: 1, file: "MenuBarPane.qml", keywords: "battery percentage background clock control center status" },
    { id: "spotlight", title: "Spotlight", icon: "magnifyingglass", tint: "grey", section: 1, file: "GenericPane.qml", keywords: "search results" },
    { id: "wallpaper", title: "Wallpaper", icon: "camera.macro", tint: "cyan", section: 1, file: "WallpaperPane.qml", keywords: "background desktop picture photo dynamic" },
    { id: "notifications", title: "Notifications", icon: "bell.badge.fill", tint: "red", section: 2, file: "NotificationsPane.qml", keywords: "alerts banners badges previews" },
    { id: "sound", title: "Sound", icon: "speaker.wave.3.fill", tint: "pink", section: 2, file: "SoundPane.qml", keywords: "volume output input alert mute speakers" },
    { id: "focus", title: "Focus", icon: "moon.fill", tint: "indigo", section: 2, file: "GenericPane.qml", keywords: "do not disturb sleep" },
    { id: "lock-screen", title: "Lock Screen", icon: "lock.fill", tint: "black", section: 3, file: "LockScreenPane.qml", keywords: "screen saver password sleep login window message clock" },
    { id: "privacy", title: "Privacy & Security", icon: "hand.raised.fill", tint: "blue", section: 3, file: "GenericPane.qml", keywords: "permissions location camera microphone firewall" },
    { id: "users", title: "Users & Groups", icon: "person.2.fill", tint: "blue", section: 3, file: "GenericPane.qml", keywords: "account login password admin" },
    { id: "keyboard", title: "Keyboard", icon: "keyboard", tint: "grey", section: 4, file: "KeyboardPane.qml", keywords: "shortcuts key repeat layout input sources typing" }
]

// Sub-panes (back button returns to the parent)
var subpanes = {
    "general/about": { title: "About", file: "AboutPane.qml", parent: "general" },
    "general/storage": { title: "Storage", file: "StoragePane.qml", parent: "general" },
    "general/datetime": { title: "Date & Time", file: "DateTimePane.qml", parent: "general" },
    "general/language": { title: "Language & Region", file: "LanguagePane.qml", parent: "general" },
    "wallpaper/clock": { title: "Clock Appearance", file: "ClockAppearancePane.qml", parent: "wallpaper" }
}

function find(id) {
    for (var i = 0; i < panes.length; ++i)
        if (panes[i].id === id)
            return panes[i]
    var s = subpanes[id]
    if (s)
        return { id: id, title: s.title, file: s.file, parent: s.parent, hero: false }
    return null
}

// Sidebar rows for a search query; gap marks the first row of a new block.
function filter(query, hasBattery) {
    var q = (query || "").trim().toLowerCase()
    var out = []
    var lastSection = -1
    for (var i = 0; i < panes.length; ++i) {
        var p = panes[i]
        if (p.needsBattery && !hasBattery)
            continue
        if (q !== "" && p.title.toLowerCase().indexOf(q) < 0 && p.keywords.indexOf(q) < 0)
            continue
        out.push({ id: p.id, title: p.title, icon: p.icon, tint: p.tint,
                   gap: q === "" && lastSection >= 0 && p.section !== lastSection })
        lastSection = p.section
    }
    return out
}
