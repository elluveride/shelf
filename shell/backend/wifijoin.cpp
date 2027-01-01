#include "wifijoin.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QPointer>
#include <QRegularExpression>
#include <QThread>

using namespace Qt::StringLiterals;

namespace {
const QString kNM = u"org.freedesktop.NetworkManager"_s;
const QString kNMPath = u"/org/freedesktop/NetworkManager"_s;
constexpr int kTimeoutMs = 10000;

// NM80211ApFlags / NM80211ApSecurityFlags
constexpr uint kApPrivacy = 0x1;
constexpr uint kKeyMgmtPsk = 0x100, kKeyMgmt8021x = 0x200, kKeyMgmtSae = 0x400, kKeyMgmtOwe = 0x800;
constexpr uint kKeyMgmtEap192 = 0x2000;
constexpr uint kDeviceTypeWifi = 2;
// NMDeviceState / NMDeviceStateReason / NMActiveConnectionState
constexpr uint kDeviceNeedAuth = 60;
constexpr uint kReasonNoSecrets = 7;
constexpr uint kActiveActivated = 2, kActiveDeactivated = 4;
constexpr int kFollowPollMs = 400;
constexpr int kFollowTimeoutMs = 60000;   // NM's own association + DHCP timeouts end an attempt before this

QDBusMessage callBlocking(const QDBusConnection &bus, const QString &path, const QString &iface, const QString &method,
                          const QVariantList &args = {})
{
    QDBusMessage m = QDBusMessage::createMethodCall(kNM, path, iface, method);
    m.setArguments(args);
    return bus.call(m, QDBus::Block, kTimeoutMs);
}

QVariant nmProperty(const QDBusConnection &bus, const QString &path, const QString &iface, const QString &name)
{
    const QDBusMessage r = callBlocking(bus, path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s, {iface, name});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return {};
    return r.arguments().first().value<QDBusVariant>().variant();
}

QList<QDBusObjectPath> paths(const QVariant &v)
{
    if (v.canConvert<QList<QDBusObjectPath>>())
        return v.value<QList<QDBusObjectPath>>();
    QList<QDBusObjectPath> out;
    if (v.canConvert<QDBusArgument>()) {
        const QDBusArgument a = v.value<QDBusArgument>();
        a >> out;
    }
    return out;
}

QString errorText(const QDBusMessage &r)
{
    return r.errorMessage().isEmpty() ? r.errorName() : r.errorMessage();
}

// NetworkManager writes the adapter's name into the profiles it completes (AddAndActivateConnection). A USB adapter has another name in
// another port, and then the saved network can't be joined any more. Without the name it fits any adapter. What was saved stays: NM keeps
// the secrets of a profile that is written back without any.
void untie(const QDBusConnection &bus, const QString &connection, WifiJoin::Settings s)
{
    if (s[u"connection"_s].remove(u"interface-name"_s))
        callBlocking(bus, connection, kNM + u".Settings.Connection"_s, u"Update"_s, {QVariant::fromValue(s)});
}

WifiJoin::Settings settingsOf(const QDBusConnection &bus, const QString &connection)
{
    WifiJoin::Settings s;
    const QDBusMessage r = callBlocking(bus, connection, kNM + u".Settings.Connection"_s, u"GetSettings"_s);
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
        r.arguments().first().value<QDBusArgument>() >> s;
    return s;
}
}

WifiJoin::WifiJoin(QObject *parent)
    : WifiJoin(QDBusConnection::systemBus(), parent)
{
}

WifiJoin::WifiJoin(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    qDBusRegisterMetaType<Settings>();
    m_poll.setInterval(kFollowPollMs);
    connect(&m_poll, &QTimer::timeout, this, &WifiJoin::poll);
}

QString WifiJoin::securityFor(uint flags, uint wpaFlags, uint rsnFlags)
{
    const uint km = wpaFlags | rsnFlags;
    if (km & (kKeyMgmt8021x | kKeyMgmtEap192))
        return u"8021x"_s;
    if ((rsnFlags & kKeyMgmtSae) && !(km & kKeyMgmtPsk))
        return u"sae"_s;   // WPA3-only; a WPA2/WPA3 transition network joins as wpa-psk
    if (km & kKeyMgmtPsk)
        return u"wpa-psk"_s;
    if (rsnFlags & kKeyMgmtOwe)
        return u"owe"_s;   // "enhanced open": no password
    if (flags & kApPrivacy)
        return u"wep"_s;
    return {};
}

QString WifiJoin::securityLabel(const QString &security)
{
    if (security == u"sae")
        return u"WPA3"_s;
    if (security == u"wep")
        return u"WEP"_s;
    if (security == u"8021x")
        return u"WPA2 Enterprise"_s;
    return u"WPA2"_s;
}

WifiJoin::Settings WifiJoin::newConnection(const QByteArray &ssid, const QString &security, const QString &password,
                                           const QString &user, const QString &domain)
{
    Settings s;
    s[u"connection"_s] = QVariantMap{{u"id"_s, QString::fromUtf8(ssid)}, {u"type"_s, u"802-11-wireless"_s}};
    s[u"802-11-wireless"_s] = QVariantMap{{u"ssid"_s, ssid}, {u"mode"_s, u"infrastructure"_s}};
    if (security == u"wpa-psk" || security == u"sae") {
        s[u"802-11-wireless-security"_s] = QVariantMap{{u"key-mgmt"_s, security}, {u"psk"_s, password}};
    } else if (security == u"8021x") {
        s[u"802-11-wireless-security"_s] = QVariantMap{{u"key-mgmt"_s, u"wpa-eap"_s}};
        QVariantMap eap{{u"eap"_s, QStringList{u"peap"_s, u"ttls"_s}}, {u"phase2-auth"_s, u"mschapv2"_s},
                        {u"identity"_s, user}, {u"password"_s, password}};
        if (!domain.isEmpty()) {
            eap[u"system-ca-certs"_s] = true;
            eap[u"domain-suffix-match"_s] = domain;
        }
        s[u"802-1x"_s] = eap;
    } else if (security == u"owe") {
        s[u"802-11-wireless-security"_s] = QVariantMap{{u"key-mgmt"_s, u"owe"_s}};
    } else if (security == u"wep") {
        // 5/13 characters or 10/26 hex digits are keys, anything else a passphrase (NM_WEP_KEY_TYPE_KEY/PASSPHRASE)
        static const QRegularExpression hex(u"^[0-9A-Fa-f]+$"_s);
        const qsizetype n = password.size();
        const bool key = n == 5 || n == 13 || ((n == 10 || n == 26) && hex.match(password).hasMatch());
        s[u"802-11-wireless-security"_s] = QVariantMap{{u"key-mgmt"_s, u"none"_s}, {u"wep-key0"_s, password},
                                                      {u"wep-key-type"_s, uint(key ? 1 : 2)}};
    }
    s[u"ipv4"_s] = QVariantMap{{u"method"_s, u"auto"_s}};
    s[u"ipv6"_s] = QVariantMap{{u"method"_s, u"auto"_s}};
    return s;
}

WifiJoin::Result WifiJoin::joinBlocking(const QDBusConnection &bus, const QString &ssidText, const QString &password,
                                        const QString &user, const QString &domain)
{
    qDBusRegisterMetaType<Settings>();
    const QByteArray ssid = ssidText.toUtf8();
    // the Wi-Fi device
    const QDBusMessage devs = callBlocking(bus, kNMPath, kNM, u"GetDevices"_s);
    if (devs.type() != QDBusMessage::ReplyMessage)
        return {u"failed"_s, errorText(devs), {}};
    QString device;
    QStringList adapters;
    for (const QDBusObjectPath &d : paths(devs.arguments().value(0)))
        if (nmProperty(bus, d.path(), kNM + u".Device"_s, u"DeviceType"_s).toUInt() == kDeviceTypeWifi) {
            if (device.isEmpty())
                device = d.path();
            adapters << nmProperty(bus, d.path(), kNM + u".Device"_s, u"Interface"_s).toString();
        }
    if (device.isEmpty())
        return {u"no-device"_s, {}, {}};

    // the strongest access point with that name
    const QDBusMessage aps = callBlocking(bus, device, kNM + u".Device.Wireless"_s, u"GetAllAccessPoints"_s);
    QString ap;
    uint best = 0, flags = 0, wpa = 0, rsn = 0;
    for (const QDBusObjectPath &p : paths(aps.arguments().value(0))) {
        const QString iface = kNM + u".AccessPoint"_s;
        if (nmProperty(bus, p.path(), iface, u"Ssid"_s).toByteArray() != ssid)
            continue;
        const uint strength = nmProperty(bus, p.path(), iface, u"Strength"_s).toUInt();
        if (!ap.isEmpty() && strength <= best)
            continue;
        ap = p.path();
        best = strength;
        flags = nmProperty(bus, p.path(), iface, u"Flags"_s).toUInt();
        wpa = nmProperty(bus, p.path(), iface, u"WpaFlags"_s).toUInt();
        rsn = nmProperty(bus, p.path(), iface, u"RsnFlags"_s).toUInt();
    }

    // a saved profile for it: activate as is
    const QDBusMessage list = callBlocking(bus, kNMPath + u"/Settings"_s, kNM + u".Settings"_s, u"ListConnections"_s);
    for (const QDBusObjectPath &c : paths(list.arguments().value(0))) {
        const Settings s = settingsOf(bus, c.path());
        if (s.value(u"connection"_s).value(u"type"_s).toString() != u"802-11-wireless"
            || s.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray() != ssid)
            continue;
        // made for an adapter that isn't there (any more, or not in that port)
        if (const QString tied = s.value(u"connection"_s).value(u"interface-name"_s).toString(); !tied.isEmpty() && !adapters.contains(tied))
            untie(bus, c.path(), s);
        const QDBusMessage act = callBlocking(bus, kNMPath, kNM, u"ActivateConnection"_s,
                                              {QVariant::fromValue(c), QVariant::fromValue(QDBusObjectPath(device)),
                                               QVariant::fromValue(QDBusObjectPath(ap.isEmpty() ? u"/"_s : ap))});
        if (act.type() != QDBusMessage::ReplyMessage)
            return {u"failed"_s, errorText(act), {}};
        return {u"activating"_s, {}, act.arguments().value(0).value<QDBusObjectPath>().path(), device, {}};
    }

    if (ap.isEmpty())
        return {u"not-found"_s, {}, {}};
    const QString security = securityFor(flags, wpa, rsn);
    if (security == u"8021x") {
        if (!((wpa | rsn) & kKeyMgmt8021x))
            return {u"enterprise-certificate"_s, {}, {}};
        if (user.isEmpty() || password.isEmpty())
            return {u"enterprise"_s, {}, {}};
    }
    if ((security == u"wpa-psk" || security == u"sae" || security == u"wep") && password.isEmpty())
        return {u"needs-password"_s, {}, {}};
    const Settings settings = newConnection(ssid, security, password, user, domain);
    const QDBusMessage add = callBlocking(bus, kNMPath, kNM, u"AddAndActivateConnection"_s,
                                          {QVariant::fromValue(settings), QVariant::fromValue(QDBusObjectPath(device)),
                                           QVariant::fromValue(QDBusObjectPath(ap))});
    if (add.type() != QDBusMessage::ReplyMessage)
        return {u"failed"_s, errorText(add), {}};
    return {u"activating"_s, {}, add.arguments().value(1).value<QDBusObjectPath>().path(), device,
            add.arguments().value(0).value<QDBusObjectPath>().path()};
}

void WifiJoin::join(const QString &ssid, const QString &password, const QString &user, const QString &domain)
{
    if (m_busy)
        return;
    m_busy = true;
    if (m_following) {   // the newer choice wins
        m_following = false;
        ++m_generation;
        m_poll.stop();
    }
    QPointer<WifiJoin> self(this);
    QThread *t = QThread::create([self, bus = m_bus, ssid, password, user, domain] {
        const Result r = joinBlocking(bus, ssid, password, user, domain);
        QMetaObject::invokeMethod(qApp, [self, ssid, r] {
            if (!self)
                return;
            self->m_busy = false;
            if (r.code == u"activating")
                self->follow(ssid, r);
            Q_EMIT self->finished(ssid, r.code, r.message);
        });
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

void WifiJoin::follow(const QString &ssid, const Result &r)
{
    if (!m_attempt.device.isEmpty())
        m_bus.disconnect(kNM, m_attempt.device, kNM + u".Device"_s, u"StateChanged"_s, this,
                         SLOT(deviceStateChanged(uint, uint, uint)));
    m_ssid = ssid;
    m_attempt = r;
    m_following = true;
    m_agentAsked = false;
    ++m_generation;
    m_bus.connect(kNM, r.device, kNM + u".Device"_s, u"StateChanged"_s, this,
                  SLOT(deviceStateChanged(uint, uint, uint)));
    m_elapsed.start();
    m_poll.start();
}

void WifiJoin::deviceStateChanged(uint state, uint, uint reason)
{
    if (!m_following || (state != kDeviceNeedAuth && reason != kReasonNoSecrets))
        return;
    if (!m_attempt.createdConnection.isEmpty() && m_inlineRetry && !m_agentAsked) {
        end(u"wrong-password"_s);   // it had a password and NM wants another one
    } else if (state == kDeviceNeedAuth && !m_agentAsked) {
        m_agentAsked = true;        // keep following: the alert's answer may still connect it
        m_elapsed.restart();
        Q_EMIT ended(m_ssid, u"agent"_s);
    }
}

void WifiJoin::poll()
{
    if (!m_following)
        return;
    if (m_elapsed.elapsed() > kFollowTimeoutMs) {
        end(u"failed"_s);
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(kNM, m_attempt.activeConnection,
                                                    u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    m.setArguments({QString(kNM + u".Connection.Active"_s), u"State"_s});
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, kTimeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, generation = m_generation] {
        w->deleteLater();
        if (!m_following || generation != m_generation)
            return;
        const QDBusPendingReply<QDBusVariant> r = *w;
        const uint state = r.isValid() ? r.value().variant().toUInt() : kActiveDeactivated;   // gone = over
        if (state == kActiveActivated)
            end(u"connected"_s);
        else if (state == kActiveDeactivated)
            end(u"failed"_s);
    });
}

void WifiJoin::end(const QString &code)
{
    m_following = false;
    ++m_generation;
    m_poll.stop();
    if (code == u"wrong-password")   // deleting the profile also stops the attempt (and NM's question to the agent)
        m_bus.asyncCall(QDBusMessage::createMethodCall(kNM, m_attempt.createdConnection,
                                                       kNM + u".Settings.Connection"_s, u"Delete"_s));
    if (code == u"connected" && !m_attempt.createdConnection.isEmpty()) {
        QThread *t = QThread::create([bus = m_bus, made = m_attempt.createdConnection] { untie(bus, made, settingsOf(bus, made)); });
        connect(t, &QThread::finished, t, &QObject::deleteLater);
        t->start();
    }
    Q_EMIT ended(m_ssid, code);
}
