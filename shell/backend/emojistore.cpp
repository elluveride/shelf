#include "emojistore.h"

#include <QFile>
#include <QMap>

#include <algorithm>

using namespace Qt::StringLiterals;

static QStringList lines(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts) : QStringList();
}

bool EmojiStore::load(const QString &file, double maxVersion)
{
    *this = {};
    for (const QString &line : lines(file)) {
        if (line.startsWith(u'@')) {
            m_sections.append({line.sliced(1), int(m_entries.size()), 0});
            continue;
        }
        const QStringList c = line.split(u'\t');
        if (c.size() != 5 || m_sections.isEmpty() || (maxVersion > 0 && c.at(3).toDouble() > maxVersion))
            continue;
        m_entries.append({c.at(0), c.at(1), c.at(3).isEmpty(), c.at(4).split(u' ', Qt::SkipEmptyParts)});
        const auto words = [](QString s) {
            for (QChar &ch : s)
                if (!ch.isLetterOrNumber() && ch != u'+')
                    ch = u' ';
            return u' ' + s.toLower().simplified();
        };
        m_words.append(words(c.at(1)) + u'|' + words(c.at(2)));
        ++m_sections.last().count;
    }
    return !m_entries.isEmpty();
}

QList<QPair<double, char32_t>> EmojiStore::probes(const QString &file)
{
    QMap<double, char32_t> of;
    for (const QString &line : lines(file)) {
        const QStringList c = line.split(u'\t');
        if (c.size() != 5 || c.at(3).isEmpty() || of.contains(c.at(3).toDouble()))
            continue;
        if (const auto u = c.at(0).toUcs4(); u.size() == 1)
            of.insert(c.at(3).toDouble(), u.first());
    }
    QList<QPair<double, char32_t>> out;
    for (auto it = of.cbegin(); it != of.cend(); ++it)
        out.append({it.key(), it.value()});
    return out;
}

int EmojiStore::find(const QString &text) const
{
    if (m_index.isEmpty())
        for (int i = 0; i < m_entries.size(); ++i) {
            m_index.insert(m_entries.at(i).text, i);
            for (const QString &t : m_entries.at(i).tones)
                m_index.insert(t, i);
        }
    return m_index.value(text, -1);
}

QList<int> EmojiStore::search(const QString &query) const
{
    const QString q = query.toLower().simplified();
    if (q.isEmpty())
        return {};
    if (const int i = find(query.trimmed()); i >= 0)   // a pasted emoji
        return {i};
    const QStringList wanted = q.split(u' ');
    QList<QPair<int, int>> hits;   // rank, entry
    for (int i = 0; i < m_words.size(); ++i) {
        const QStringView all = m_words.at(i);
        const qsizetype bar = all.indexOf(u'|');
        const QStringView name = all.first(bar);
        int rank = 0;
        for (const QString &word : wanted) {
            const QString begins = u' ' + word;
            if (name.contains(begins))
                continue;
            if (!all.sliced(bar).contains(begins)) {
                rank = -1;
                break;
            }
            rank = 3;
        }
        if (rank < 0)
            continue;
        if (rank == 0)
            rank = name.sliced(1) == q ? 0 : name.sliced(1).startsWith(q) ? 1 : 2;
        // whole words before the beginnings of others: "cat" is no "cathedral"
        const bool whole = std::all_of(wanted.cbegin(), wanted.cend(), [&](const QString &word) {
            const QString w = u' ' + word;
            for (qsizetype at = all.indexOf(w); at >= 0; at = all.indexOf(w, at + 1))
                if (const qsizetype end = at + w.size(); end == all.size() || all.at(end) == u' ' || all.at(end) == u'|')
                    return true;
            return false;
        });
        hits.append({rank * 2 + (whole ? 0 : 1), i});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QList<int> out;
    for (const auto &[rank, i] : std::as_const(hits))
        out << i;
    return out;
}
