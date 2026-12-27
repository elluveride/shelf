#pragma once
#include <QVariantMap>

// What the Emoji & Symbols viewer needs of WindowTracker, apart so that its test needs no compositor
namespace EmojiWindows {
QVariantMap front();                        // WindowTracker::frontWindow()
bool isActive(const QString &uuid);         // KWin says that it has the keyboard
void refocus();
}
