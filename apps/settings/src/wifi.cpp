#include "wifi.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

#include <algorithm>
#include <memory>

#include "wifijoin.h"

using namespace Qt::StringLiterals;

namespace {
const QString kNM = u"org.freedesktop.NetworkManager"_s;
const QString kNMPath = u"/org/freedesktop/NetworkManager"_s;
const QString kProps = u"org.freedesktop.DBus.Properties"_s;
const QString kObjectManager = u"org.freedesktop.DBus.ObjectManager"_s;
const QString kConnection = kNM + u".Settings.Connection"_s;
constexpr int kTimeoutMs = 10000;
constexpr int kPollMs = 5000;   // safety net next to the signals while the pane is open
constexpr uint kDeviceTypeWifi = 2;
constexpr uint kActiveActivating = 1, kActiveActivated = 2;

QString objectPath(const QVariant &v) { return v.value<QDBusObjectPath>().path(); }

// aa{sv} (AddressData, NameserverData)
QList<QVariantMap> maps(const QVariant &v)
{
    QList<QVariantMap> out;
    if (v.canConvert<QDBusArgument>()) {
        const QDBusArgument a = v.value<QDBusArgument>();
        if (a.currentType() == QDBusArgument::ArrayType)
            a >> out;
    }
    return out;
}
}

Wifi::Wifi(QObject *parent)
    : Wifi(QDBusConnection::systemBus(), parent)
{
}

Wifi::Wifi(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    qDBusRegisterMetaType<Settings>();
    qDBusRegisterMetaType<ManagedObjects>();
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, &Wifi::refresh);
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &Wifi::refresh);
}

void Wifi::setActive(bool a)
{
    if (a == m_active)
        return;
    m_active = a;
    Q_EMIT activeChanged();
    if (m_join)
        m_join->setInlineRetry(a);
    if (!a) {
        m_poll.stop();
        clearError();
        return;
    }
    if (!m_subscribed && m_bus.isConnected()) {
        const QString root = u"/org/freedesktop"_s;
        m_bus.connect(kNM, root, kObjectManager, u"InterfacesAdded"_s, this, SLOT(scheduleRefresh()));
        m_bus.connect(kNM, root, kObjectManager, u"InterfacesRemoved"_s, this, SLOT(scheduleRefresh()));
        m_bus.connect(kNM, QString(), kProps, u"PropertiesChanged"_s, this, SLOT(scheduleRefresh()));
        m_subscribed = true;
    }
    m_loading = true;
    Q_EMIT stateChanged();
    refresh();
    m_poll.start();
}

void Wifi::scheduleRefresh()
{
    if (m_active && !m_debounce.isActive())   // not restarted: a busy NetworkManager must not starve the list
        m_debounce.start();
}

void Wifi::refresh()
{
    if (m_fetching) {
        m_again = true;   // what is being read may predate the change that asked
        return;
    }
    if (!m_bus.isConnected() || !m_bus.interface() || !m_bus.interface()->isServiceRegistered(kNM).value()) {
        m_loading = false;
        apply(State{});
        Q_EMIT stateChanged();
        return;
    }
    m_fetching = true;
    const QDBusMessage m = QDBusMessage::createMethodCall(kNM, u"/org/freedesktop"_s, kObjectManager, u"GetManagedObjects"_s);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, kTimeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<ManagedObjects> r = *w;
        fetchSettings(r.isValid() ? r.value() : ManagedObjects());
    });
}

// GetSettings of every saved connection (never the secrets), then one apply()
void Wifi::fetchSettings(const ManagedObjects &objects)
{
    struct Batch { int left = 0; QMap<QString, Settings> saved; };
    auto batch = std::make_shared<Batch>();
    const auto done = [this, batch, objects] {
        m_saved = batch->saved;
        m_fetching = false;
        const bool first = m_loading;
        m_loading = false;
        apply(parse(objects, m_saved));
        if (first) {
            Q_EMIT stateChanged();
            if (available() && enabled()) {   // a fresh scan when the pane opens; "too soon" errors don't matter
                QDBusMessage scan = QDBusMessage::createMethodCall(kNM, m_state.device, kNM + u".Device.Wireless"_s,
                                                                   u"RequestScan"_s);
                scan.setArguments({QVariantMap()});
                m_bus.asyncCall(scan, kTimeoutMs);
            }
        }
        if (m_again) {
            m_again = false;
            scheduleRefresh();
        }
    };
    QStringList paths;
    for (auto it = objects.begin(); it != objects.end(); ++it)
        if (it.value().contains(kConnection))
            paths << it.key().path();
    if (paths.isEmpty()) {
        done();
        return;
    }
    batch->left = int(paths.size());
    for (const QString &p : std::as_const(paths)) {
        const QDBusMessage m = QDBusMessage::createMethodCall(kNM, p, kConnection, u"GetSettings"_s);
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, kTimeoutMs), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [w, p, batch, done] {
            w->deleteLater();
            const QDBusPendingReply<Settings> r = *w;
            if (r.isValid())
                batch->saved.insert(p, r.value());
            if (--batch->left == 0)
                done();
        });
    }
}

int Wifi::channelFor(uint mhz)
{
    if (mhz == 2484)
        return 14;
    if (mhz >= 2412 && mhz < 2484)
        return int(mhz - 2407) / 5;
    if (mhz >= 5955)
        return int(mhz - 5950) / 5;
    if (mhz >= 5160)
        return int(mhz - 5000) / 5;
    return 0;
}

QString Wifi::subnetMask(uint prefix)
{
    if (prefix > 32)
        return {};
    const quint32 m = prefix == 0 ? 0 : ~quint32(0) << (32 - prefix);
    return u"%1.%2.%3.%4"_s.arg(m >> 24).arg((m >> 16) & 255).arg((m >> 8) & 255).arg(m & 255);
}

// in quarters: the raw strength changes every few seconds and would redraw the list each time
static int bars(int signal) { return std::clamp((signal + 24) / 25 * 25, 0, 100); }

static QString securityName(const QString &security)
{
    return security.isEmpty() || security == u"owe" ? QString() : WifiJoin::securityLabel(security);
}

Wifi::State Wifi::parse(const ManagedObjects &objects, const QMap<QString, Settings> &saved)
{
    State s;
    const auto props = [&objects](const QString &path, const QString &iface) {
        return objects.value(QDBusObjectPath(path)).value(iface);
    };
    const QVariantMap nm = props(kNMPath, kNM);
    s.running = !nm.isEmpty();
    s.enabled = nm.value(u"WirelessEnabled"_s).toBool();
    QVariantMap dev;
    for (auto it = objects.begin(); it != objects.end() && s.device.isEmpty(); ++it) {
        const QVariantMap d = it.value().value(kNM + u".Device"_s);
        if (d.value(u"DeviceType"_s).toUInt() == kDeviceTypeWifi) {
            s.device = it.key().path();
            dev = d;
        }
    }

    struct Net { int signal = 0; QString security; bool inRange = false, known = false; };
    QMap<QString, Net> nets;
    if (!s.device.isEmpty() && s.enabled) {
        for (const auto &ifaces : objects) {
            const auto ap = ifaces.constFind(kNM + u".AccessPoint"_s);
            if (ap == ifaces.constEnd())
                continue;
            const QString ssid = QString::fromUtf8(ap->value(u"Ssid"_s).toByteArray());
            if (ssid.isEmpty())
                continue;   // hidden networks have no name to show
            Net &n = nets[ssid];
            const int strength = ap->value(u"Strength"_s).toInt();
            if (!n.inRange || strength > n.signal) {   // several access points: the strongest speaks for the network
                n.signal = strength;
                n.security = WifiJoin::securityFor(ap->value(u"Flags"_s).toUInt(), ap->value(u"WpaFlags"_s).toUInt(),
                                                   ap->value(u"RsnFlags"_s).toUInt());
            }
            n.inRange = true;
        }
    }
    const auto ssidOf = [&saved](const QString &connection) {
        return QString::fromUtf8(saved.value(connection).value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray());
    };
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        const QVariantMap c = it->value(u"connection"_s);
        const QString ssid = ssidOf(it.key());
        if (c.value(u"type"_s).toString() != u"802-11-wireless" || ssid.isEmpty())
            continue;
        Net &n = nets[ssid];
        n.known = true;
        if (!n.inRange) {
            const QString km = it->value(u"802-11-wireless-security"_s).value(u"key-mgmt"_s).toString();
            n.security = km.startsWith(u"wpa-eap") || km == u"ieee8021x" ? u"8021x"_s : km == u"none" ? u"wep"_s : km;
        }
    }

    // the device's active connection: connected, or on its way
    QString activeSsid;
    const QVariantMap ac = props(objectPath(dev.value(u"ActiveConnection"_s)), kNM + u".Connection.Active"_s);
    const uint state = ac.value(u"State"_s).toUInt();
    if (s.enabled && (state == kActiveActivating || state == kActiveActivated)) {
        activeSsid = ssidOf(objectPath(ac.value(u"Connection"_s)));
        if (!activeSsid.isEmpty()) {
            const Net n = nets.value(activeSsid);
            QVariantMap c{{u"ssid"_s, activeSsid}, {u"connected"_s, state == kActiveActivated}, {u"signal"_s, bars(n.signal)},
                          {u"secure"_s, !securityName(n.security).isEmpty()},
                          {u"security"_s, securityName(n.security)}, {u"mac"_s, dev.value(u"HwAddress"_s).toString()}};
            const QVariantMap ip = props(objectPath(dev.value(u"Ip4Config"_s)), kNM + u".IP4Config"_s);
            if (const auto a = maps(ip.value(u"AddressData"_s)); !a.isEmpty()) {
                c[u"ip"_s] = a.first().value(u"address"_s).toString();
                c[u"subnet"_s] = subnetMask(a.first().value(u"prefix"_s).toUInt());
            }
            c[u"router"_s] = ip.value(u"Gateway"_s).toString();
            QStringList dns;
            for (const QVariantMap &d : maps(ip.value(u"NameserverData"_s)))
                dns << d.value(u"address"_s).toString();
            c[u"dns"_s] = dns.join(u", "_s);
            const QVariantMap wl = props(s.device, kNM + u".Device.Wireless"_s);
            const uint mhz = props(objectPath(wl.value(u"ActiveAccessPoint"_s)), kNM + u".AccessPoint"_s)
                                 .value(u"Frequency"_s).toUInt();
            if (const int ch = channelFor(mhz))
                c[u"channel"_s] = u"%1 (%2 GHz)"_s.arg(ch).arg(mhz >= 5955 ? u"6"_s : mhz >= 5000 ? u"5"_s : u"2.4"_s);
            if (const uint kbit = wl.value(u"Bitrate"_s).toUInt())
                c[u"speed"_s] = u"%1 Mbps"_s.arg(kbit / 1000);
            s.current = c;
        }
    }

    for (auto it = nets.begin(); it != nets.end(); ++it) {
        const bool connected = it.key() == activeSsid && state == kActiveActivated;
        (it->known ? s.known : s.others)
            << QVariantMap{{u"ssid"_s, it.key()}, {u"signal"_s, bars(it->signal)}, {u"inRange"_s, it->inRange},
                           {u"secure"_s, !securityName(it->security).isEmpty()},
                           {u"security"_s, securityName(it->security)},
                           {u"enterprise"_s, it->security == u"8021x"}, {u"active"_s, connected}};
    }
    // connected, then in range, then by name: rows must not jump with every change in signal strength
    const auto order = [](const QVariant &va, const QVariant &vb) {
        const QVariantMap a = va.toMap(), b = vb.toMap();
        for (const QString &k : {u"active"_s, u"inRange"_s})
            if (a[k].toBool() != b[k].toBool())
                return a[k].toBool();
        return QString::compare(a[u"ssid"_s].toString(), b[u"ssid"_s].toString(), Qt::CaseInsensitive) < 0;
    };
    std::stable_sort(s.known.begin(), s.known.end(), order);
    std::stable_sort(s.others.begin(), s.others.end(), order);
    return s;
}

void Wifi::apply(const State &s)
{
    const State old = m_state;
    m_state = s;
    if (old.running != s.running || old.enabled != s.enabled || old.device != s.device)
        Q_EMIT stateChanged();
    if (old.current != s.current)
        Q_EMIT currentChanged();
    if (old.known != s.known || old.others != s.others)
        Q_EMIT networksChanged();
}

void Wifi::setError(const QString &ssid, const QString &text)
{
    m_error = text;
    m_errorSsid = text.isEmpty() ? QString() : ssid;
    Q_EMIT joinChanged();
}

void Wifi::clearError()
{
    if (!m_error.isEmpty())
        setError({}, {});
}

void Wifi::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, const QString &ssid)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kNM, path, iface, method);
    m.setArguments(args);
    // the user may be asked to authorize it (polkit), so no short timeout
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 120000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, ssid] {
        w->deleteLater();
        if (w->isError())
            setError(ssid, errorText(u"failed"_s, w->error().name() + u' ' + w->error().message()));
        refresh();
    });
}

void Wifi::setEnabled(bool on)
{
    clearError();
    call(kNMPath, kProps, u"Set"_s, {kNM, u"WirelessEnabled"_s, QVariant::fromValue(QDBusVariant(on))}, {});
}

void Wifi::disconnectCurrent()
{
    clearError();
    if (!m_state.device.isEmpty())
        call(m_state.device, kNM + u".Device"_s, u"Disconnect"_s, {}, m_state.current.value(u"ssid"_s).toString());
}

void Wifi::forget(const QString &ssid)
{
    clearError();
    for (auto it = m_saved.cbegin(); it != m_saved.cend(); ++it)
        if (!ssid.isEmpty() && it->value(u"connection"_s).value(u"type"_s).toString() == u"802-11-wireless"
            && QString::fromUtf8(it->value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray()) == ssid)
            call(it.key(), kConnection, u"Delete"_s, {}, ssid);
}

void Wifi::join(const QString &ssid, const QString &password, const QString &user, const QString &domain)
{
    if (ssid.isEmpty() || (m_join && m_join->busy()))   // an attempt still running gives way to the newer choice
        return;
    if (!m_join) {
        m_join = new WifiJoin(m_bus, this);
        m_join->setInlineRetry(m_active);
        connect(m_join, &WifiJoin::finished, this, [this](const QString &s, const QString &code, const QString &msg) {
            if (code == u"activating")
                return;   // WifiJoin::ended says how it went
            m_joining.clear();
            const bool ask = code == u"needs-password" || code == u"enterprise";   // the list didn't know
            setError(s, ask ? QString() : errorText(code, msg));
            if (ask)
                Q_EMIT passwordNeeded(s);
        });
        connect(m_join, &WifiJoin::ended, this, [this](const QString &s, const QString &code) {
            if (m_joining == s)
                m_joining.clear();
            // "agent": shelf-net-agent's alert is asking for a saved network's password
            setError(s, code == u"connected" || code == u"agent" ? QString()
                        : errorText(code == u"wrong-password" && m_withUser ? u"wrong-login"_s : code, {}));
            if (code == u"wrong-password")
                Q_EMIT passwordNeeded(s);
            else if (code == u"connected")
                Q_EMIT joined(s);
            refresh();
        });
    }
    m_joining = ssid;
    m_withUser = !user.isEmpty();
    setError({}, {});
    m_join->join(ssid, password, user, domain);
}

QString Wifi::errorText(const QString &code, const QString &message)
{
    if (code == u"not-found")
        return tr("The network can\u2019t be found.");
    if (code == u"no-device")
        return tr("No Wi-Fi hardware installed.");
    if (code == u"wrong-password")
        return tr("The password you entered is incorrect.");
    if (code == u"wrong-login")
        return tr("The user name or password is incorrect.");
    if (code == u"enterprise-certificate")
        return tr("This network needs a certificate, which Shelf can\u2019t set up yet.");
    if (message.contains(u"PermissionDenied"_s) || message.contains(u"NotAuthorized"_s) || message.contains(u"AccessDenied"_s))
        return tr("You don\u2019t have permission to change this network.");
    if (message.contains(u"ServiceUnknown"_s))
        return tr("NetworkManager isn\u2019t running.");
    return code == u"failed" && message.isEmpty() ? tr("Couldn\u2019t join the network.")
                                                  : tr("NetworkManager couldn\u2019t make this change.");
}
