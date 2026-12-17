#pragma once
// The portal interfaces whose UI is a single Shelf dialog, plus their pure argument mapping (tests).
#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QHash>
#include <QPointer>
#include <QVariantMap>

#include "portaltypes.h"

class PanelHost;

// One open dialog's answer channel: QML calls finish(response, results) once.
class DialogRequest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool finished READ isFinished NOTIFY finishedChanged)
public:
    using Mapper = std::function<QVariantMap(const QVariantMap &)>;
    DialogRequest(const QDBusMessage &call, const QDBusObjectPath &handle, Mapper mapper, QObject *parent);
    bool isFinished() const { return m_finished; }
    Q_INVOKABLE void finish(uint response, const QVariantMap &results);
    QPointer<QObject> window;
    int forcedResponse = -1;   // reply this response whatever the user picked (Wallpaper: never "done")
    bool replies = true;       // false: the owner replies itself after done() (Screenshot captures first)
Q_SIGNALS:
    void finishedChanged();
    void done(uint response, const QVariantMap &results, const QVariantMap &raw);

private:
    QDBusMessage m_call;
    Mapper m_mapper;
    bool m_finished = false;
};

namespace Dialogs
{
void install(QObject *root, PanelHost *host);

// AppChooser: desktop ids -> [{ id, name, icon }] (unknown ids keep their id as the name); last_choice first-class
QVariantList appEntries(const QStringList &desktopIds);
// The QML properties of the Open With dialog for a ChooseApplication call
QVariantMap appChooserProps(const QString &appId, const QStringList &choices, const QVariantMap &options);
// Access: options -> QML properties (choices, labels, icon); results [[id, value], ...] -> a(ss)
QVariantMap accessProps(const QString &appId, const QString &title, const QString &subtitle, const QString &body,
                        const QVariantMap &options);
QVariantMap accessResults(const QVariantMap &qmlResults);
// "org.mozilla.firefox" -> "Firefox" (desktop entry name), "" -> "An app"
QString appDisplayName(const QString &appId);
QString appIconName(const QString &appId);
} // namespace Dialogs

class AppChooserPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.AppChooser")
public:
    AppChooserPortal(QObject *parent, PanelHost *host);
public Q_SLOTS:
    uint ChooseApplication(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                           const QStringList &choices, const QVariantMap &options, const QDBusMessage &message,
                           QVariantMap &results);
    void UpdateChoices(const QDBusObjectPath &handle, const QStringList &choices);

private:
    PanelHost *m_host;
    QHash<QString, QPointer<DialogRequest>> m_open;
};

class AccessPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Access")
public:
    AccessPortal(QObject *parent, PanelHost *host);
public Q_SLOTS:
    uint AccessDialog(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                      const QString &title, const QString &subtitle, const QString &body, const QVariantMap &options,
                      const QDBusMessage &message, QVariantMap &results);

private:
    PanelHost *m_host;
};

class AccountPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Account")
public:
    AccountPortal(QObject *parent, PanelHost *host);
public Q_SLOTS:
    uint GetUserInformation(const QDBusObjectPath &handle, const QString &app_id, const QString &window,
                            const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);

private:
    PanelHost *m_host;
};

// Web apps / launchers an app wants to add (browsers' "Install as app"): a Shelf alert instead of KDE's editor.
class DynamicLauncherPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.DynamicLauncher")
    Q_PROPERTY(uint SupportedLauncherTypes READ supportedLauncherTypes CONSTANT)   // 1 application | 2 webapp
public:
    DynamicLauncherPortal(QObject *parent, PanelHost *host);
    uint supportedLauncherTypes() const { return 3; }
public Q_SLOTS:
    uint PrepareInstall(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                        const QString &name, const QDBusVariant &icon_v, const QVariantMap &options,
                        const QDBusMessage &message, QVariantMap &results);
    // No silent installs: apps must go through PrepareInstall's dialog (2 = not allowed)
    uint RequestInstallToken(const QString &app_id, const QVariantMap &options) { Q_UNUSED(app_id) Q_UNUSED(options) return 2; }

private:
    PanelHost *m_host;
};

class WallpaperPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Wallpaper")
public:
    WallpaperPortal(QObject *parent, PanelHost *host);
public Q_SLOTS:
    uint SetWallpaperURI(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                         const QString &uri, const QVariantMap &options, const QDBusMessage &message);

private:
    PanelHost *m_host;
};
