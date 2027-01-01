#pragma once
// What to do with a full-screen window while the menu bar stays (fullscreenroom.h), without KWin: tests/tst_fullscreenrule.cpp.
#include <QRectF>

#include <cmath>

namespace FullScreenRule
{
enum class Answer {
    Leave,   // nothing to do
    Fit,     // give it the display minus the bar
    Whole,   // it won't have that: give it the whole display and leave it alone until it leaves full screen
};

// The display under the bar. The bar's lower edge is on a whole pixel of the display, and so is the window's upper one.
inline QRectF room(const QRectF &output, double bar, double scale)
{
    const double h = std::round(bar * scale) / scale;
    return output.adjusted(0, h, 0, 0);
}

inline bool same(const QRectF &a, const QRectF &b)
{
    return std::abs(a.x() - b.x()) < 1 && std::abs(a.y() - b.y()) < 1 && std::abs(a.width() - b.width()) < 1
        && std::abs(a.height() - b.height()) < 1;
}

inline bool larger(const QSizeF &s, const QRectF &room)
{
    return s.width() >= room.width() + 1 || s.height() >= room.height() + 1;
}

// One window's stay in full screen
struct Stay {
    QRectF room;
    bool whole = false;

    // KWin has given the window this frame. least = the size it says it needs
    Answer filled(const QRectF &frame, const QRectF &output, const QRectF &under, const QSizeF &least = {})
    {
        if (whole || !same(frame, output))   // over several displays, say: its own business
            return Answer::Leave;
        if (larger(least, under)) {
            whole = true;
            return Answer::Leave;   // it has it
        }
        room = under;
        return Answer::Fit;
    }

    // It has had time to answer: content larger than the room would be cut off at the bottom of the display
    Answer settled(const QRectF &frame, const QSizeF &content)
    {
        const bool there = std::abs(frame.x() - room.x()) < 1 && std::abs(frame.y() - room.y()) < 1;
        if (whole || room.isEmpty() || !there)   // not there yet
            return Answer::Leave;
        if (!larger(frame.size().expandedTo(content), room))
            return Answer::Leave;
        whole = true;
        return Answer::Whole;
    }
};
}
