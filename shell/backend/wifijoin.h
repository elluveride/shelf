#pragma once
#include <QByteArray>
#include <QDBusConnection>
#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

// Joins a Wi-Fi network through NetworkManager's D-Bus API (Control Center's Wi-Fi module and System Settings > Wi-Fi,
// macOS-style password). Saved networks are activated as they are (if their secret is wrong, NM asks the secret agent,
// shelf-net-agent, which shows the Golden Gate password alert); new ones go through AddAndActivateConnection with
// the key management the access point advertises, so NM stores the password the system way (like nmcli).
// The blocking D-Bus round trips run on a worker thread; finished() comes back on the caller's thread. After
// "activating" the attempt is followed until NetworkManager settles it, and ended() says how:
//   "connected"
//   "wrong-password"  a password typed for a new network was refused: the profile this join created (never any other
//                     one) is deleted again, so the caller can ask for the password once more. Only with
//                     setInlineRetry(true), i.e. while the caller can show that; else it's "agent" as well
//   "agent"           NM is asking the secret agent (shelf-net-agent) for the password, whose alert must be visible;
//                     the attempt goes on and another ended() follows
//   "failed"          anything else, or no result in time
class WifiJoin : public QObject
{
    Q_OBJECT
public:
    using Settings = QMap<QString, QVariantMap>;   // a{sa{sv}}
    explicit WifiJoin(QObject *parent = nullptr);
    // tests: a private bus standing in for the system bus
    WifiJoin(const QDBusConnection &bus, QObject *parent = nullptr);

    // NM's NM80211ApFlags / NM80211ApSecurityFlags -> "" (open), "wpa-psk", "sae", "owe", "wep", "8021x"
    static QString securityFor(uint flags, uint wpaFlags, uint rsnFlags);
    // the settings for AddAndActivateConnection of a new network
    // 8021x: PEAP / TTLS with MSCHAPv2 and `user`. With a `domain` the server's certificate must be from a system CA
    // and carry that name; without one it isn't checked (the caller says so to the user).
    static Settings newConnection(const QByteArray &ssid, const QString &security, const QString &password,
                                  const QString &user = {}, const QString &domain = {});
    // "WPA2", "WPA3", "WEP" for the alert text ("requires a WPA2 password")
    static QString securityLabel(const QString &security);

    // async; one join at a time (a new join stops following the previous one)
    // user (and domain): 802.1X networks only; one without a user or password ends in "enterprise"
    void join(const QString &ssid, const QString &password, const QString &user = {}, const QString &domain = {});
    bool busy() const { return m_busy; }
    void setInlineRetry(bool on) { m_inlineRetry = on; }

    struct Result {
        QString code;      // "activating" | "no-device" | "not-found" | "needs-password" | "enterprise" |
                           // "enterprise-certificate" (192-bit mode: client certificates only) | "failed"
        QString message = {};   // D-Bus error text for "failed"
        QString activeConnection = {};
        QString device = {};
        QString createdConnection = {};   // the profile AddAndActivateConnection made ("" for a saved network)
    };
    // the whole sequence, blocking (worker thread; tests)
    static Result joinBlocking(const QDBusConnection &bus, const QString &ssid, const QString &password,
                               const QString &user = {}, const QString &domain = {});

Q_SIGNALS:
    void finished(const QString &ssid, const QString &code, const QString &message);
    void ended(const QString &ssid, const QString &code);

private Q_SLOTS:
    void deviceStateChanged(uint state, uint old, uint reason);

private:
    void follow(const QString &ssid, const Result &r);
    void poll();
    void end(const QString &code);
    QDBusConnection m_bus;
    bool m_busy = false;
    QString m_ssid;
    Result m_attempt;
    bool m_following = false;
    bool m_agentAsked = false;
    bool m_inlineRetry = false;
    int m_generation = 0;
    QTimer m_poll;
    QElapsedTimer m_elapsed;
};
