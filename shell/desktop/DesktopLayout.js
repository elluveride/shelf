.pragma library
// Where the desktop's icons go: a grid of columns from the top right corner down (macOS), skipping cells under a widget.
// area: { x, y, width, height }; cell: { width, height }; blocked: [{ x, y, width, height }]
function grid(area, cell) {
    return { rows: Math.max(1, Math.floor(area.height / cell.height)), cols: Math.max(1, Math.floor(area.width / cell.width)) }
}
function at(area, cell, col, row) { return { x: area.x + area.width - (col + 1) * cell.width, y: area.y + row * cell.height, col: col, row: row } }

// names: the files in order; saved: name -> { col, row }, the places they were given (an item whose place is taken, under
// a widget or off this screen gets the next free one for now). Returns one spot per name, null once the screen is full.
function place(names, saved, area, cell, blocked) {
    const g = grid(area, cell), taken = {}, out = []
    const free = (p) => !taken[p.col + "," + p.row]
        && !blocked.some((b) => p.x < b.x + b.width && p.x + cell.width > b.x && p.y < b.y + b.height && p.y + cell.height > b.y)
    for (let i = 0; i < names.length; ++i) {
        const s = Object.prototype.hasOwnProperty.call(saved, names[i]) ? saved[names[i]] : null
        out.push(null)
        if (!s || !(s.col >= 0 && s.col < g.cols && s.row >= 0 && s.row < g.rows)) continue
        const p = at(area, cell, Math.round(s.col), Math.round(s.row))
        if (free(p)) { out[i] = p; taken[p.col + "," + p.row] = true }
    }
    let n = 0
    for (let i = 0; i < names.length; ++i) {
        while (!out[i] && n < g.cols * g.rows) {
            const p = at(area, cell, Math.floor(n / g.rows), n % g.rows)
            ++n
            if (free(p)) { out[i] = p; taken[p.col + "," + p.row] = true }
        }
    }
    return out
}
function cellAt(area, cell, x, y) {
    const g = grid(area, cell)
    return { col: Math.max(0, Math.min(g.cols - 1, Math.floor((area.x + area.width - x) / cell.width))),
             row: Math.max(0, Math.min(g.rows - 1, Math.floor((y - area.y) / cell.height))) }
}

// arrow keys: the nearest icon in that direction
function neighbour(points, from, dx, dy) {
    if (from < 0 || !points[from]) return points.findIndex((p) => p)
    let best = from, cost = Infinity
    for (let i = 0; i < points.length; ++i) {
        if (!points[i]) continue
        const ax = points[i].x - points[from].x, ay = points[i].y - points[from].y
        const along = ax * dx + ay * dy, across = Math.abs(ax * dy) + Math.abs(ay * dx)
        if (along <= 0) continue
        if (along + 3 * across < cost) { cost = along + 3 * across; best = i }
    }
    return best
}
