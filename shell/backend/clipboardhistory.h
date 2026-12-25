#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

class QMimeData;

// Spotlight's Clipboard scope (IDEA.md 5.4; macOS 26 added it): what was copied in the last hours, newest first.
// Held in memory only, never on disk; gone at logout, after clipboardHistory.keepHours, or with clear(). Copies that a
// password manager marks as secret (x-kde-passwordManagerHint) are never taken.
class ClipboardHistory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int revision READ revision NOTIFY changed)   // bind searches to it
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)   // off forgets everything

public:
    struct Entry {
        int id = 0;
        QString kind;   // "text" | "link" | "files" | "image"
        QString text;
        QStringList urls;
        QByteArray png;
        QDateTime time;
    };
    explicit ClipboardHistory(QObject *parent = nullptr);          // follows the clipboard
    ClipboardHistory(bool follow, QObject *parent);                // tests: no clipboard
    static ClipboardHistory *create(QQmlEngine *, QJSEngine *);

    int revision() const { return m_revision; }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    const QList<Entry> &entries() const { return m_entries; }

    // rows {id, kind, name, detail, symbol}; "" = everything
    Q_INVOKABLE QVariantList search(const QString &query, int limit) const;
    Q_INVOKABLE bool use(int id);      // back onto the clipboard, ready to paste
    Q_INVOKABLE void clear();
    // the text selected in some app (the primary selection), for App menu > Services; read now and never kept
    Q_INVOKABLE static QString selectedText();

    void take(const QMimeData *mime, const QDateTime &now);
    void expire(const QDateTime &now);
    void clockJumped(qint64 ms);   // the wall clock was set: nothing got older or younger by it
    static bool isSecret(const QMimeData *mime);
    static QMimeData *toMime(const Entry &e);

Q_SIGNALS:
    void changed();
    void enabledChanged();

private:
    void touch() { ++m_revision; Q_EMIT changed(); }
    QList<Entry> m_entries;
    QTimer m_expiry;
    int m_nextId = 1, m_revision = 0;
    bool m_enabled = true, m_follow = false;
};
