#pragma once
#include <QHash>
#include <QList>
#include <QString>

// Keyboard layouts ("input sources") as KWin reads them: kxkbrc [Layout] LayoutList / VariantList. Shared by the shell and Settings.
struct KeyLayout {
    QString layout, variant;
    bool operator==(const KeyLayout &) const = default;
    QString id() const { return variant.isEmpty() ? layout : layout + u'(' + variant + u')'; }
    static KeyLayout fromId(const QString &id);
};

namespace KeyLayouts
{
inline constexpr int Most = 4;   // groups an xkb keymap has
QList<KeyLayout> parse(const QString &layouts, const QString &variants);   // "us,de" ",nodeadkeys"
// Can a password of plain letters and digits be typed with it? Greek, Russian or Arabic can't: macOS keeps one that can.
bool typesLatin(const KeyLayout &l);
// "U.S." and what xkb calls the others; "" = unknown
QString nameOf(const KeyLayout &l, const QHash<QString, QString> &xkbNames);
// two letters for the menu bar: US, DE, GB
QString badge(const KeyLayout &l);
}
