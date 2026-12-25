#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

// Apple menu > Recent Items: recently used applications (Shelf's own launch history, recorded on every launch from
// the Dock, Spotlight, Apps, ...) and documents from the freedesktop recently-used list
// (~/.local/share/recently-used.xbel, written by Qt/KDE/GTK apps). How many of each = Settings > Menu Bar > "Recent
// documents, applications, and servers" (ShellSettings.recentItemsCount, 0 = None).
// "Clear Menu" empties Shelf's app history and hides the documents used up to now; it never rewrites
// recently-used.xbel, which other apps (Finder's Recents, file dialogs) share.
class RecentItems : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit RecentItems(QObject *parent = nullptr);
    // tests: explicit files
    RecentItems(const QString &historyFile, const QString &xbelFile, QObject *parent);
    static RecentItems *create(QQmlEngine *, QJSEngine *);

    struct Document {
        QUrl url;
        QString name;
        QString mimeType;
        QDateTime used;   // the newest of visited / modified / added
    };
    // recently-used.xbel -> documents, newest first, duplicates merged; only file:// bookmarks
    static QList<Document> parseXbel(const QByteArray &xml);

    // records an app launch (desktop id); the newest first, deduplicated, capped
    Q_INVOKABLE void noteApp(const QString &appId);
    // [appId] newest first (at most max)
    Q_INVOKABLE QStringList applications(int max) const;
    // [{url, name, mimeType, icon}] newest first, existing local files only, used after the last Clear Menu
    Q_INVOKABLE QVariantList documents(int max) const;
    Q_INVOKABLE void clear();
    void clockJumped(qint64 ms);   // the wall clock was set after Clear Menu: what was cleared stays so, new files show
    // SF symbol for a document row by its MIME type
    static QString symbolFor(const QString &mimeType);

    QString historyFile() const { return m_history; }

Q_SIGNALS:
    void changed();

private:
    struct History {
        QStringList apps;
        QDateTime clearedAt;
    };
    History load() const;
    void save(const History &h) const;
    bool m_clearedNow = false;   // Clear Menu was used while this shell ran
    QString m_history;
    QString m_xbel;
};
