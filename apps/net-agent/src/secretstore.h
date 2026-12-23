#pragma once
#include <QByteArray>
#include <QDBusConnection>
#include <QMap>
#include <QString>

#include <optional>

// "Remember this password in my keychain": a minimal Secret Service client (org.freedesktop.secrets on the session
// bus; ksecretd/KWallet or gnome-keyring). Only ever touches an already running, UNLOCKED keychain: when the
// service isn't running or the collection is locked it does nothing, because unlocking would pop up the
// keychain's own (KDE) prompt. Items carry xdg:schema org.shelf.ServerPassword + protocol/server/port/user.
class SecretStore
{
public:
    using Attributes = QMap<QString, QString>;
    explicit SecretStore(const QDBusConnection &bus);

    static Attributes attributesFor(const QString &protocol, const QString &server, int port, const QString &user);
    struct Found {
        QString user;
        QByteArray secret;
    };
    // the first unlocked item matching (user may be empty: any user for that server)
    std::optional<Found> lookup(const Attributes &attrs);
    bool store(const Attributes &attrs, const QString &label, const QByteArray &secret);
    int remove(const Attributes &attrs);   // number of items deleted
    bool available() const;   // the keychain service is running (it is never activated from here)

private:
    QString openSession();
    QDBusConnection m_bus;
    QString m_session;
};
