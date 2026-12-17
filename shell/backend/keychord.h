#pragma once
#include <QList>
#include <QString>

namespace KeyChord {
// "ctrl+shift+z", "alt+left", "ctrl+comma" -> evdev key codes, in the order given (modifiers first, key last).
// Empty on any unknown name, so nothing half-typed is ever sent.
QList<int> parse(const QString &chord);
}
