#include "appmap.h"

#include <QRegularExpression>

QString AppMap::normalised(const QString &id, bool glob)
{
    QString out;
    for (const QChar c : id.trimmed().toLower()) {
        const bool plain = c.unicode() < 128 && c.isLetterOrNumber();
        if (plain || (glob && c == u'*'))
            out += c;
        else if (!out.endsWith(u'-'))
            out += u'-';
    }
    return out;
}

AppMap AppMap::parse(const QString &text)
{
    AppMap map;
    for (const QString &raw : text.split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(u'#'))
            continue;
        if (line.startsWith(u'[') && line.endsWith(u']')) {
            Section s;
            for (const QString &g : line.mid(1, line.size() - 2).split(u'|', Qt::SkipEmptyParts))
                s.globs << normalised(g, true);
            map.m_sections << s;
        } else if (!map.m_sections.isEmpty() && line.contains(u'=')) {
            map.m_sections.last().bindings << line;
        }
    }
    return map;
}

QStringList AppMap::bindingsFor(const QString &appId) const
{
    const QString id = normalised(appId);
    QStringList out;
    if (id.isEmpty())
        return out;
    for (const Section &s : m_sections)
        for (const QString &g : s.globs) {
            const auto re = QRegularExpression::fromWildcard(g, Qt::CaseSensitive);
            if (re.match(id).hasMatch()) {
                out += s.bindings;
                break;
            }
        }
    return out;
}

QStringList AppMap::allBindings() const
{
    QStringList out;
    for (const Section &s : m_sections)
        out += s.bindings;
    return out;
}
