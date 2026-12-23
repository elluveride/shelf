#include "bluetooth.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
const QString kService = u"org.bluez"_s;
const QString kAdapter = u"org.bluez.Adapter1"_s;
const QString kDevice = u"org.bluez.Device1"_s;
constexpr int kPairTimeoutMs = 120000;   // the user reads and confirms a code on two screens
constexpr int kConnectTimeoutMs = 30000;
constexpr int kPollMs = 5000;            // safety net next to the signals while a UI is open

bool isAddressName(const QString &name, const QString &address)
{
    // BlueZ names unnamed devices after their address ("AA-BB-CC-DD-EE-FF")
    return name.isEmpty() || name == address || name == QString(address).replace(u':', u'-');
}
}

Bluetooth::Bluetooth(QObject *parent)
    : Bluetooth(QDBusConnection::systemBus(), parent)
{
}

Bluetooth::Bluetooth(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    init();
}

void Bluetooth::init()
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<ManagedObjects>();
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, &Bluetooth::refresh);
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &Bluetooth::refresh);
}

void Bluetooth::setActive(bool a)
{
    if (a == m_active)
        return;
    m_active = a;
    Q_EMIT activeChanged();
    if (!m_active) {
        m_poll.stop();
        if (m_wantDiscovery)
            setDiscovering(false);   // discovery only while a list is on screen, like macOS
        return;
    }
    if (!m_watcher && m_bus.isConnected()) {
        m_watcher = new QDBusServiceWatcher(kService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Bluetooth::ownerChanged);
    }
    if (!m_subscribed && m_bus.isConnected()) {
        // any change below org.bluez -> one debounced re-read of the tree (devices come and go in bursts)
        m_bus.connect(kService, u"/"_s, u"org.freedesktop.DBus.ObjectManager"_s, u"InterfacesAdded"_s, this,
                      SLOT(scheduleRefresh()));
        m_bus.connect(kService, u"/"_s, u"org.freedesktop.DBus.ObjectManager"_s, u"InterfacesRemoved"_s, this,
                      SLOT(scheduleRefresh()));
        m_bus.connect(kService, QString(), u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                      SLOT(scheduleRefresh()));
        m_subscribed = true;
    }
    m_loading = true;
    Q_EMIT changed();
    ownerChanged();
    m_poll.start();
}

void Bluetooth::ownerChanged()
{
    const bool owned = m_bus.isConnected() && m_bus.interface()
                       && m_bus.interface()->isServiceRegistered(kService).value();
    m_serviceRunning = owned;
    if (!owned) {   // bluetooth.service stopped: never activate it from here
        apply(State{});
        m_loading = false;
        Q_EMIT changed();
        return;
    }
    refresh();
}

void Bluetooth::scheduleRefresh()
{
    if (m_active)
        m_debounce.start();
}

void Bluetooth::refresh()
{
    if (m_fetching || !m_bus.isConnected())
        return;
    if (!m_bus.interface() || !m_bus.interface()->isServiceRegistered(kService).value()) {
        m_serviceRunning = false;
        apply(State{});
        m_loading = false;
        Q_EMIT changed();
        return;
    }
    m_serviceRunning = true;
    m_fetching = true;
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, u"/"_s, u"org.freedesktop.DBus.ObjectManager"_s,
                                                      u"GetManagedObjects"_s);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_fetching = false;
        QDBusPendingReply<ManagedObjects> r = *w;
        m_loading = false;
        apply(r.isValid() ? parse(r.value(), m_busy) : State{});
    });
}

Bluetooth::State Bluetooth::parse(const ManagedObjects &objects, const QSet<QString> &busy)
{
    State s;
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto a = it.value().constFind(kAdapter);
        if (a == it.value().constEnd())
            continue;
        if (s.hasAdapter && it.key().path() > s.adapterPath)
            continue;   // several controllers: the first (hci0), like bluetoothctl's default
        s.hasAdapter = true;
        s.adapterPath = it.key().path();
        s.adapterName = a->value(u"Alias"_s, a->value(u"Name"_s)).toString();
        s.powered = a->value(u"Powered"_s).toBool();
        s.discovering = a->value(u"Discovering"_s).toBool();
    }
    if (!s.hasAdapter)
        return s;
    struct Dev { QVariantMap map; bool connected; int rssi; QString name; };
    QList<Dev> paired, nearby;
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto d = it.value().constFind(kDevice);
        if (d == it.value().constEnd())
            continue;
        const QString path = it.key().path();
        if (d->value(u"Adapter"_s).value<QDBusObjectPath>().path() != s.adapterPath
            && !path.startsWith(s.adapterPath + u'/'))
            continue;
        const QString address = d->value(u"Address"_s).toString();
        QString name = d->value(u"Alias"_s).toString();
        if (isAddressName(name, address))
            name = d->value(u"Name"_s).toString();
        const bool isPaired = d->value(u"Paired"_s).toBool() || d->value(u"Bonded"_s).toBool();
        const bool connected = d->value(u"Connected"_s).toBool();
        const bool hasRssi = d->contains(u"RSSI"_s);
        const int rssi = hasRssi ? d->value(u"RSSI"_s).toInt() : -1000;
        if (!isPaired && (isAddressName(name, address) || !hasRssi))
            continue;   // unnamed beacons, and stale cached devices that aren't in range now
        if (isAddressName(name, address))
            name = address;
        QVariantMap m{{u"path"_s, path}, {u"name"_s, name}, {u"address"_s, address},
                      {u"icon"_s, d->value(u"Icon"_s).toString()}, {u"connected"_s, connected},
                      {u"paired"_s, isPaired}, {u"busy"_s, busy.contains(path)}};
        (isPaired ? paired : nearby) << Dev{m, connected, rssi, name};
    }
    std::stable_sort(paired.begin(), paired.end(), [](const Dev &a, const Dev &b) {
        if (a.connected != b.connected)
            return a.connected;
        return a.name.localeAwareCompare(b.name) < 0;
    });
    std::stable_sort(nearby.begin(), nearby.end(), [](const Dev &a, const Dev &b) { return a.rssi > b.rssi; });
    for (const Dev &d : std::as_const(paired))
        s.devices << d.map;
    for (const Dev &d : std::as_const(nearby))
        s.nearby << d.map;
    return s;
}

void Bluetooth::apply(const State &s)
{
    m_available = s.hasAdapter;
    m_adapterPath = s.adapterPath;
    m_adapterName = s.adapterName;
    m_powered = s.powered;
    m_discovering = s.discovering;
    m_devices = s.devices;
    m_nearby = s.nearby;
    Q_EMIT changed();
}

void Bluetooth::setError(const QString &e, const QString &path)
{
    m_error = e;
    m_errorDevice.clear();
    for (const QVariantList &list : {m_devices, m_nearby})
        for (const QVariant &v : list)
            if (!path.isEmpty() && v.toMap().value(u"path"_s).toString() == path)
                m_errorDevice = v.toMap().value(u"name"_s).toString();
    Q_EMIT changed();
}

QString Bluetooth::errorTextFor(const QString &error, const QString &device)
{
    // Cancel on the pairing alert, or on the device: nothing to explain
    if (error.isEmpty() || error.contains(u"AuthenticationCanceled"_s) || error.contains(u"AuthenticationRejected"_s))
        return {};
    const QString name = device.isEmpty() ? tr("the device") : u"\u201c"_s + device + u"\u201d"_s;
    if (error.contains(u"Authentication"_s))
        return tr("Couldn\u2019t pair with %1. Check the code and try again.").arg(name);
    if (error.contains(u"NotReady"_s) || error.contains(u"Blocked"_s) || device.isEmpty())
        return tr("Bluetooth couldn\u2019t do that. Turn it off and on, then try again.");
    return tr("Couldn\u2019t connect to %1. Make sure it\u2019s turned on and in range.").arg(name);
}

void Bluetooth::begin(const QString &path)
{
    m_error.clear();
    m_errorDevice.clear();
    setBusy(path, true);
}

void Bluetooth::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
                     int timeoutMs, std::function<void(bool, const QString &)> done)
{
    if (!m_available || path.isEmpty() || !path.startsWith(u"/org/bluez/"_s)) {
        if (done)
            done(false, u"Bluetooth isn\u2019t available"_s);
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, path, iface, method);
    msg.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, timeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        const bool ok = reply.type() == QDBusMessage::ReplyMessage;
        if (done)
            done(ok, ok ? QString() : reply.errorName() + u": "_s + reply.errorMessage());
    });
}

void Bluetooth::setProperty(const QString &path, const QString &iface, const QString &prop, const QVariant &v,
                            std::function<void(bool, const QString &)> done)
{
    call(path, u"org.freedesktop.DBus.Properties"_s, u"Set"_s, {iface, prop, QVariant::fromValue(QDBusVariant(v))},
         5000, std::move(done));
}

void Bluetooth::setBusy(const QString &path, bool b)
{
    if (b)
        m_busy.insert(path);
    else
        m_busy.remove(path);
    for (QVariantList *list : {&m_devices, &m_nearby})
        for (QVariant &v : *list) {
            QVariantMap m = v.toMap();
            if (m.value(u"path"_s).toString() == path) {
                m[u"busy"_s] = b;
                v = m;
            }
        }
    Q_EMIT changed();
}

void Bluetooth::setPowered(bool on)
{
    setProperty(m_adapterPath, kAdapter, u"Powered"_s, on, [this](bool ok, const QString &e) {
        if (!ok)
            setError(e);
        refresh();
    });
}

void Bluetooth::setDiscovering(bool on)
{
    m_wantDiscovery = on;
    if (!m_available || on == m_discovering)
        return;
    call(m_adapterPath, kAdapter, on ? u"StartDiscovery"_s : u"StopDiscovery"_s, {}, 5000,
         [this](bool, const QString &) { refresh(); });
}

void Bluetooth::connectDevice(const QString &path)
{
    begin(path);
    call(path, kDevice, u"Connect"_s, {}, kConnectTimeoutMs, [this, path](bool ok, const QString &e) {
        setBusy(path, false);
        if (!ok)
            setError(e, path);
        refresh();
    });
}

void Bluetooth::disconnectDevice(const QString &path)
{
    begin(path);
    call(path, kDevice, u"Disconnect"_s, {}, kConnectTimeoutMs, [this, path](bool ok, const QString &e) {
        setBusy(path, false);
        if (!ok)
            setError(e, path);
        refresh();
    });
}

void Bluetooth::pairDevice(const QString &path)
{
    begin(path);
    call(path, kDevice, u"Pair"_s, {}, kPairTimeoutMs, [this, path](bool ok, const QString &e) {
        if (!ok) {   // Canceled / Rejected / AuthenticationFailed: the agent's alert said so already
            setBusy(path, false);
            setError(e, path);
            refresh();
            return;
        }
        // macOS: a device you paired is trusted and connected at once
        setProperty(path, kDevice, u"Trusted"_s, true, [this, path](bool, const QString &) {
            call(path, kDevice, u"Connect"_s, {}, kConnectTimeoutMs, [this, path](bool ok2, const QString &e2) {
                setBusy(path, false);
                if (!ok2)
                    setError(e2, path);
                refresh();
            });
        });
    });
}

void Bluetooth::forgetDevice(const QString &path)
{
    begin(path);
    call(m_adapterPath, kAdapter, u"RemoveDevice"_s, {QVariant::fromValue(QDBusObjectPath(path))}, 10000,
         [this, path](bool ok, const QString &e) {
             setBusy(path, false);
             if (!ok)
                 setError(e, path);
             refresh();
         });
}
