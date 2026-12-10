#pragma once
#include <QString>
#include <QVariant>

// Reads/writes one key of a KDE config file in the user's config dir (kcminputrc, kdeglobals, kwinrc,
// kglobalshortcutsrc), with the cascade KDE apps see (XDG_CONFIG_DIRS defaults included). A write with notify=true
// also broadcasts KConfig's change signal, the same thing `kwriteconfig6 --notify` does, so KWin and KDE apps
// re-read the key live. Tests point XDG_CONFIG_HOME at a temp dir and pass notify=false. A group "A/B" is the nested
// group [A][B] (powerdevilrc's [AC][Display]).
namespace KdeConfig
{
QString read(const QString &file, const QString &group, const QString &key, const QString &fallback = {});
bool has(const QString &file, const QString &group, const QString &key);
void write(const QString &file, const QString &group, const QString &key, const QVariant &value, bool notify);
void remove(const QString &file, const QString &group, const QString &key, bool notify);

// "Meta+Space" / "Meta++\tMeta+=,Meta++,Zoom In" (kglobalshortcutsrc) -> "⌘Space" / "⌘+": Shelf's keyd map puts
// Cmd on Meta and Option on Alt; modifiers in macOS order ⌃⌥⇧⌘. Only the first active shortcut is shown.
QString prettyShortcut(const QString &kde);
} // namespace KdeConfig
