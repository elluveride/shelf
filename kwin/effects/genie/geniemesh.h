// SPDX-License-Identifier: MIT (LICENSE.springboard)
// The macOS Dock's Genie mesh, ported from Raphael Salaja's MIT-licensed TypeScript port of the Dock's own function
// (macOS 27.0.1 Dock, FUN_100071d38 / FUN_1000726dc; @web-kits/springboard src/genie/mesh.ts,
// https://www.raphaelsalaja.com/work/genie). Salaja checked the port bit for bit against the Dock's machine code in
// an emulator and against a 120 fps recording of a real minimise (1-3 px per frame).
//
// What it does: two phases, each eased by half a cosine. The window's sides bend toward the Dock slot (a cosine from
// the window's far corners to the slot's), then the window slides down between them; the phases are scheduled so
// the bend finishes when the window's leading edge reaches the slot. Rows are added where the funnel's sides curve
// (subdivided until within 0.6 pt of a straight line). Progress is linear in time: ~0.5 s both ways.
//
// Header-only and Qt/KWin-free so tools/tests can check it (tst_geniemesh).
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace shelf::genie
{

enum class Edge { Bottom, Top, Left, Right };

struct Rect {
    double x = 0, y = 0, width = 0, height = 0;
};

// One mesh row: `local` = position along the motion axis in window coordinates (0..window extent), `position` =
// where that row lands on screen along the axis, `near`/`far` = the row's two ends on screen across the axis.
struct Row {
    double local, position, near, far;
};

struct Phases {
    double bent, poured, gap, settled;
};

namespace detail
{
inline float f(double v) { return static_cast<float>(v); }
inline double ease(double cosine) { return cosine * -0.5 + 0.5; }
constexpr int Capacity = 1200;
constexpr double Tolerance = 0.6;
constexpr int MaxCalls = 64;

struct Axis {
    double far, length, near, iconFar, left, right, overlap, travel;
};

inline Axis axis(const Rect &w, const Rect &i, Edge edge)
{
    const double ax = w.x, ay = w.y, aw = w.width, ah = w.height;
    const double bx = i.x, by = i.y, bw = i.width, bh = i.height;
    switch (edge) {
    case Edge::Bottom: {
        const double gap = by - (ay + ah);
        const double overlap = gap > 0 ? 0 : gap;
        return {ay, ah, by, by + bh, bx - ax, bx + bw - (ax + aw), overlap, overlap >= 0 ? by - ay : ah};
    }
    case Edge::Top: {
        const double near = by + bh, far = ay + ah;
        const double gap = near - ay;
        const double overlap = gap < 0 ? 0 : gap;
        return {far, -ah, near, by, bx - ax, bx + bw - (ax + aw), overlap, overlap <= 0 ? near - far : -ah};
    }
    case Edge::Right: {
        const double gap = bx - (ax + aw);
        const double overlap = gap > 0 ? 0 : gap;
        return {ax, aw, bx, bx + bw, by - ay, by + bh - (ay + ah), overlap, overlap >= 0 ? bx - ax : aw};
    }
    case Edge::Left:
    default: {
        const double near = bx + bw, far = ax + aw;
        const double gap = near - ax;
        const double overlap = gap < 0 ? 0 : gap;
        return {far, -aw, near, bx, by - ay, by + bh - (ay + ah), overlap, overlap <= 0 ? near - far : -aw};
    }
    }
}

inline Phases timing(double p, const Axis &a)
{
    const double sides = (std::abs(a.left) + std::abs(a.right)) * 0.125;
    const double squeeze = std::abs(a.overlap + a.overlap);
    const double bend = std::abs(squeeze > sides ? squeeze : sides) * 0.5 + 1;
    const double bendLength = std::trunc(std::log(bend)) * 50;
    const double distance = std::max(std::abs(a.travel), 1e-3);
    // Guards (not in the Dock): a window right next to its slot would get a zero-length slide (0/0).
    const double slideLength = std::max(1.0, std::trunc(std::log(distance * 0.5 + 1))) * 50;
    const double gap = std::abs(a.travel - a.length);
    const double ratio = std::clamp((slideLength * gap) / distance / slideLength, 0.0, 1.0);
    const double reach = slideLength * (std::acos(ratio * -2 + 1) / M_PI);

    const double narrow = std::max(bendLength > reach ? bendLength : reach, 1e-6);
    const double lead = bendLength > reach ? bendLength - reach : 0;
    const double along = (slideLength + lead) * p;
    const double narrowAt = along > narrow ? narrow : along;
    const double narrowed = (along < 0 ? 0 : narrowAt) / narrow;
    const double slid = along - lead;
    const double slideAt = slid > slideLength ? slideLength : slid;
    const double slidden = (slid < 0 ? 0 : slideAt) / slideLength;
    return {ease(std::cos(narrowed * M_PI)), ease(std::cos(slidden * M_PI)), gap, narrow / (slideLength + lead)};
}

// Splits [a, b] until the eased edge offsets are within Tolerance of a straight line, writing (position, left
// offset, right offset) triples in order.
inline int subdivide(float *buffer, int offset, double a, double b, double start, double left, double right,
                     double span, int &calls)
{
    const double atB = ease(std::cos(((b - start) * M_PI) / span));
    calls += 1;
    if (calls > MaxCalls)
        return 0;
    const float rightB = f(right * atB), leftB = f(left * atB);
    int written = 0;
    double from = a;
    int at = offset;
    for (;;) {
        const double length = std::abs(b - from);
        if (length < 8)
            return written;
        const double mid = (b + from) * 0.5;
        const double atFrom = std::cos(((from - start) * M_PI) / span);
        const double atMid = ease(std::cos(((mid - start) * M_PI) / span));
        const float leftMid = f(left * atMid), rightMid = f(right * atMid);
        if (length < 128) {
            const double eased = ease(atFrom);
            const float leftFrom = f(left * eased);
            if (std::abs(f(leftB + leftFrom) * 0.5 - leftMid) < Tolerance) {
                const float rightFrom = f(right * eased);
                if (std::abs(f(rightB + rightFrom) * 0.5 - rightMid) < Tolerance)
                    return written;
            }
        }
        const int count = subdivide(buffer, at, from, mid, start, left, right, span, calls);
        const int index = count + at;
        if (index > Capacity - 1)
            return written;
        buffer[index] = f(mid);
        buffer[index + 1] = leftMid;
        buffer[index + 2] = rightMid;
        if (index > Capacity - 4)
            return written;
        at = index + 3;
        written += count + 3;
        calls += 1;
        from = mid;
        if (calls >= MaxCalls + 1)
            return written;
    }
}
} // namespace detail

inline Phases phases(double progress, const Rect &window, const Rect &icon, Edge edge)
{
    return detail::timing(detail::f(progress), detail::axis(window, icon, edge));
}

// progress is linear in time: 0 = the open window, 1 = the window inside the icon. Rows come back ordered by
// `local` (window top to bottom, or left to right for a side Dock).
inline std::vector<Row> mesh(double progress, const Rect &window, const Rect &icon, Edge edge)
{
    using namespace detail;
    const Axis a = axis(window, icon, edge);
    const Phases t = timing(f(progress), a);
    const double left = a.left * t.bent, right = a.right * t.bent;
    const double moved = a.travel * t.poured;
    const double span = std::max(1.0, std::abs(std::trunc(a.travel + 0.5))) * (a.travel < 0 ? -1 : 1);
    const double start = a.far + a.overlap * t.bent;
    const double top = start + moved;
    const double bottom = a.length + top;
    const bool toward = edge == Edge::Bottom || edge == Edge::Right;
    const double clamped = toward ? (bottom <= a.near ? bottom : a.near) : (bottom >= a.near ? bottom : a.near);
    const double neck = t.poured <= 0 ? bottom : clamped;

    std::vector<float> buffer(Capacity, 0.f);
    const double first = ease(std::cos(((top - start) * M_PI) / span));
    buffer[0] = f(top);
    buffer[1] = f(left * first);
    buffer[2] = f(right * first);
    int calls = 0;
    const int count = subdivide(buffer.data(), 3, top, neck, start, left, right, span, calls);
    const double atNeck = ease(std::cos(((neck - start) * M_PI) / span));
    buffer[count + 3] = f(neck);
    buffer[count + 4] = f(left * atNeck);
    buffer[count + 5] = f(right * atNeck);
    int floats = count + 6;
    if (std::abs(moved) > t.gap) {
        double tail = bottom;
        if (toward) {
            if (tail > a.iconFar)
                tail = a.iconFar;
        } else if (tail < a.iconFar) {
            tail = a.iconFar;
        }
        buffer[floats] = f(tail);
        buffer[floats + 1] = f(left);
        buffer[floats + 2] = f(right);
        floats += 3;
    }

    // build(): rows are spread evenly over the window's extent between the first and the last row.
    const int n = floats / 3;
    const bool vertical = edge == Edge::Bottom || edge == Edge::Top;
    const bool reversed = edge == Edge::Top || edge == Edge::Left;
    const double origin = buffer[(reversed ? n - 1 : 0) * 3];
    const double extent = vertical ? window.height : window.width;
    const double last = buffer[(reversed ? 0 : n - 1) * 3];
    const double scale = std::abs(last - origin) > 1e-6 ? f(extent / (last - origin)) : 0.0;
    const double across = vertical ? window.width : window.height;
    const double base = vertical ? window.x : window.y;
    std::vector<Row> rows;
    rows.reserve(n);
    for (int k = 0; k < n; ++k) {
        const int i = reversed ? n - 1 - k : k;
        const double position = buffer[i * 3];
        rows.push_back({f((position - origin) * scale), position, f(base + buffer[i * 3 + 1]),
                        f(base + across + buffer[i * 3 + 2])});
    }
    return rows;
}

} // namespace shelf::genie
