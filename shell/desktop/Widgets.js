// Shared widget helpers (sizes in grid cells, shortcut menus). Pure functions: callers pass token values.
.pragma library

var sizeNames = { small: "Small", medium: "Medium", large: "Large", xlarge: "Extra Large" }

function cols(size) { return size === "small" ? 1 : size === "xlarge" ? 4 : 2 }
function rows(size) { return size === "large" || size === "xlarge" ? 2 : 1 }
function span(n, unit, gap) { return n * unit + (n - 1) * gap }

// Control-click menu of a widget (macOS: the sizes it supports, current one checked, then Remove Widget and
// Edit Widgets…). place = where it lives ("desktop" | "nc"); NC has no Extra Large.
function contextItems(uid, size, sizes, place) {
    var items = []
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

// Finder's desktop (wallpaper) menu; only Edit Widgets… and Change Wallpaper… do something in Shelf so far.
function desktopItems() {
    return [
        { text: "New Folder", disabled: true },
        { separator: true },
        { text: "Get Info", disabled: true },
        { separator: true },
        { text: "Change Wallpaper\u2026", action: "launch:org.shelf.settings" },
        { text: "Edit Widgets\u2026", action: "widgets-edit:desktop" },
        { separator: true },
        { text: "Use Stacks", disabled: true },
        { text: "Sort By", disabled: true },
        { text: "Clean Up", disabled: true },
        { text: "Show View Options", disabled: true }
    ]
}
