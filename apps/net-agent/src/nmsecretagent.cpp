#include "nmsecretagent.h"

#include "netrequest.h"

#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>

using namespace Qt::StringLiterals;

namespace {
const QString kNM = u"org.freedesktop.NetworkManager"_s;
const QString kAgentPath = u"/org/freedesktop/NetworkManager/SecretAgent"_s;
const QString kIdentifier = u"org.shelf.netagent"_s;
const QString kErrUserCanceled = u"org.freedesktop.NetworkManager.SecretAgent.UserCanceled"_s;
const QString kErrNoSecrets = u"org.freedesktop.NetworkManager.SecretAgent.NoSecrets"_s;
const QString kErrAgentCanceled = u"org.freedesktop.NetworkManager.SecretAgent.AgentCanceled"_s;
using StringMap = QMap<QString, QString>;

StringMap stringMap(const QVariant &v)
{
    if (v.canConvert<StringMap>() && v.metaType() == QMetaType::fromType<StringMap>())
        return v.value<StringMap>();
    StringMap out;
    if (v.canConvert<QDBusArgument>())
        v.value<QDBusArgument>() >> out;
    return out;
}

QString securityLabel(const QString &keyMgmt)
{
    if (keyMgmt == u"sae")
        return u"WPA3"_s;
    if (keyMgmt == u"none")
        return u"WEP"_s;
    return u"WPA2"_s;
}

// a VPN plugin's secret name: the first hint that is a name (hints may also carry "x-vpn-message:..." prompts)
QString vpnSecretName(const QStringList &hints)
{
    for (const QString &h : hints)
        if (!h.isEmpty() && !h.startsWith(u"x-vpn-message:"_s))
            return h;
    return u"password"_s;
}
}

NmSecretAgent::NmSecretAgent(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    qDBusRegisterMetaType<Settings>();
    qDBusRegisterMetaType<StringMap>();
}

bool NmSecretAgent::start()
{
    if (!m_bus.isConnected())
        return false;
    if (!m_bus.registerObject(kAgentPath, this, QDBusConnection::ExportScriptableSlots))
        return false;
    m_watcher = new QDBusServiceWatcher(kNM, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &owner) {
                m_registered = false;
                Q_EMIT registeredChanged();
                if (!owner.isEmpty())
                    registerWithNM();
            });
    if (m_bus.interface()->isServiceRegistered(kNM).value())
        registerWithNM();
    return true;
}

void NmSecretAgent::registerWithNM()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kNM, u"/org/freedesktop/NetworkManager/AgentManager"_s,
                                                    kNM + u".AgentManager"_s, u"Register"_s);
    m.setArguments({kIdentifier});
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_registered = !w->isError();
        if (w->isError())
            qWarning("shelf-net-agent: NetworkManager refused the secret agent: %s", qPrintable(w->error().message()));
        Q_EMIT registeredChanged();
    });
}

NetRequest *NmSecretAgent::requestFor(const Settings &connection, const QString &setting, const QStringList &hints,
                                      uint flags, QObject *parent)
{
    const QVariantMap c = connection.value(u"connection"_s);
    const QString id = c.value(u"id"_s).toString();
    const bool retry = flags & RequestNew;
    if (setting == u"802-11-wireless-security") {
        QString ssid = QString::fromUtf8(connection.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray());
        if (ssid.isEmpty())
            ssid = id;
        const QString km = connection.value(setting).value(u"key-mgmt"_s).toString();
        if (km == u"wpa-eap" || km == u"ieee8021x")
            return nullptr;   // NM asks for the 802-1x setting in that case
        return NetRequest::wifi(ssid, securityLabel(km), retry, parent);
    }
    if (setting == u"802-1x") {
        QString ssid = QString::fromUtf8(connection.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray());
        return NetRequest::enterprise(ssid.isEmpty() ? id : ssid,
                                      connection.value(setting).value(u"identity"_s).toString(), retry, parent);
    }
    if (setting == u"vpn") {
        const StringMap data = stringMap(connection.value(u"vpn"_s).value(u"data"_s));
        QString user = data.value(u"username"_s, data.value(u"user"_s));
        if (user.isEmpty())
            user = connection.value(u"vpn"_s).value(u"user-name"_s).toString();
        Q_UNUSED(hints)
        return NetRequest::vpn(id, user, retry, parent);
    }
    return nullptr;
}

NmSecretAgent::Settings NmSecretAgent::secretsFor(const Settings &connection, const QString &setting,
                                                  const QStringList &hints, const QString &user,
                                                  const QString &password)
{
    Settings out;
    if (setting == u"802-11-wireless-security") {
        const bool wep = connection.value(setting).value(u"key-mgmt"_s).toString() == u"none";
        out[setting] = QVariantMap{{wep ? u"wep-key0"_s : u"psk"_s, password}};
    } else if (setting == u"802-1x") {
        out[setting] = QVariantMap{{u"identity"_s, user}, {u"password"_s, password}};
    } else if (setting == u"vpn") {
        out[setting] = QVariantMap{{u"secrets"_s, QVariant::fromValue(StringMap{{vpnSecretName(hints), password}})}};
    }
    return out;
}

NmSecretAgent::Settings NmSecretAgent::GetSecrets(const Settings &connection, const QDBusObjectPath &path,
                                                  const QString &setting, const QStringList &hints, uint flags)
{
    if (!calledFromDBus())
        return {};
    if (!(flags & AllowInteraction)) {   // the agent stores nothing itself: only a person can answer
        sendErrorReply(kErrNoSecrets, u"No agent-owned secrets"_s);
        return {};
    }
    NetRequest *req = requestFor(connection, setting, hints, flags, this);
    if (!req) {
        sendErrorReply(kErrNoSecrets, u"Shelf can't ask for the %1 setting"_s.arg(setting));
        return {};
    }
    const QString key = path.path() + u'\n' + setting;
    if (auto old = m_pending.take(key); old.request) {   // NM re-asked: the newer request wins
        m_bus.send(old.message.createErrorReply(kErrAgentCanceled, u"Superseded"_s));
        old.request->dismiss();
    }
    setDelayedReply(true);
    m_pending.insert(key, {message(), req});
    connect(req, &NetRequest::accepted, this,
            [this, key, connection, setting, hints](const QString &user, const QString &password, bool) {
                const Pending p = m_pending.take(key);
                if (p.message.type() == QDBusMessage::MethodCallMessage)
                    m_bus.send(p.message.createReply(QVariant::fromValue(secretsFor(connection, setting, hints, user, password))));
            });
    connect(req, &NetRequest::rejected, this, [this, key] {
        const Pending p = m_pending.take(key);
        if (p.message.type() == QDBusMessage::MethodCallMessage)
            m_bus.send(p.message.createErrorReply(kErrUserCanceled, u"The user canceled"_s));
    });
    connect(req, &NetRequest::closed, req, &QObject::deleteLater);
    Q_EMIT requested(req);
    return {};
}

void NmSecretAgent::CancelGetSecrets(const QDBusObjectPath &path, const QString &setting)
{
    const Pending p = m_pending.take(path.path() + u'\n' + setting);
    if (p.message.type() == QDBusMessage::MethodCallMessage)
        m_bus.send(p.message.createErrorReply(kErrAgentCanceled, u"Canceled by NetworkManager"_s));
    if (p.request)
        p.request->dismiss();
}

void NmSecretAgent::SaveSecrets(const Settings &, const QDBusObjectPath &)
{
    // agent-owned secrets aren't kept: NM keeps system-owned ones in the connection file
}

void NmSecretAgent::DeleteSecrets(const Settings &, const QDBusObjectPath &)
{
}
