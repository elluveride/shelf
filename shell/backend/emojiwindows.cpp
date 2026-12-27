#include "emojiwindows.h"
#include "windows.h"

QVariantMap EmojiWindows::front() { return WindowTracker::instance() ? WindowTracker::instance()->frontWindow() : QVariantMap(); }

bool EmojiWindows::isActive(const QString &uuid)
{
    const auto *w = WindowTracker::instance();
    for (int i = 0; w && i < w->rowCount(); ++i)
        if (w->data(w->index(i), WindowTracker::ActiveRole).toBool() && w->data(w->index(i), WindowTracker::UuidRole).toString() == uuid)
            return true;
    return false;
}

void EmojiWindows::refocus()
{
    if (auto *w = WindowTracker::instance())
        w->refocusActive();
}
