#include "dictionary.h"

#include <QRegularExpression>
#include <QStandardPaths>
#include <QtEndian>

#include <algorithm>

using namespace Qt::StringLiterals;

static constexpr qint64 kHeader = 20;
static constexpr int kLongest = 80;   // characters of a query that can be a word

Dictionary::Dictionary(QObject *parent) : Dictionary(QString(), parent) {}
Dictionary::Dictionary(const QString &file, QObject *parent) : QObject(parent), m_path(file) {}

bool Dictionary::open() const
{
    if (m_tried)
        return m_data;
    m_tried = true;
    const QString path = m_path.isEmpty() ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/dictionary/english.dict"_s) : m_path;
    m_file.setFileName(path);
    if (path.isEmpty() || !m_file.open(QIODevice::ReadOnly))
        return false;
    const qint64 size = m_file.size();
    const uchar *data = size > kHeader ? m_file.map(0, size) : nullptr;
    if (!data || memcmp(data, "SHELFDIC", 8) != 0 || qFromLittleEndian<quint32>(data + 8) != 1)
        return false;
    m_keys = qFromLittleEndian<quint32>(data + 12);
    m_index = qFromLittleEndian<quint32>(data + 16);
    if (m_index + 8 * qint64(m_keys) > size)
        return false;
    m_size = size;
    m_data = data;
    return true;
}

quint32 Dictionary::u32(qint64 at) const { return at >= 0 && at + 4 <= m_size ? qFromLittleEndian<quint32>(m_data + at) : 0; }
quint8 Dictionary::u8(qint64 at) const { return at >= 0 && at < m_size ? m_data[at] : 0; }

QByteArrayView Dictionary::string(qint64 &at) const
{
    if (at < 0 || at + 2 > m_size)
        return {};
    const qint64 length = qFromLittleEndian<quint16>(m_data + at), from = at + 2;
    if (from + length > m_size)
        return {};
    at = from + length;
    return {reinterpret_cast<const char *>(m_data + from), length};
}

int Dictionary::find(const QByteArray &key) const
{
    if (key.isEmpty() || !open())
        return -1;
    quint32 low = 0, high = m_keys;
    while (low < high) {
        const quint32 mid = low + (high - low) / 2;
        qint64 at = u32(m_index + 8 * qint64(mid));
        const QByteArrayView k = string(at);
        const int c = memcmp(k.data() ? k.data() : "", key.constData(), std::min(k.size(), key.size()));
        if (c == 0 && k.size() == key.size())
            return int(mid);
        if (c < 0 || (c == 0 && k.size() < key.size()))
            low = mid + 1;
        else
            high = mid;
    }
    return -1;
}

static QString partName(char pos)
{
    switch (pos) {
    case 'n': return Dictionary::tr("noun");
    case 'v': return Dictionary::tr("verb");
    case 'a': return Dictionary::tr("adjective");
    case 'r': return Dictionary::tr("adverb");
    }
    return {};
}

// first: the part of speech to put first (0 = as in the file)
QVariantList Dictionary::read(int key, char first, QList<QPair<quint32, char>> *lemmas) const
{
    QVariantList out;
    qint64 at = u32(m_index + 8 * qint64(key) + 4);
    for (int e = u8(at++); e > 0; --e) {
        const QString word = QString::fromUtf8(string(at));
        QString said;
        QVariantList parts;
        bool has = !first;
        for (int b = u8(at++); b > 0; --b) {
            const char pos = char(u8(at++));
            const QString own = QString::fromUtf8(string(at));
            QVariantList senses;
            for (int s = u8(at++); s > 0; --s, at += 4) {
                qint64 from = u32(at);
                const QString definition = QString::fromUtf8(string(from));
                QStringList examples;
                for (int x = u8(from++); x > 0; --x)
                    examples << QString::fromUtf8(string(from));
                if (!definition.isEmpty())
                    senses << QVariantMap{{u"definition"_s, definition}, {u"examples"_s, examples}};
            }
            if (senses.isEmpty())
                continue;
            const QVariantMap part{{u"pos"_s, partName(pos)}, {u"pronunciation"_s, own}, {u"senses"_s, senses}};
            if (pos == first) {
                has = true;
                parts.prepend(part);
            } else {
                parts.append(part);
            }
        }
        if (parts.isEmpty() || !has)
            continue;
        for (QVariant &p : parts) {   // the entry's pronunciation is its first part's; the others only say a different one
            QVariantMap m = p.toMap();
            const QString own = m[u"pronunciation"_s].toString();
            if (said.isEmpty())
                said = own;
            if (own == said) {
                m[u"pronunciation"_s] = QString();
                p = m;
            }
        }
        out << QVariantMap{{u"word"_s, word}, {u"pronunciation"_s, said}, {u"parts"_s, parts}};
    }
    if (lemmas)
        for (int n = u8(at++); n > 0; --n, at += 5)
            if (const quint32 number = u32(at); number < m_keys)
                lemmas->append({number, char(u8(at + 4))});
    return out;
}

QString Dictionary::fold(const QString &word)
{
    QString out;
    for (const QChar c : QString(word).replace(QChar(0x2019), u'\'').normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c.toLower();
    return out.simplified();
}

QList<QPair<QString, char>> Dictionary::baseForms(const QString &w)
{
    // WordNet's own rules (morphy), and the doubled consonant its lists of exceptions don't have everywhere
    static const struct { QLatin1StringView ending, base; char pos; } rules[] = {
        {"ies"_L1, "y"_L1, 'n'}, {"ses"_L1, "s"_L1, 'n'}, {"xes"_L1, "x"_L1, 'n'}, {"zes"_L1, "z"_L1, 'n'}, {"ches"_L1, "ch"_L1, 'n'},
        {"shes"_L1, "sh"_L1, 'n'}, {"men"_L1, "man"_L1, 'n'}, {"'s"_L1, ""_L1, 'n'}, {"s'"_L1, "s"_L1, 'n'}, {"s"_L1, ""_L1, 'n'},
        {"ies"_L1, "y"_L1, 'v'}, {"ied"_L1, "y"_L1, 'v'}, {"es"_L1, "e"_L1, 'v'}, {"es"_L1, ""_L1, 'v'}, {"s"_L1, ""_L1, 'v'},
        {"ed"_L1, "e"_L1, 'v'}, {"ed"_L1, ""_L1, 'v'}, {"ing"_L1, "e"_L1, 'v'}, {"ing"_L1, ""_L1, 'v'},
        {"ier"_L1, "y"_L1, 'a'}, {"iest"_L1, "y"_L1, 'a'}, {"er"_L1, "e"_L1, 'a'}, {"er"_L1, ""_L1, 'a'}, {"est"_L1, "e"_L1, 'a'}, {"est"_L1, ""_L1, 'a'},
    };
    QList<QPair<QString, char>> out;
    for (const auto &r : rules) {
        if (!w.endsWith(r.ending) || w.size() - r.ending.size() < 2 || w.endsWith("ss"_L1))
            continue;
        const QString stem = w.chopped(r.ending.size());
        out.append({stem + r.base, r.pos});
        const qsizetype n = stem.size();
        if (r.base.isEmpty() && r.pos != 'n' && !r.ending.endsWith(u's') && n > 3 && stem[n - 1] == stem[n - 2])
            out.append({stem.chopped(1), r.pos});   // stopped -> stop
    }
    return out;
}

QVariantList Dictionary::entries(const QString &word) const
{
    if (word.size() > kLongest || !open())
        return {};
    const QString w = fold(word);
    QVariantList out;
    QList<QPair<quint32, char>> lemmas;
    if (const int key = find(w.toUtf8()); key >= 0)
        out = read(key, 0, &lemmas);
    // the spelling that was typed first: Polish, polish
    std::stable_sort(out.begin(), out.end(), [&](const QVariant &a, const QVariant &b) {
        const QString typed = word.simplified();
        return a.toMap()[u"word"_s] == typed && b.toMap()[u"word"_s] != typed;
    });
    if (out.isEmpty() && lemmas.isEmpty())
        for (const auto &[base, pos] : baseForms(w))
            if (const int key = find(base.toUtf8()); key >= 0 && !read(key, pos, nullptr).isEmpty())
                lemmas.append({quint32(key), pos});
    QSet<quint32> seen;
    for (const auto &[key, pos] : std::as_const(lemmas))
        if (!seen.contains(key)) {
            seen.insert(key);
            out += read(int(key), pos, nullptr);
        }
    return out;
}

QString Dictionary::askedFor(const QString &query)
{
    static const QRegularExpression before(u"^\\s*(?:define|definition of|meaning of|definition|what does)\\s*:?\\s+(.+)$"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression after(u"^\\s*(.+?)\\s+(?:definition|meaning|mean)\\s*$"_s, QRegularExpression::CaseInsensitiveOption);
    QString q = query.trimmed();
    while (q.endsWith(u'?'))
        q.chop(1);
    QString word;
    if (const auto m = before.match(q); m.hasMatch())
        word = m.captured(1);
    const auto m = after.match(word.isEmpty() ? q : word);
    if (word.isEmpty() ? m.hasMatch() : m.hasMatch() && q.startsWith("what"_L1, Qt::CaseInsensitive))
        word = m.captured(1);
    return word.trimmed();
}

QVariantMap Dictionary::search(const QString &query) const
{
    if (query.trimmed().size() < 3 || query.size() > 2 * kLongest)
        return {};
    const QString asked = askedFor(query);
    if (!asked.isEmpty())
        if (const QVariantList found = entries(asked); !found.isEmpty())
            return {{u"asked"_s, true}, {u"entries"_s, found}};
    const QVariantList found = entries(query);   // "mean", "define" and "double meaning" are in it themselves
    return found.isEmpty() ? QVariantMap() : QVariantMap{{u"asked"_s, false}, {u"entries"_s, found}};
}
