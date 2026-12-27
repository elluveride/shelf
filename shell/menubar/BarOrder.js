.pragma library
// The order of the menu bar's right side (Cmd+drag): ids of Shelf's items and "tray:<name>" for other apps' ones.
// `saved` is what the user arranged (ShellSettings.menuBarOrder); it keeps ids that aren't there at the moment.

var defaults = ["recording", "focus", "users", "input", "battery", "wifi", "spotlight", "controlcenter", "jarvis", "clock"]
var fixed = ["more", "clock"]                      // can't be moved: the chevron stays left, the clock right
var kept = ["more", "clock", "controlcenter", "recording"]   // can't be dragged off the bar

function movable(id) { return fixed.indexOf(id) < 0 }
function removable(id) { return kept.indexOf(id) < 0 && id.indexOf("tray:") !== 0 }   // other apps' items belong to them

// all ids in order, left to right
function order(saved, present) {
    const out = saved.filter((id, i) => movable(id) && saved.indexOf(id) === i)
    // Shelf's items the user never moved past: before the item they normally stand in front of
    for (let i = defaults.length - 2; i >= 0; --i) {
        const id = defaults[i]
        if (out.includes(id)) continue
        const next = defaults.slice(i + 1).find((d) => out.includes(d))
        if (next === undefined) out.push(id)
        else out.splice(out.indexOf(next), 0, id)
    }
    const tray = present.filter((id) => !out.includes(id) && movable(id))   // new ones appear on the left
    return ["more"].concat(tray.filter((id, i) => tray.indexOf(id) === i), out, ["clock"])
}

// `id` dropped in front of `before` ("" or the clock = last)
function moved(saved, present, id, before) {
    const out = order(saved, present).filter((o) => o !== id && movable(o))
    const at = out.indexOf(before)
    out.splice(at < 0 ? out.length : at, 0, id)
    return out
}
