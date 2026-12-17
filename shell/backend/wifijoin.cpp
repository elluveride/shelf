#include "wifijoin.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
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
}

WifiJoin::WifiJoin(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<Settings>();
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

WifiJoin::Settings WifiJoin::newConnection(const QByteArray &ssid, const QString &security, const QString &password)
{
    Settings s;
    s[u"connection"_s] = QVariantMap{{u"id"_s, QString::fromUtf8(ssid)}, {u"type"_s, u"802-11-wireless"_s}};
    s[u"802-11-wireless"_s] = QVariantMap{{u"ssid"_s, ssid}, {u"mode"_s, u"infrastructure"_s}};
    if (security == u"wpa-psk" || security == u"sae") {
        s[u"802-11-wireless-security"_s] = QVariantMap{{u"key-mgmt"_s, security}, {u"psk"_s, password}};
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

WifiJoin::Result WifiJoin::joinBlocking(const QDBusConnection &bus, const QString &ssidText, const QString &password)
{
    qDBusRegisterMetaType<Settings>();
    const QByteArray ssid = ssidText.toUtf8();
    // the Wi-Fi device
    const QDBusMessage devs = callBlocking(bus, kNMPath, kNM, u"GetDevices"_s);
    if (devs.type() != QDBusMessage::ReplyMessage)
        return {u"failed"_s, errorText(devs), {}};
    QString device;
    for (const QDBusObjectPath &d : paths(devs.arguments().value(0)))
        if (nmProperty(bus, d.path(), kNM + u".Device"_s, u"DeviceType"_s).toUInt() == kDeviceTypeWifi) {
            device = d.path();
            break;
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
        const QDBusMessage r = callBlocking(bus, c.path(), kNM + u".Settings.Connection"_s, u"GetSettings"_s);
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
            continue;
        Settings s;
        r.arguments().first().value<QDBusArgument>() >> s;
        if (s.value(u"connection"_s).value(u"type"_s).toString() != u"802-11-wireless"
            || s.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray() != ssid)
            continue;
        const QDBusMessage act = callBlocking(bus, kNMPath, kNM, u"ActivateConnection"_s,
                                              {QVariant::fromValue(c), QVariant::fromValue(QDBusObjectPath(device)),
                                               QVariant::fromValue(QDBusObjectPath(ap.isEmpty() ? u"/"_s : ap))});
        if (act.type() != QDBusMessage::ReplyMessage)
            return {u"failed"_s, errorText(act), {}};
        return {u"activating"_s, {}, act.arguments().value(0).value<QDBusObjectPath>().path()};
    }

    if (ap.isEmpty())
        return {u"not-found"_s, {}, {}};
    const QString security = securityFor(flags, wpa, rsn);
    if (security == u"8021x")
        return {u"enterprise"_s, {}, {}};
    if ((security == u"wpa-psk" || security == u"sae" || security == u"wep") && password.isEmpty())
        return {u"needs-password"_s, {}, {}};
    const Settings settings = newConnection(ssid, security, password);
    const QDBusMessage add = callBlocking(bus, kNMPath, kNM, u"AddAndActivateConnection"_s,
                                          {QVariant::fromValue(settings), QVariant::fromValue(QDBusObjectPath(device)),
                                           QVariant::fromValue(QDBusObjectPath(ap))});
    if (add.type() != QDBusMessage::ReplyMessage)
        return {u"failed"_s, errorText(add), {}};
    return {u"activating"_s, {}, add.arguments().value(1).value<QDBusObjectPath>().path()};
}

void WifiJoin::join(const QString &ssid, const QString &password)
{
    if (m_busy)
        return;
    m_busy = true;
    QPointer<WifiJoin> self(this);
    QThread *t = QThread::create([self, ssid, password] {
        const Result r = joinBlocking(QDBusConnection::systemBus(), ssid, password);
        QMetaObject::invokeMethod(qApp, [self, ssid, r] {
            if (!self)
                return;
            self->m_busy = false;
            Q_EMIT self->finished(ssid, r.code, r.message);
        });
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
