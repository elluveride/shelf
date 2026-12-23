#include "bluezagent.h"

#include "netrequest.h"

#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QHash>

using namespace Qt::StringLiterals;

namespace {
const QString kBluez = u"org.bluez"_s;
const QString kAgentPath = u"/org/shelf/bluez/agent"_s;
const QString kRejected = u"org.bluez.Error.Rejected"_s;
const QString kCanceled = u"org.bluez.Error.Canceled"_s;

QString serviceName(const QString &uuid)
{
    // the profiles people meet (Bluetooth SIG assigned numbers, 16-bit part of the base UUID)
    static const QHash<QString, QString> names{
        {u"110a"_s, u"Audio"_s}, {u"110b"_s, u"Audio"_s}, {u"110d"_s, u"Audio"_s}, {u"110e"_s, u"Media Controls"_s},
        {u"110c"_s, u"Media Controls"_s}, {u"1108"_s, u"Headset"_s}, {u"111e"_s, u"Hands-Free"_s},
        {u"111f"_s, u"Hands-Free"_s}, {u"1124"_s, u"Keyboard and Mouse"_s}, {u"1105"_s, u"File Transfer"_s},
        {u"1106"_s, u"File Transfer"_s}, {u"1115"_s, u"Network"_s}, {u"1116"_s, u"Network"_s},
        {u"1812"_s, u"Keyboard and Mouse"_s}};
    const QString l = uuid.toLower();
    if (l.size() >= 8 && l.startsWith(u"0000"_s))
        return names.value(l.mid(4, 4), u"a Bluetooth service"_s);
    return u"a Bluetooth service"_s;
}
}

BluezAgent::BluezAgent(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
}

bool BluezAgent::start()
{
    if (!m_bus.isConnected() || !m_bus.registerObject(kAgentPath, this, QDBusConnection::ExportScriptableSlots))
        return false;
    m_watcher = new QDBusServiceWatcher(kBluez, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &owner) {
                m_registered = false;
                dropCurrent(kCanceled);
                Q_EMIT registeredChanged();
                if (!owner.isEmpty())
                    registerWithBluez();
            });
    // bluetooth.service stopped: nothing to do until it starts (never activate it from here)
    if (m_bus.interface()->isServiceRegistered(kBluez).value())
        registerWithBluez();
    return true;
}

void BluezAgent::registerWithBluez()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kBluez, u"/org/bluez"_s, u"org.bluez.AgentManager1"_s,
                                                    u"RegisterAgent"_s);
    m.setArguments({QVariant::fromValue(QDBusObjectPath(kAgentPath)), u"KeyboardDisplay"_s});
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (w->isError() && w->error().name() != u"org.bluez.Error.AlreadyExists") {
            qWarning("shelf-net-agent: BlueZ refused the agent: %s", qPrintable(w->error().message()));
            return;
        }
        QDBusMessage d = QDBusMessage::createMethodCall(kBluez, u"/org/bluez"_s, u"org.bluez.AgentManager1"_s,
                                                        u"RequestDefaultAgent"_s);
        d.setArguments({QVariant::fromValue(QDBusObjectPath(kAgentPath))});
        auto *w2 = new QDBusPendingCallWatcher(m_bus.asyncCall(d, 10000), this);
        connect(w2, &QDBusPendingCallWatcher::finished, this, [this, w2] {
            w2->deleteLater();
            m_registered = !w2->isError();
            Q_EMIT registeredChanged();
        });
    });
}

QString BluezAgent::deviceName(const QDBusObjectPath &device) const
{
    QDBusMessage m = QDBusMessage::createMethodCall(kBluez, device.path(), u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    m.setArguments({u"org.bluez.Device1"_s, u"Alias"_s});
    const QDBusMessage r = m_bus.call(m, QDBus::Block, 2000);
    const QString name = r.arguments().value(0).value<QDBusVariant>().variant().toString();
    return name.isEmpty() ? tr("the device") : name;
}

bool BluezAgent::deviceFlag(const QDBusObjectPath &device, const QString &prop) const
{
    QDBusMessage m = QDBusMessage::createMethodCall(kBluez, device.path(), u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    m.setArguments({u"org.bluez.Device1"_s, prop});
    return m_bus.call(m, QDBus::Block, 2000).arguments().value(0).value<QDBusVariant>().variant().toBool();
}

void BluezAgent::dropCurrent(const QString &error)
{
    if (m_pending.type() == QDBusMessage::MethodCallMessage)
        m_bus.send(m_pending.createErrorReply(error, u"Canceled"_s));
    m_pending = QDBusMessage();
    if (m_request)
        m_request->dismiss();
    m_request = nullptr;
    m_displayDevice.clear();
}

void BluezAgent::ask(NetRequest *req, std::function<QVariantList(const QString &)> answer)
{
    dropCurrent(kCanceled);   // a new pairing replaces a stale one
    setDelayedReply(true);
    m_pending = message();
    m_request = req;
    connect(req, &NetRequest::accepted, this, [this, req, answer](const QString &, const QString &password, bool) {
        if (m_request != req)
            return;
        const QDBusMessage call = m_pending;
        m_pending = QDBusMessage();
        m_request = nullptr;
        if (call.type() != QDBusMessage::MethodCallMessage)
            return;
        const QVariantList out = answer(password);
        if (!out.isEmpty() && !out.first().isValid())
            m_bus.send(call.createErrorReply(kRejected, u"Invalid code"_s));
        else
            m_bus.send(call.createReply(out));
    });
    connect(req, &NetRequest::rejected, this, [this, req] {
        if (m_request != req)
            return;
        const QDBusMessage call = m_pending;
        m_pending = QDBusMessage();
        m_request = nullptr;
        if (call.type() == QDBusMessage::MethodCallMessage)
            m_bus.send(call.createErrorReply(kRejected, u"Rejected by the user"_s));
    });
    connect(req, &NetRequest::closed, req, &QObject::deleteLater);
    Q_EMIT requested(req);
}

void BluezAgent::Release()
{
    m_registered = false;
    dropCurrent(kCanceled);
    Q_EMIT registeredChanged();
}

QString BluezAgent::RequestPinCode(const QDBusObjectPath &device)
{
    ask(NetRequest::btPin(deviceName(device), false, this), [](const QString &pin) {
        const QString p = pin.trimmed();
        return QVariantList{p.isEmpty() || p.size() > 16 ? QVariant() : QVariant(p)};
    });
    return {};
}

uint BluezAgent::RequestPasskey(const QDBusObjectPath &device)
{
    ask(NetRequest::btPin(deviceName(device), true, this), [](const QString &key) {
        bool ok = false;
        const uint v = key.trimmed().toUInt(&ok);
        return QVariantList{ok && v <= 999999u ? QVariant(v) : QVariant()};
    });
    return 0;
}

void BluezAgent::RequestConfirmation(const QDBusObjectPath &device, uint passkey)
{
    ask(NetRequest::btConfirm(deviceName(device), passkey, this), [](const QString &) { return QVariantList(); });
}

void BluezAgent::RequestAuthorization(const QDBusObjectPath &device)
{
    ask(NetRequest::btAuthorize(deviceName(device), {}, this), [](const QString &) { return QVariantList(); });
}

void BluezAgent::AuthorizeService(const QDBusObjectPath &device, const QString &uuid)
{
    // macOS doesn't ask again for devices you paired: trusted/paired ones may use their profiles
    if (deviceFlag(device, u"Trusted"_s) || deviceFlag(device, u"Paired"_s))
        return;
    ask(NetRequest::btAuthorize(deviceName(device), serviceName(uuid), this), [](const QString &) { return QVariantList(); });
}

void BluezAgent::DisplayPinCode(const QDBusObjectPath &device, const QString &pincode)
{
    if (m_displayDevice == device.path() && m_request)
        return;
    dropCurrent(kCanceled);
    auto *req = NetRequest::btDisplay(deviceName(device), pincode, this);
    m_request = req;
    m_displayDevice = device.path();
    const QString path = device.path();
    connect(req, &NetRequest::rejected, this, [this, path] {   // Cancel on the alert stops the pairing
        m_bus.asyncCall(QDBusMessage::createMethodCall(kBluez, path, u"org.bluez.Device1"_s, u"CancelPairing"_s));
        m_displayDevice.clear();
    });
    connect(req, &NetRequest::closed, req, &QObject::deleteLater);
    Q_EMIT requested(req);
}

void BluezAgent::DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered)
{
    Q_UNUSED(entered)
    DisplayPinCode(device, NetRequest::passkeyText(passkey));
}

void BluezAgent::Cancel()
{
    dropCurrent(kCanceled);
}
