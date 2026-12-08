.pragma library
// Selected-portion geometry for the Cmd+Shift+5 overlay (pure; tests/region-geometry.test.mjs).
function rect(x1, y1, x2, y2) {
    return { x: Math.min(x1, x2), y: Math.min(y1, y2),
             width: Math.abs(x2 - x1), height: Math.abs(y2 - y1) };
}
function canApply(r) { return r.width >= 2 && r.height >= 2; }
function centred(w, h, fraction) {
    const rw = Math.round(w * fraction), rh = Math.round(h * fraction);
    return { x: Math.round((w - rw) / 2), y: Math.round((h - rh) / 2), width: rw, height: rh };
}
function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function moved(r, dx, dy, bw, bh) {
    return { x: clamp(r.x + dx, 0, Math.max(0, bw - r.width)), y: clamp(r.y + dy, 0, Math.max(0, bh - r.height)),
             width: r.width, height: r.height };
}
// edge: any combination of l/r/t/b (a corner is two letters). The dragged edges follow the pointer delta,
// stay inside [0, bounds] and keep at least minSize from the opposite edge.
function resized(r, edge, dx, dy, minSize, bw, bh) {
    let l = r.x, t = r.y, rr = r.x + r.width, b = r.y + r.height;
    if (edge.indexOf("l") >= 0) l = clamp(l + dx, 0, rr - minSize);
    if (edge.indexOf("r") >= 0) rr = clamp(rr + dx, l + minSize, bw);
    if (edge.indexOf("t") >= 0) t = clamp(t + dy, 0, b - minSize);
    if (edge.indexOf("b") >= 0) b = clamp(b + dy, t + minSize, bh);
    return { x: l, y: t, width: rr - l, height: b - t };
}
function handles(r) {
    const cx = r.x + r.width / 2, cy = r.y + r.height / 2, R = r.x + r.width, B = r.y + r.height;
    return [{ edge: "tl", x: r.x, y: r.y }, { edge: "t", x: cx, y: r.y }, { edge: "tr", x: R, y: r.y },
            { edge: "r", x: R, y: cy }, { edge: "br", x: R, y: B }, { edge: "b", x: cx, y: B },
            { edge: "bl", x: r.x, y: B }, { edge: "l", x: r.x, y: cy }];
}
