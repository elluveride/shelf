#pragma once
#include <QDBusContext>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

class QDBusServiceWatcher;

// Dock badges and progress (IDEA.md 5.2) from the Unity LauncherEntry signal Firefox, Chromium, Electron, Telegram and
// KDE apps send: com.canonical.Unity.LauncherEntry.Update(application://<id>.desktop, {count, count-visible, progress,
// progress-visible, urgent}). libunity only sends while com.canonical.Unity is owned, so this owns it.
class LauncherEntries : public QObject, protected QDBusContext
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    struct Entry {
        QString sender;
        QVariantMap state;
    };
    explicit LauncherEntries(QObject *parent);
    static LauncherEntries *create(QQmlEngine *, QJSEngine *);
    int revision() const { return m_revision; }
    // what the Dock tile shows: badge text ("" = none; "99+" past 99) and progress 0..1 (-1 = none)
    Q_INVOKABLE QString badge(const QString &appId) const;
    Q_INVOKABLE qreal progress(const QString &appId) const;
    // A picture in place of the icon while the app runs, as a data: URL ("" = none). Shelf's own key "shelf-picture", a PNG of at most
    // 1024 x 1024 in Apple's icon grid: Activity Monitor > View > Dock Icon
    Q_INVOKABLE QString picture(const QString &appId) const;

    // The app's own part of its tile's menu, Shelf's own key "shelf-menu": a JSON list of {"text", "id", "checked", "disabled", "separator",
    // "children"} (one level). A choice goes back to the app that sent it: org.shelf.DockMenu.Activate(id) at /org/shelf/DockMenu
    Q_INVOKABLE QVariantList menu(const QString &appId) const;
    Q_INVOKABLE void chooseMenu(const QString &appId, const QString &id) const;

    void apply(const QString &sender, const QString &appUri, const QVariantMap &changes);
    void forget(const QString &sender);
    static QString idFromUri(const QString &uri);

public Q_SLOTS:
    void onUpdate(const QString &appUri, const QVariantMap &changes);

Q_SIGNALS:
    void changed();
    void badgeShown(const QString &appId);   // an app's badge appeared: Settings > Notifications lists the app

private:
    QHash<QString, Entry> m_entries;   // by desktop id
    QDBusServiceWatcher *m_watch = nullptr;
    int m_revision = 0;
};
