#pragma once
#include <QFile>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

// Spotlight's Definition card (IDEA.md 5.4): Open English WordNet in one sorted file (tools/gen-dictionary.py,
// data/dictionary/README.md), mapped into memory at the first lookup and searched in place. A lookup reads a few pages and takes
// microseconds; nothing is loaded at start and nothing goes over the network. Every offset is checked: a damaged file finds nothing.
class Dictionary : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit Dictionary(QObject *parent = nullptr);
    explicit Dictionary(const QString &file, QObject *parent = nullptr);   // tests

    // What a Spotlight query finds, {} for nothing: { asked: "define" was typed, entries: [{ word, pronunciation,
    // parts: [{ pos, pronunciation ("" = the entry's), senses: [{ definition, examples }] }] }] }.
    // The word itself comes first, then what it is a form of ("left": left, leave).
    Q_INVOKABLE QVariantMap search(const QString &query) const;
    QVariantList entries(const QString &word) const;

    // "define run", "definition of run", "run meaning" -> "run"; "" when nobody asked
    static QString askedFor(const QString &query);
    static QString fold(const QString &word);   // as in gen-dictionary.py
    // regular forms: computers -> (computer, n); only a guess until the word is found with that part of speech
    static QList<QPair<QString, char>> baseForms(const QString &folded);

private:
    bool open() const;
    quint32 u32(qint64 at) const;
    quint8 u8(qint64 at) const;
    QByteArrayView string(qint64 &at) const;
    int find(const QByteArray &key) const;
    QVariantList read(int key, char first, QList<QPair<quint32, char>> *lemmas) const;

    QString m_path;
    mutable QFile m_file;
    mutable const uchar *m_data = nullptr;
    mutable qint64 m_size = 0;
    mutable quint32 m_keys = 0, m_index = 0;
    mutable bool m_tried = false;
};
