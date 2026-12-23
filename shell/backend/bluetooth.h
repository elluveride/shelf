#pragma once
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class QDBusServiceWatcher;

// BlueZ over D-Bus (org.bluez on the system bus) for Control Center's Bluetooth module and Settings > Bluetooth:
// the adapter (power, discovery), paired devices (Connect / Disconnect / Forget) and nearby ones (pair + connect;
// the pairing code alert itself is shelf-net-agent's org.bluez.Agent1). Idle until a UI sets `active`; then it reads
// the object tree once and follows BlueZ's signals. bluetooth.service stopped / no adapter = `available` false
// ("Bluetooth unavailable"); it never D-Bus-activates bluetoothd (checks the name is owned first).
class Bluetooth : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool serviceRunning READ serviceRunning NOTIFY changed)   // bluetoothd is on the bus (maybe no adapter)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    Q_PROPERTY(bool discovering READ discovering NOTIFY changed)
    Q_PROPERTY(QString adapterName READ adapterName NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)   // paired: [{path,name,address,icon,connected,busy}]
    Q_PROPERTY(QVariantList nearby READ nearby NOTIFY changed)     // discovered, not paired, named: same keys
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)    // raw BlueZ error of the last action, "" = fine
    Q_PROPERTY(QString errorText READ errorText NOTIFY changed)    // ... for people; "" when they cancelled it themselves

public:
    using Interfaces = QMap<QString, QVariantMap>;
    using ManagedObjects = QMap<QDBusObjectPath, Interfaces>;

    explicit Bluetooth(QObject *parent = nullptr);
    // tests: a private bus standing in for the system bus
    Bluetooth(const QDBusConnection &bus, QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool a);
    bool available() const { return m_available; }
    bool serviceRunning() const { return m_serviceRunning; }
    bool loading() const { return m_loading; }
    bool powered() const { return m_powered; }
    bool discovering() const { return m_discovering; }
    QString adapterName() const { return m_adapterName; }
    QVariantList devices() const { return m_devices; }
    QVariantList nearby() const { return m_nearby; }
    QString lastError() const { return m_error; }
    QString errorText() const { return errorTextFor(m_error, m_errorDevice); }
    static QString errorTextFor(const QString &error, const QString &device);

    Q_INVOKABLE void setPowered(bool on);
    Q_INVOKABLE void setDiscovering(bool on);
    Q_INVOKABLE void connectDevice(const QString &path);
    Q_INVOKABLE void disconnectDevice(const QString &path);
    Q_INVOKABLE void pairDevice(const QString &path);     // Pair (agent asks for the code), then Trusted + Connect
    Q_INVOKABLE void forgetDevice(const QString &path);   // Adapter1.RemoveDevice: unpairs
    Q_INVOKABLE void refresh();

    struct State {
        bool hasAdapter = false;
        QString adapterPath, adapterName;
        bool powered = false, discovering = false;
        QVariantList devices, nearby;
    };
    // GetManagedObjects -> what the UI shows (first adapter; nearby = unpaired devices that have a real name,
    // strongest signal first; paired: connected first, then by name). Public for tests.
    static State parse(const ManagedObjects &objects, const QSet<QString> &busy = {});

Q_SIGNALS:
    void activeChanged();
    void changed();

private Q_SLOTS:
    void scheduleRefresh();

private:
    void init();
    void ownerChanged();
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
              int timeoutMs, std::function<void(bool ok, const QString &error)> done);
    void setProperty(const QString &path, const QString &iface, const QString &prop, const QVariant &v,
                     std::function<void(bool, const QString &)> done = {});
    void setBusy(const QString &path, bool b);
    void apply(const State &s);
    void setError(const QString &e, const QString &path = {});
    void begin(const QString &path);   // an action starts: busy, and the previous error is over

    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    QTimer m_debounce, m_poll;
    bool m_active = false;
    bool m_subscribed = false;
    bool m_fetching = false;
    bool m_available = false;
    bool m_serviceRunning = false;
    bool m_loading = false;
    bool m_powered = false;
    bool m_discovering = false;
    bool m_wantDiscovery = false;
    QString m_adapterPath, m_adapterName, m_error, m_errorDevice;
    QVariantList m_devices, m_nearby;
    QSet<QString> m_busy;
};

Q_DECLARE_METATYPE(Bluetooth::Interfaces)
Q_DECLARE_METATYPE(Bluetooth::ManagedObjects)
