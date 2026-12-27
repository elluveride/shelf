#pragma once
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// The emoji and characters of the Emoji & Symbols viewer (data/emoji/README.md): read when the viewer opens, dropped with it.
class EmojiStore
{
public:
    struct Entry {
        QString text, name;
        bool plain = false;    // a character for the text font, not an emoji
        QStringList tones;     // 5: one person or hand; 25: two, row by row
    };
    struct Section {
        QString title;
        int first = 0, count = 0;
    };
    // `maxVersion`: the newest Emoji version the font can draw; 0 = everything
    bool load(const QString &file, double maxVersion = 0);
    // one emoji of each version that needs no sequence, oldest first: what to ask a font for
    static QList<QPair<double, char32_t>> probes(const QString &file);
    bool isEmpty() const { return m_entries.isEmpty(); }

    const QList<Entry> &entries() const { return m_entries; }
    const QList<Section> &sections() const { return m_sections; }
    int find(const QString &text) const;               // also by one of its skin tones; -1
    // every word of the query begins a word of the name or keywords; best first
    QList<int> search(const QString &query) const;

private:
    QList<Entry> m_entries;
    QStringList m_words;                               // per entry: " name words| keywords", lower case
    QList<Section> m_sections;
    mutable QHash<QString, int> m_index;
};
