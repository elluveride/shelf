.pragma library
// Settings > Displays geometry, kept free of QML so qmltestrunner can test it (apps/settings/tests/qml).
// Input is `kscreen-doctor -j`; every position/size here is in logical pixels (mode size / scale), which is what
// `kscreen-doctor output.<name>.position.X,Y` expects.

// libkscreen Output::Rotation: None = 1, Left = 2, Inverted = 4, Right = 8
const ROTATED = [2, 8]
// libkscreen Output::VrrPolicy, by the names kscreen-doctor takes
const VRR = ["never", "always", "automatic"]
const PROFILES = ["sRGB", "ICC", "EDID"]   // KScreen::Output::ColorProfileSource

function _num(v, d) { const n = Number(v); return isFinite(n) ? n : d }

// kscreen-doctor JSON (text or object) -> enabled, connected outputs sorted left to right:
// { name, x, y, width, height (logical), pixelWidth, pixelHeight, scale, rotation, priority, primary,
//   currentModeId, preferredModeId, modes: [{ id, width, height, refreshRate }] }
function parse(data) {
    let d = data
    if (typeof d === "string") {
        try { d = JSON.parse(d) } catch (e) { return [] }
    }
    if (!d || !Array.isArray(d.outputs))
        return []
    const outs = []
    for (const o of d.outputs) {
        if (!o || !o.enabled || !o.connected || !o.name || !o.size)
            continue
        const scale = _num(o.scale, 1) > 0 ? _num(o.scale, 1) : 1
        const turned = ROTATED.indexOf(_num(o.rotation, 1)) >= 0
        const pw = _num(o.size.width, 0), ph = _num(o.size.height, 0)
        const modes = (o.modes || []).map(m => ({
            id: String(m.id), width: _num(m.size && m.size.width, 0), height: _num(m.size && m.size.height, 0),
            refreshRate: _num(m.refreshRate, 0) }))
        outs.push({
            name: String(o.name),
            x: Math.round(_num(o.pos && o.pos.x, 0)), y: Math.round(_num(o.pos && o.pos.y, 0)),
            width: Math.round((turned ? ph : pw) / scale), height: Math.round((turned ? pw : ph) / scale),
            pixelWidth: pw, pixelHeight: ph, scale: scale, rotation: _num(o.rotation, 1),
            priority: _num(o.priority, 0), primary: _num(o.priority, 0) === 1,
            currentModeId: String(o.currentModeId === undefined ? "" : o.currentModeId),
            preferredModeId: o.preferredModes && o.preferredModes.length ? String(o.preferredModes[0]) : "",
            modes: modes,
            // KWin's per-output brightness (DDC/CI, backlight or KWin's own dimming), 0..1; -1 when not offered
            brightness: o.brightness === undefined ? -1 : _clamp(_num(o.brightness, 1), 0, 1),
            // libkscreen writes these only for a display that can do it (ConfigSerializer asks Output::capabilities()); null = it can't
            hdr: typeof o.hdr === "boolean" ? o.hdr : null,
            // where its colours are described: "sRGB", "ICC" (a file, `icc`) or "EDID" (the display itself); null = can't be chosen
            profile: PROFILES[o.colorProfileSource] === undefined ? null : PROFILES[o.colorProfileSource],
            icc: typeof o.iccProfilePath === "string" ? o.iccProfilePath : "",
            wideColor: typeof o.wcg === "boolean" ? o.wcg : null,
            vrr: VRR[o.vrrPolicy] === undefined ? null : VRR[o.vrrPolicy]
        })
    }
    outs.sort((a, b) => a.x - b.x || a.y - b.y)
    if (outs.length === 1)
        outs[0].primary = true
    return outs
}

function overlaps(a, b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height
}

// Share a stretch of edge (corners alone don't count) without overlapping.
function touching(a, b) {
    if (overlaps(a, b))
        return false
    const shareY = Math.min(a.y + a.height, b.y + b.height) - Math.max(a.y, b.y)
    const shareX = Math.min(a.x + a.width, b.x + b.width) - Math.max(a.x, b.x)
    return ((a.x + a.width === b.x || b.x + b.width === a.x) && shareY > 0)
        || ((a.y + a.height === b.y || b.y + b.height === a.y) && shareX > 0)
}

function _clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }

// Position along a shared edge: kept inside [lo, hi], snapped to the neighbour's near/far edge when within `align`.
function _slide(v, start, len, oStart, oLen, align) {
    const minShare = Math.max(1, Math.round(Math.min(len, oLen) / 10))
    let p = _clamp(v, oStart - len + minShare, oStart + oLen - minShare)
    const ends = [oStart, oStart + oLen - len]
    for (const e of ends)
        if (align > 0 && Math.abs(p - e) <= align) { p = e; break }
    return p
}

// rects: [{x, y, width, height}]; the rect at `moved` was dropped at `drop` {x, y}. Returns [{x, y}] for every rect:
// the moved one flush against the nearest edge of another rect (sharing part of it, overlapping none), then all
// shifted so the smallest x and y are 0. `align` (logical px) lines up near/far edges that land within it.
function snap(rects, moved, drop, align) {
    align = align || 0
    const out = rects.map(r => ({ x: r.x, y: r.y }))
    const m = rects[moved]
    if (m && rects.length > 1) {
        const w = m.width, h = m.height
        let best = null, bestD = Infinity
        for (let i = 0; i < rects.length; ++i) {
            if (i === moved)
                continue
            const o = rects[i]
            const sy = _slide(drop.y, drop.y, h, o.y, o.height, align)
            const sx = _slide(drop.x, drop.x, w, o.x, o.width, align)
            const cands = [{ x: o.x - w, y: sy }, { x: o.x + o.width, y: sy },
                           { x: sx, y: o.y - h }, { x: sx, y: o.y + o.height }]
            for (const c of cands) {
                c.x = Math.round(c.x); c.y = Math.round(c.y)
                const r = { x: c.x, y: c.y, width: w, height: h }
                let clear = true
                for (let k = 0; k < rects.length && clear; ++k)
                    if (k !== moved && overlaps(r, rects[k]))
                        clear = false
                if (!clear)
                    continue
                const dist = Math.hypot(c.x - drop.x, c.y - drop.y)
                if (dist < bestD) { bestD = dist; best = c }
            }
        }
        if (best)
            out[moved] = best
    }
    let minX = Infinity, minY = Infinity
    for (const p of out) { minX = Math.min(minX, p.x); minY = Math.min(minY, p.y) }
    return out.map(p => ({ x: Math.round(p.x - minX), y: Math.round(p.y - minY) }))
}

// Logical size an output gets with `modeId` (unknown -> current mode) at `scale`.
function logicalSize(o, modeId, scale) {
    let m = null
    for (const x of o.modes)
        if (x.id === modeId) m = x
    const pw = m ? m.width : o.pixelWidth, ph = m ? m.height : o.pixelHeight
    const turned = ROTATED.indexOf(o.rotation) >= 0
    const s = scale > 0 ? scale : 1
    return { width: Math.round((turned ? ph : pw) / s), height: Math.round((turned ? pw : ph) / s) }
}

// Positions after rect `index` changes size to w x h (new mode or scale): unchanged while it still touches a
// neighbour without overlapping, otherwise it snaps flush again from where it is.
function relayout(rects, index, w, h) {
    const rs = rects.map((r, i) => i === index ? { x: r.x, y: r.y, width: w, height: h }
                                              : { x: r.x, y: r.y, width: r.width, height: r.height })
    const me = rs[index]
    let touches = rs.length < 2, clashes = false
    for (let i = 0; i < rs.length; ++i) {
        if (i === index)
            continue
        if (overlaps(me, rs[i])) clashes = true
        if (touching(me, rs[i])) touches = true
    }
    if (touches && !clashes)
        return snap(rs, -1, null, 0)
    return snap(rs, index, { x: me.x, y: me.y }, 0)
}

// kscreen-doctor arguments --------------------------------------------------------------------------------------
function positionArgs(outputs, positions) {
    const args = []
    for (let i = 0; i < outputs.length && i < positions.length; ++i)
        if (outputs[i].x !== positions[i].x || outputs[i].y !== positions[i].y)
            args.push("output." + outputs[i].name + ".position." + positions[i].x + "," + positions[i].y)
    return args
}
// The full priority order with `mainName` first (others keep their relative order; 0 = unset sorts last).
// libkscreen needs every output spelled out: on a fresh KWin the second output reports priority 0, and re-stating
// only the main one made the other output main after a move.
function priorityArgs(outputs, mainName) {
    const rank = o => o.priority > 0 ? o.priority : Infinity
    const rest = outputs.filter(o => o.name !== mainName).map((o, i) => ({ o: o, i: i }))
    rest.sort((a, b) => rank(a.o) - rank(b.o) || a.i - b.i)
    const order = outputs.filter(o => o.name === mainName).concat(rest.map(x => x.o))
    return order.map((o, i) => "output." + o.name + ".priority." + (i + 1))
}
// Every change re-states the current main display (see priorityArgs) unless it picks one itself.
function withMain(outputs, args) {
    if (!args.length || args.some(a => /\.priority\./.test(a)))
        return args
    for (const o of outputs)
        if (o.primary)
            return args.concat(priorityArgs(outputs, o.name))
    return args
}
function primaryArgs(name) { return ["output." + name + ".priority.1"] }
function modeArgs(name, modeId) { return ["output." + name + ".mode." + modeId] }
function scaleArgs(name, scale) { return ["output." + name + ".scale." + scale] }
function brightnessArgs(name, v) { return ["output." + name + ".brightness." + Math.round(_clamp(v, 0, 1) * 100)] }
// HDR needs the display's wide colours too, where it has them (Plasma's own switch does the same)
function hdrArgs(o, on) {
    const v = on ? ".enable" : ".disable"
    return ["output." + o.name + ".hdr" + v].concat(o.wideColor === null ? [] : ["output." + o.name + ".wcg" + v])
}
// kscreen-doctor takes what follows the option's name as the path, dots included
function profileArgs(name, source, file) {
    return (source === "ICC" ? ["output." + name + ".iccprofile." + file] : []).concat(["output." + name + ".colorProfileSource." + source])
}
function profileOptions(o) {
    const own = o.icc ? [{ value: "ICC", text: o.icc.split("/").pop().replace(/\.(icc|icm)$/i, "") }] : []
    return [{ value: "sRGB", text: qsTr("sRGB") }, { value: "EDID", text: qsTr("From the display") }].concat(own, [{ value: "choose", text: qsTr("Choose File\u2026") }])
}
function vrrArgs(name, policy) { return ["output." + name + ".vrrpolicy." + policy] }

// Menus ------------------------------------------------------------------------------------------------------------
function _modeById(o, id) {
    for (const m of o.modes)
        if (m.id === id)
            return m
    return null
}
function _res(m) { return m.width + "x" + m.height }
function _hz(r) { return String(Math.round(r * 100) / 100) }

function currentResolution(o) {
    const m = _modeById(o, o.currentModeId)
    return m ? _res(m) : o.pixelWidth + "x" + o.pixelHeight
}

// [{ value: "WxH", text: "W × H" }], largest first; the preferred mode's size is marked "(Default)".
function resolutionOptions(o) {
    const pref = _modeById(o, o.preferredModeId)
    const seen = {}, list = []
    for (const m of o.modes) {
        const k = _res(m)
        if (seen[k] || m.width <= 0)
            continue
        seen[k] = true
        list.push(m)
    }
    list.sort((a, b) => b.width * b.height - a.width * a.height || b.width - a.width)
    return list.map(m => ({ value: _res(m),
                            text: m.width + " × " + m.height + (pref && _res(pref) === _res(m) ? " (Default)" : "") }))
}

// Modes of one resolution as [{ value: modeId, text: "200 Hz" }], fastest first, one per displayed rate.
function refreshOptions(o, res) {
    const list = o.modes.filter(m => _res(m) === res)
    list.sort((a, b) => b.refreshRate - a.refreshRate || (a.id === o.currentModeId ? -1 : b.id === o.currentModeId ? 1 : 0))
    const seen = {}, opts = []
    for (const m of list) {
        const t = _hz(m.refreshRate)
        if (seen[t])
            continue
        seen[t] = true
        opts.push({ value: m.id, text: t + " Hz" })
    }
    return opts
}

// Switching resolution keeps the current refresh rate when the new size has it (±0.5 Hz), else takes the fastest.
function modeForResolution(o, res) {
    const cur = _modeById(o, o.currentModeId)
    const list = o.modes.filter(m => _res(m) === res)
    if (!list.length)
        return ""
    if (cur) {
        let best = null
        for (const m of list)
            if (Math.abs(m.refreshRate - cur.refreshRate) <= 0.5
                    && (!best || Math.abs(m.refreshRate - cur.refreshRate) < Math.abs(best.refreshRate - cur.refreshRate)))
                best = m
        if (best)
            return best.id
    }
    list.sort((a, b) => b.refreshRate - a.refreshRate)
    return list[0].id
}

const SCALES = [1, 1.25, 1.5, 1.75, 2]
// [{ value: 1.25, text: "125%" }]; an unusual current scale (set elsewhere) is listed too.
function scaleOptions(current) {
    const v = SCALES.slice()
    const c = Math.round(_num(current, 1) * 100) / 100
    if (v.indexOf(c) < 0)
        v.push(c)
    v.sort((a, b) => a - b)
    return v.map(s => ({ value: s, text: Math.round(s * 100) + "%" }))
}
