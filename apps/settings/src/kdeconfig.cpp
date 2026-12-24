#include "kdeconfig.h"

#include <KConfig>
#include <KConfigGroup>

#include <QStringList>

namespace KdeConfig
{

// "AC/Display" -> the nested group [AC][Display] (powerdevilrc)
static KConfigGroup groupOf(KConfig &c, const QString &path)
{
    const QStringList parts = path.split(u'/');
    KConfigGroup g = c.group(parts.constFirst());
    for (qsizetype i = 1; i < parts.size(); ++i)
        g = g.group(parts.at(i));
    return g;
}

QString read(const QString &file, const QString &group, const QString &key, const QString &fallback)
{
    KConfig c(file, KConfig::FullConfig);
    return groupOf(c, group).readEntry(key, fallback);
}

bool has(const QString &file, const QString &group, const QString &key)
{
    KConfig c(file, KConfig::FullConfig);
    return groupOf(c, group).hasKey(key);
}

void write(const QString &file, const QString &group, const QString &key, const QVariant &value, bool notify)
{
    KConfig c(file, KConfig::SimpleConfig);   // user file only: never copy cascaded defaults into it
    const KConfig::WriteConfigFlags flags = notify ? (KConfig::Persistent | KConfig::Notify) : KConfig::WriteConfigFlags(KConfig::Persistent);
    groupOf(c, group).writeEntry(key, value, flags);
    c.sync();
}

void remove(const QString &file, const QString &group, const QString &key, bool notify)
{
    KConfig c(file, KConfig::SimpleConfig);
    const KConfig::WriteConfigFlags flags = notify ? (KConfig::Persistent | KConfig::Notify) : KConfig::WriteConfigFlags(KConfig::Persistent);
    groupOf(c, group).deleteEntry(key, flags);
    c.sync();
}

QString prettyShortcut(const QString &kde)
{
    // kglobalshortcutsrc value: "<active>,<default>,<description>"; alternatives inside a field are tab-separated
    QString active = kde.section(u',', 0, 0);
    if (kde.startsWith(u','))   // a shortcut that is literally the comma key
        active = QStringLiteral(",");
    active = active.section(u'\t', 0, 0).trimmed();
    if (active.isEmpty() || active == u"none")
        return {};
    QStringList parts;
    // split on '+' but keep a trailing "+" key ("Meta++")
    QString cur;
    for (qsizetype i = 0; i < active.size(); ++i) {
        const QChar ch = active.at(i);
        if (ch == u'+' && !cur.isEmpty()) {
            parts << cur;
            cur.clear();
        } else {
            cur += ch;
        }
    }
    if (!cur.isEmpty())
        parts << cur;
    if (parts.isEmpty())
        return {};
    const QString key = parts.takeLast();
    QString mods;
    if (parts.contains(QStringLiteral("Ctrl")))
        mods += QStringLiteral("⌃");
    if (parts.contains(QStringLiteral("Alt")))
        mods += QStringLiteral("⌥");
    if (parts.contains(QStringLiteral("Shift")))
        mods += QStringLiteral("⇧");
    if (parts.contains(QStringLiteral("Meta")))
        mods += QStringLiteral("⌘");
    QString k = key;
    if (k == u"Minus")
        k = QStringLiteral("−");
    else if (k == u"-")
        k = QStringLiteral("−");
    else if (k == u"Return")
        k = QStringLiteral("↩");
    else if (k == u"Tab")
        k = QStringLiteral("⇥");
    else if (k == u"Backspace")
        k = QStringLiteral("⌫");
    else if (k == u"Esc")
        k = QStringLiteral("⎋");
    else if (k == u"Up")
        k = QStringLiteral("↑");
    else if (k == u"Down")
        k = QStringLiteral("↓");
    else if (k == u"Left")
        k = QStringLiteral("←");
    else if (k == u"Right")
        k = QStringLiteral("→");
    return mods + (k == u"Space" && !mods.isEmpty() ? QStringLiteral(" Space") : k);
}

} // namespace KdeConfig
