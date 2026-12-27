.pragma library
// What the menu bar shows when everything doesn't fit (small display, many extras, an app with long menus). As on
// macOS the app's menus win: the leftmost status items go first, and like Golden Gate the bar doesn't say so. If that
// isn't enough the last menus fold into one ">>" menu, and at the very end the app's name is shortened.
// Settings > Menu Bar can turn a chevron on (macOS has none): the items then wait behind it, also those past `max`. With
// the chevron open it is the other way round: the items win, the menus fold.
//
// o: { width, logo, app, appMin, titles: [w], titleGap, fold (the >> title), items: [{ id, w }] left to right,
//      itemGap, chevron (its width, 0 = turned off), gap (kept free between the two sides), reserve (more room on the right), max (extras shown
//      while closed), expanded }
// -> { titles (how many are shown), app (its width), hidden: [ids], chevron }
var pinned = ["clock", "controlcenter", "recording"]   // never fold

function fit(o) {
    const closed = arrange(o, false)
    if (!closed.hidden.length || !o.chevron) { closed.chevron = false; return closed }
    const r = o.expanded ? arrange(o, true) : closed
    r.chevron = true
    return r
}

function arrange(o, expanded) {
    const left = (n) => o.logo + o.titleGap + app + o.titles.slice(0, n).reduce((s, w) => s + o.titleGap + w, 0)
                        + (n < o.titles.length ? o.titleGap + o.fold : 0)
    let shown = o.items.slice()
    if (!expanded && o.chevron) {
        let extras = shown.filter((i) => i.id.indexOf("tray:") === 0).length
        shown = shown.filter((i) => i.id.indexOf("tray:") !== 0 || extras-- <= o.max)
    }
    const right = () => shown.reduce((s, i) => s + i.w + o.itemGap, 0) + (o.reserve || 0)
                        + (o.chevron && (expanded || shown.length < o.items.length) ? o.chevron : -o.itemGap)
    let n = o.titles.length
    let app = o.app
    const over = () => left(n) + o.gap + right() - o.width
    const dropItems = () => {
        while (over() > 0) {
            // closed, the leftmost go; open, the rightmost, which the closed bar shows: each item is in one of the two
            const free = shown.filter((i) => pinned.indexOf(i.id) < 0)
            if (!free.length) return
            const gone = expanded ? free[free.length - 1] : free[0]
            shown = shown.filter((i) => i !== gone)
        }
    }
    const foldTitles = () => { while (n > 0 && over() > 0) --n }
    const cutName = () => { app = Math.max(Math.min(app, o.appMin), Math.min(app, app - over())) }
    if (expanded) { foldTitles(); cutName(); dropItems() } else { dropItems(); foldTitles(); cutName() }
    return { titles: n, app: app, chevron: false,
             hidden: o.items.filter((i) => shown.indexOf(i) < 0).map((i) => i.id) }
}
