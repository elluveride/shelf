.pragma library
// Spotlight's Actions scope (IDEA.md 5.4): the system actions, their search words, and the matching. Running one is
// SystemActions.qml's job. { id, name, symbol, detail, words }; names with an on/off state are resolved by title().

var catalog = [
    { id: "darkmode", name: "Turn On Dark Mode", off: "Turn Off Dark Mode", symbol: "circle.lefthalf.filled", detail: "Appearance", words: "toggle light appearance theme night" },
    { id: "dnd", name: "Turn On Do Not Disturb", off: "Turn Off Do Not Disturb", symbol: "moon.fill", detail: "Focus", words: "toggle focus silence notifications quiet" },
    { id: "mute", name: "Mute Sound", off: "Unmute Sound", symbol: "speaker.slash.fill", detail: "Sound", words: "toggle volume audio silence" },
    { id: "wifi", name: "Turn On Wi-Fi", off: "Turn Off Wi-Fi", symbol: "wifi", detail: "Wi-Fi", words: "toggle wireless network internet wifi" },
    { id: "bluetooth", name: "Turn On Bluetooth", off: "Turn Off Bluetooth", symbol: "bluetooth", detail: "Bluetooth", words: "toggle wireless headphones" },
    { id: "hidedock", name: "Turn On Dock Hiding", off: "Turn Off Dock Hiding", symbol: "menubar.dock.rectangle", detail: "Desktop & Dock", words: "toggle autohide automatically hide show" },
    { id: "screenshot", name: "Take Screenshot", symbol: "camera.viewfinder", detail: "Screenshot", words: "capture screen picture grab" },
    { id: "screenshot-area", name: "Screenshot Selected Portion", symbol: "rectangle.dashed", detail: "Screenshot", words: "capture area region selection snip" },
    { id: "screenshot-tools", name: "Open Screenshot Toolbar", symbol: "camera.viewfinder", detail: "Screenshot", words: "capture record options timer" },
    { id: "mission-control", name: "Show Mission Control", symbol: "rectangle.on.rectangle", detail: "Desktop & Dock", words: "windows overview expose spaces" },
    { id: "desktop", name: "Show Desktop", symbol: "macwindow.on.rectangle", detail: "Desktop & Dock", words: "reveal hide windows" },
    { id: "edit-widgets", name: "Edit Widgets", symbol: "square.grid.2x2", detail: "Desktop", words: "add widget gallery" },
    { id: "lock", name: "Lock Screen", symbol: "lock.fill", detail: "System", words: "secure away" },
    { id: "sleep", name: "Sleep", symbol: "moon.stars.fill", detail: "System", words: "suspend standby" },
    { id: "restart", name: "Restart\u2026", symbol: "arrow.clockwise", detail: "System", words: "reboot" },
    { id: "shutdown", name: "Shut Down\u2026", symbol: "power", detail: "System", words: "power off turn off" },
    { id: "logout", name: "Log Out\u2026", symbol: "person.crop.circle.fill", detail: "System", words: "sign out leave session" },
    { id: "forcequit", name: "Force Quit Applications\u2026", symbol: "xmark.circle.fill", detail: "System", words: "kill frozen not responding" },
    { id: "empty-trash", name: "Empty Trash\u2026", symbol: "trash", detail: "Finder", words: "delete erase bin" },
    { id: "clear-clipboard", name: "Clear Clipboard History", symbol: "doc.on.clipboard", detail: "Clipboard", words: "erase forget copied" }
]

function title(a, on) { return on && a.off ? a.off : a.name }

// how well `text` answers `q`: 3 starts with it, 2 a word starts with it, 1 every query word starts a word, 0 no
function match(text, q) {
    const t = text.toLowerCase()
    if (t.startsWith(q)) return 3
    const words = t.split(/[^a-z0-9]+/)
    if (words.some((w) => w.startsWith(q))) return 2
    const parts = q.split(/\s+/).filter((p) => p)
    return parts.length > 1 && parts.every((p) => words.some((w) => w.startsWith(p))) ? 1 : 0
}

// states: { darkmode: true, ... }; hidden: ids that can't run here (no Bluetooth). "" lists everything.
function search(query, states, hidden) {
    const q = query.trim().toLowerCase(), out = []
    for (const a of catalog) {
        if (hidden && hidden.includes(a.id)) continue
        const name = title(a, !!(states && states[a.id]))
        const s = q === "" ? 1 : 10 * match(name, q) || match(a.words, q)
        if (s > 0) out.push({ id: a.id, name: name, symbol: a.symbol, detail: a.detail, score: s })
    }
    return out.sort((x, y) => y.score - x.score)   // stable: the catalog's order within a score
}

// System Settings panes and the settings in them as results: P is apps/settings/qml/Panes.js, rows SearchIndex.js's list
function settings(query, P, rows, limit) {
    const q = query.trim().toLowerCase(), out = []
    if (q.length < 2) return out
    const add = (id, title, keywords) => {
        const s = 10 * match(title, q) || match(keywords || "", q)
        if (s > 0) out.push({ id: id, name: title, score: s })
    }
    for (const p of P.panes) if (!p.needsBattery && !p.needsTouchpad) add(p.id, p.title, p.keywords)
    // only what the words of a label start with: typing an app's name shouldn't fill up with settings
    for (const s of P.settings(rows, q, false, false, 20)) if (s.score >= 20) out.push({ id: s.id, name: s.label, where: s.where, score: s.score / 10 * 9 })
    out.sort((x, y) => y.score - x.score)
    return out.slice(0, limit)
}

// index of the first row of the next (d = 1) / previous (d = -1) kind of result
function sectionStep(rows, current, d) {
    if (!rows.length) return 0
    const kind = (i) => rows[i].kind
    let i = Math.max(0, Math.min(current, rows.length - 1))
    if (d > 0) {
        while (i < rows.length && kind(i) === kind(Math.min(current, rows.length - 1))) ++i
        return i < rows.length ? i : rows.length - 1
    }
    while (i > 0 && kind(i - 1) === kind(i)) --i   // the top of this section
    if (i < current || i === 0) return i
    --i
    while (i > 0 && kind(i - 1) === kind(i)) --i
    return i
}
