// Shared widget helpers (sizes in grid cells, shortcut menus). Pure functions: callers pass token values.
.pragma library

var sizeNames = { small: "Small", medium: "Medium", large: "Large", xlarge: "Extra Large" }

function cols(size) { return size === "small" ? 1 : size === "xlarge" ? 4 : 2 }
function rows(size) { return size === "large" || size === "xlarge" ? 2 : 1 }
function span(n, unit, gap) { return n * unit + (n - 1) * gap }

// the gallery name of a kind when it has an Edit sheet, else ""
function editName(kinds, kind) {
    for (var i = 0; i < kinds.length; ++i)
        if (kinds[i].kind === kind) return kinds[i].editable ? kinds[i].name : ""
    return ""
}

// Control-click menu of a widget (macOS: Edit "<Widget>" for configurable widgets, the sizes it supports with
// the current one checked, then Remove Widget and Edit Widgets…). place = where it lives ("desktop" | "nc"); NC
// has no Extra Large. editName = the widget's name when it has an Edit sheet ("" = none); at = the widget's
// top-left on screen (the sheet opens beside it).
function contextItems(uid, size, sizes, place, editName, at) {
    var items = []
    if (editName) {
        var p = at || { x: 0, y: 0 }
        items.push({ text: "Edit \u201c" + editName + "\u201d", action: "widget-edit:" + uid + ":" + Math.round(p.x) + ":" + Math.round(p.y) })
        items.push({ separator: true })
    }
    for (var i = 0; i < sizes.length; ++i) {
        if (place === "nc" && sizes[i] === "xlarge") continue
        items.push({ text: sizeNames[sizes[i]], checked: sizes[i] === size, action: "widget-size:" + uid + ":" + sizes[i] })
    }
    items.push({ separator: true })
    items.push({ text: "Remove Widget", action: "widget-remove:" + uid })
    items.push({ separator: true })
    items.push({ text: "Edit Widgets\u2026", action: "widgets-edit:" + place })
    return items
}

// Finder's desktop (wallpaper) menu. sortBy = how ~/Desktop is sorted, "" when its items aren't shown.
function desktopItems(sortBy) {
    var off = !sortBy
    var sorts = [["none", "None"], ["name", "Name"], ["kind", "Kind"], ["added", "Date Added"], ["modified", "Date Modified"], ["created", "Date Created"]]
    return [
        { text: "New Folder", action: "desk:newfolder", disabled: off },
        { text: "Paste Item", action: "desk:paste", disabled: off },
        { separator: true },
        { text: "Change Wallpaper\u2026", action: "settings:wallpaper" },
        { text: "Edit Widgets\u2026", action: "widgets-edit:desktop" },
        { separator: true },
        { text: "Use Stacks", disabled: true },
        { text: "Sort By", submenu: true, disabled: off, children: sorts.map(function (s) {
            return { text: s[1], checked: sortBy === s[0], action: "desk:sort:" + s[0] } }) },
        { text: "Clean Up", action: "desk:cleanup", disabled: sortBy !== "none" },
        { text: "Show View Options", disabled: true }
    ]
}
