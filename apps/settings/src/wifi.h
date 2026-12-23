#pragma once
#include <QDBusConnection>
#include <QMap>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "bluetooth.h"   // ManagedObjects (GetManagedObjects' a{oa{sa{sv}}})

class WifiJoin;

// Settings > Wi-Fi: NetworkManager over D-Bus. Idle until the pane sets `active`; then it reads NetworkManager's object
// tree and follows its signals. Joining is WifiJoin, the code Control Center uses. Everything asynchronous.
class Wifi : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool serviceRunning READ serviceRunning NOTIFY stateChanged)
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)   // NetworkManager runs and has a Wi-Fi device
    Q_PROPERTY(bool enabled READ enabled NOTIFY stateChanged)
    // the connected (or connecting) network, {} = none: {ssid, connected, secure, signal, security, ip, subnet,
    // router, dns, mac, channel, speed}
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    // signal in quarters (25..100). [{ssid, signal, secure, security, enterprise, active, inRange}]: known = saved (in range first), others = not saved
    Q_PROPERTY(QVariantList known READ known NOTIFY networksChanged)
    Q_PROPERTY(QVariantList others READ others NOTIFY networksChanged)
    Q_PROPERTY(QString joiningSsid READ joiningSsid NOTIFY joinChanged)
    Q_PROPERTY(QString error READ error NOTIFY joinChanged)          // the last action's problem, for people
    Q_PROPERTY(QString errorSsid READ errorSsid NOTIFY joinChanged)

public:
    using ManagedObjects = Bluetooth::ManagedObjects;
    using Settings = QMap<QString, QVariantMap>;
    explicit Wifi(QObject *parent = nullptr);
    Wifi(const QDBusConnection &bus, QObject *parent = nullptr);   // tests: a private stand-in system bus

    bool active() const { return m_active; }
    void setActive(bool a);
    bool loading() const { return m_loading; }
    bool serviceRunning() const { return m_state.running; }
    bool available() const { return !m_state.device.isEmpty(); }
    bool enabled() const { return m_state.enabled; }
    QVariantMap current() const { return m_state.current; }
    QVariantList known() const { return m_state.known; }
    QVariantList others() const { return m_state.others; }
    QString joiningSsid() const { return m_joining; }
    QString error() const { return m_error; }
    QString errorSsid() const { return m_errorSsid; }

    Q_INVOKABLE void setEnabled(bool on);
    // open and saved networks need no password; 802.1X ones a user, and optionally the server name to check
    Q_INVOKABLE void join(const QString &ssid, const QString &password = {}, const QString &user = {},
                          const QString &domain = {});
    Q_INVOKABLE void disconnectCurrent();
    Q_INVOKABLE void forget(const QString &ssid);   // deletes every saved profile with this name
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void refresh();

    struct State {
        bool running = false, enabled = false;
        QString device;
        QVariantMap current;
        QVariantList known, others;
    };
    // the object tree + each saved connection's settings (by path) -> what the pane shows. Public for tests.
    static State parse(const ManagedObjects &objects, const QMap<QString, Settings> &saved);
    static int channelFor(uint mhz);
    static QString subnetMask(uint prefix);
    static QString errorText(const QString &code, const QString &message);

Q_SIGNALS:
    void activeChanged();
    void stateChanged();
    void currentChanged();
    void networksChanged();
    void joinChanged();
    // a join's password (or user name) was refused, or NetworkManager wants one the list didn't announce
    void passwordNeeded(const QString &ssid);
    void joined(const QString &ssid);

private Q_SLOTS:
    void scheduleRefresh();

private:
    void fetchSettings(const ManagedObjects &objects);
    void apply(const State &s);
    void setError(const QString &ssid, const QString &text);
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
              const QString &ssid);

    QDBusConnection m_bus;
    QTimer m_debounce, m_poll;
    bool m_active = false, m_subscribed = false, m_fetching = false, m_again = false, m_loading = false, m_withUser = false;
    State m_state;
    QMap<QString, Settings> m_saved;
    WifiJoin *m_join = nullptr;
    QString m_joining, m_error, m_errorSsid;
};
