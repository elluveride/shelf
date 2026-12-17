#pragma once
#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QDBusConnection;

// Joins a Wi-Fi network through NetworkManager's D-Bus API (Control Center's Wi-Fi module, macOS-style inline
// password). Saved networks are activated as they are (if their secret is wrong, NM asks the secret agent,
// shelf-net-agent, which shows the Golden Gate password alert); new ones go through AddAndActivateConnection with
// the key management the access point advertises, so NM stores the password the system way (like nmcli).
// The blocking D-Bus round trips run on a worker thread; finished() comes back on the caller's thread.
class WifiJoin : public QObject
{
    Q_OBJECT
public:
    using Settings = QMap<QString, QVariantMap>;   // a{sa{sv}}
    explicit WifiJoin(QObject *parent = nullptr);

    // NM's NM80211ApFlags / NM80211ApSecurityFlags -> "" (open), "wpa-psk", "sae", "owe", "wep", "8021x"
    static QString securityFor(uint flags, uint wpaFlags, uint rsnFlags);
    // the settings for AddAndActivateConnection of a new network
    static Settings newConnection(const QByteArray &ssid, const QString &security, const QString &password);
    // "WPA2", "WPA3", "WEP" for the alert text ("requires a WPA2 password")
    static QString securityLabel(const QString &security);

    // async; one join at a time
    void join(const QString &ssid, const QString &password);
    bool busy() const { return m_busy; }

    struct Result {
        QString code;      // "activating" | "no-device" | "not-found" | "needs-password" | "enterprise" | "failed"
        QString message;   // D-Bus error text for "failed"
        QString activeConnection;
    };
    // the whole sequence, blocking (worker thread; tests)
    static Result joinBlocking(const QDBusConnection &bus, const QString &ssid, const QString &password);

Q_SIGNALS:
    void finished(const QString &ssid, const QString &code, const QString &message);

private:
    bool m_busy = false;
};
