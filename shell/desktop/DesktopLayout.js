.pragma library
// Where the desktop's icons go: columns from the top right corner down (macOS), skipping cells under a widget.
// area: { x, y, width, height }; cell: { width, height }; blocked: [{ x, y, width, height }]
function positions(count, area, cell, blocked) {
    const out = []
    const rows = Math.max(1, Math.floor(area.height / cell.height)), cols = Math.max(1, Math.floor(area.width / cell.width))
    for (let c = 0; c < cols && out.length < count; ++c) {
        for (let r = 0; r < rows && out.length < count; ++r) {
            const x = area.x + area.width - (c + 1) * cell.width, y = area.y + r * cell.height
            if (!blocked.some((b) => x < b.x + b.width && x + cell.width > b.x && y < b.y + b.height && y + cell.height > b.y))
                out.push({ x: x, y: y })
        }
    }
    return out   // shorter than count when the screen is full
}

// arrow keys: the nearest icon in that direction
function neighbour(points, from, dx, dy) {
    if (from < 0 || !points[from]) return points.length ? 0 : -1
    let best = from, cost = Infinity
    for (let i = 0; i < points.length; ++i) {
        const ax = points[i].x - points[from].x, ay = points[i].y - points[from].y
        const along = ax * dx + ay * dy, across = Math.abs(ax * dy) + Math.abs(ay * dx)
        if (along <= 0) continue
        if (along + 3 * across < cost) { cost = along + 3 * across; best = i }
    }
    return best
}
