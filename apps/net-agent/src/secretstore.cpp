#include "secretstore.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

namespace {
const QString kService = u"org.freedesktop.secrets"_s;
const QString kPath = u"/org/freedesktop/secrets"_s;
const QString kIface = u"org.freedesktop.Secret.Service"_s;
constexpr int kTimeoutMs = 5000;

struct Secret {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};
}
Q_DECLARE_METATYPE(Secret)

static QDBusArgument &operator<<(QDBusArgument &a, const Secret &s)
{
    a.beginStructure();
    a << s.session << s.parameters << s.value << s.contentType;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, Secret &s)
{
    a.beginStructure();
    a >> s.session >> s.parameters >> s.value >> s.contentType;
    a.endStructure();
    return a;
}

SecretStore::SecretStore(const QDBusConnection &bus)
    : m_bus(bus)
{
    qDBusRegisterMetaType<Secret>();
    qDBusRegisterMetaType<Attributes>();
}

SecretStore::Attributes SecretStore::attributesFor(const QString &protocol, const QString &server, int port,
                                                   const QString &user)
{
    Attributes a{{u"xdg:schema"_s, u"org.shelf.ServerPassword"_s}, {u"protocol"_s, protocol}, {u"server"_s, server}};
    if (port > 0)
        a[u"port"_s] = QString::number(port);
    if (!user.isEmpty())
        a[u"user"_s] = user;
    return a;
}

bool SecretStore::available() const
{
    // never D-Bus-activate a keychain from here: a first start can ask to create a wallet (KDE UI)
    return m_bus.isConnected() && m_bus.interface() && m_bus.interface()->isServiceRegistered(kService).value();
}

QString SecretStore::openSession()
{
    if (!m_session.isEmpty())
        return m_session;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, u"OpenSession"_s);
    m.setArguments({u"plain"_s, QVariant::fromValue(QDBusVariant(QString()))});
    const QDBusMessage r = m_bus.call(m, QDBus::Block, kTimeoutMs);
    if (r.type() == QDBusMessage::ReplyMessage && r.arguments().size() == 2)
        m_session = r.arguments().at(1).value<QDBusObjectPath>().path();
    return m_session;
}

static QList<QDBusObjectPath> objectPaths(const QVariant &v)
{
    QList<QDBusObjectPath> out;
    if (v.canConvert<QDBusArgument>())
        v.value<QDBusArgument>() >> out;
    else
        out = v.value<QList<QDBusObjectPath>>();
    return out;
}

std::optional<SecretStore::Found> SecretStore::lookup(const Attributes &attrs)
{
    if (!available())
        return std::nullopt;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, u"SearchItems"_s);
    m.setArguments({QVariant::fromValue(attrs)});
    const QDBusMessage r = m_bus.call(m, QDBus::Block, kTimeoutMs);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 1)
        return std::nullopt;
    const QList<QDBusObjectPath> unlocked = objectPaths(r.arguments().at(0));   // locked ones would need a prompt
    const QString session = unlocked.isEmpty() ? QString() : openSession();
    for (const QDBusObjectPath &item : unlocked) {
        QDBusMessage g = QDBusMessage::createMethodCall(kService, item.path(), u"org.freedesktop.Secret.Item"_s,
                                                        u"GetSecret"_s);
        g.setArguments({QVariant::fromValue(QDBusObjectPath(session))});
        const QDBusMessage gr = m_bus.call(g, QDBus::Block, kTimeoutMs);
        if (gr.type() != QDBusMessage::ReplyMessage || gr.arguments().isEmpty())
            continue;
        Secret s;
        gr.arguments().first().value<QDBusArgument>() >> s;
        QDBusMessage p = QDBusMessage::createMethodCall(kService, item.path(), u"org.freedesktop.DBus.Properties"_s,
                                                        u"Get"_s);
        p.setArguments({u"org.freedesktop.Secret.Item"_s, u"Attributes"_s});
        const QDBusMessage pr = m_bus.call(p, QDBus::Block, kTimeoutMs);
        Attributes found;
        const QVariant v = pr.arguments().value(0).value<QDBusVariant>().variant();
        if (v.canConvert<QDBusArgument>())
            v.value<QDBusArgument>() >> found;
        return Found{found.value(u"user"_s, attrs.value(u"user"_s)), s.value};
    }
    return std::nullopt;
}

bool SecretStore::store(const Attributes &attrs, const QString &label, const QByteArray &secret)
{
    if (!available())
        return false;
    QDBusMessage a = QDBusMessage::createMethodCall(kService, kPath, kIface, u"ReadAlias"_s);
    a.setArguments({u"default"_s});
    const QDBusMessage ar = m_bus.call(a, QDBus::Block, kTimeoutMs);
    const QString collection = ar.arguments().value(0).value<QDBusObjectPath>().path();
    if (collection.isEmpty() || collection == u"/")
        return false;
    QDBusMessage l = QDBusMessage::createMethodCall(kService, collection, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    l.setArguments({u"org.freedesktop.Secret.Collection"_s, u"Locked"_s});
    if (m_bus.call(l, QDBus::Block, kTimeoutMs).arguments().value(0).value<QDBusVariant>().variant().toBool())
        return false;   // unlocking = the keychain's own prompt
    const QString session = openSession();
    if (session.isEmpty())
        return false;
    QDBusMessage c = QDBusMessage::createMethodCall(kService, collection, u"org.freedesktop.Secret.Collection"_s,
                                                    u"CreateItem"_s);
    const QVariantMap props{{u"org.freedesktop.Secret.Item.Label"_s, label},
                            {u"org.freedesktop.Secret.Item.Attributes"_s, QVariant::fromValue(attrs)}};
    c.setArguments({props, QVariant::fromValue(Secret{QDBusObjectPath(session), {}, secret, u"text/plain"_s}), true});
    const QDBusMessage cr = m_bus.call(c, QDBus::Block, kTimeoutMs);
    if (cr.type() != QDBusMessage::ReplyMessage || cr.arguments().size() < 2)
        return false;
    // a prompt path means the keychain wants to ask first: don't (KDE UI); the item isn't stored then
    return cr.arguments().at(1).value<QDBusObjectPath>().path() == u"/";
}

int SecretStore::remove(const Attributes &attrs)
{
    if (!available())
        return 0;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, u"SearchItems"_s);
    m.setArguments({QVariant::fromValue(attrs)});
    const QDBusMessage r = m_bus.call(m, QDBus::Block, kTimeoutMs);
    int n = 0;
    for (const QDBusObjectPath &item : objectPaths(r.arguments().value(0))) {
        const QDBusMessage d = m_bus.call(QDBusMessage::createMethodCall(kService, item.path(),
                                                                         u"org.freedesktop.Secret.Item"_s, u"Delete"_s),
                                          QDBus::Block, kTimeoutMs);
        if (d.type() == QDBusMessage::ReplyMessage && d.arguments().value(0).value<QDBusObjectPath>().path() == u"/")
            ++n;
    }
    return n;
}
