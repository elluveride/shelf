#pragma once
// Where GTK 4 windows have their buttons. As soon as a portal answers for the settings, GTK 4 takes the layout from there only and
// puts a single close button on the right when the answer has none; its own settings.ini no longer counts. KDE's backend has none.
// This one hands on what gtk-4.0/settings.ini says (shelf-app-theme writes it, or the user), and nothing else: xdg-desktop-portal
// puts the answers of all backends together (session/xdg-desktop-portal/kde-portals.conf). It lives in the shell, which runs anyway;
// without it, apps get what they got before.
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QMap>
#include <QVariantMap>

using PortalSettingsMap = QMap<QString, QVariantMap>;   // a{sa{sv}}

class PortalSettings : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Settings")
    Q_PROPERTY(uint version READ version CONSTANT)
public:
    explicit PortalSettings(QObject *parent);
    uint version() const { return 1; }
    static bool publish(QObject *parent, QDBusConnection bus);

    static PortalSettingsMap settings(const QStringList &namespaces, const QString &file);

public Q_SLOTS:
    void ReadAll(const QStringList &namespaces, const QDBusMessage &message, PortalSettingsMap &value);
    void Read(const QString &group, const QString &key, const QDBusMessage &message, QDBusVariant &value);

Q_SIGNALS:
    void SettingChanged(const QString &group, const QString &key, const QDBusVariant &value);   // part of the interface; GTK 4 reads it at the start
};
