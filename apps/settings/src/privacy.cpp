#include "privacy.h"
#include "commandrunner.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

struct Category {
    const char *id, *title, *symbol, *tint, *table, *key;
};
// table/id pairs of xdg-desktop-portal's own portals
constexpr Category kCategories[] = {
    {"location", "Location Services", "location.fill", "blue", "location", "location"},
    {"camera", "Camera", "video.fill", "blue", "devices", "camera"},
    {"microphone", "Microphone", "mic.fill", "orange", "devices", "microphone"},
    {"screenshot", "Screen & System Audio Recording", "rectangle.dashed.badge.record", "red", "screenshot", "screenshot"},
    {"background", "Allow in the Background", "macwindow.on.rectangle", "grey", "background", "background"},
};

const Category *findCategory(const QString &id)
{
    for (const auto &c : kCategories)
        if (id == QLatin1String(c.id))
            return &c;
    return nullptr;
}

class DBusPermissionStore : public PermissionStoreClient
{
public:
    DBusPermissionStore() { qDBusRegisterMetaType<QMap<QString, QStringList>>(); }
    bool available() const override
    {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            return false;
        auto *iface = bus.interface();
        return iface->isServiceRegistered(service()).value() || iface->activatableServiceNames().value().contains(service());
    }
    Permissions lookup(const QString &table, const QString &id) override
    {
        auto msg = QDBusMessage::createMethodCall(service(), path(), iface(), u"Lookup"_s);
        msg << table << id;
        const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
            return {};   // NotFound: the table or id has no entries yet
        return qdbus_cast<Permissions>(reply.arguments().constFirst());
    }
    bool setPermission(const QString &table, const QString &id, const QString &app, const QStringList &perms) override
    {
        auto msg = QDBusMessage::createMethodCall(service(), path(), iface(), u"SetPermission"_s);
        msg << table << true << id << app << perms;
        return QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage;
    }

private:
    static QString service() { return u"org.freedesktop.impl.portal.PermissionStore"_s; }
    static QString path() { return u"/org/freedesktop/impl/portal/PermissionStore"_s; }
    static QString iface() { return u"org.freedesktop.impl.portal.PermissionStore"_s; }
};

bool walkEncrypted(const QJsonArray &devices, bool underCrypt, bool *found)
{
    for (const QJsonValue &v : devices) {
        const QJsonObject d = v.toObject();
        const bool crypt = underCrypt || d.value(u"type"_s).toString() == u"crypt";
        QStringList mounts;
        for (const QJsonValue &m : d.value(u"mountpoints"_s).toArray())
            mounts << m.toString();
        if (d.contains(u"mountpoint"_s))
            mounts << d.value(u"mountpoint"_s).toString();
        if (mounts.contains(u"/"_s)) {
            *found = true;
            return crypt;
        }
        bool sub = false;
        const bool r = walkEncrypted(d.value(u"children"_s).toArray(), crypt, &sub);
        if (sub) {
            *found = true;
            return r;
        }
    }
    return false;
}

} // namespace

std::unique_ptr<PermissionStoreClient> PermissionStoreClient::dbus() { return std::make_unique<DBusPermissionStore>(); }

PrivacyBackend::PrivacyBackend(QObject *parent)
    : PrivacyBackend(PermissionStoreClient::dbus(), CommandRunner::system(), u"/etc/ufw/ufw.conf"_s, parent)
{
}

PrivacyBackend::PrivacyBackend(std::unique_ptr<PermissionStoreClient> store, CommandRunner *runner, const QString &ufwConf,
                               QObject *parent)
    : QObject(parent), m_store(std::move(store)), m_runner(runner), m_ufwConf(ufwConf)
{
    probeSystem();
}

PrivacyBackend::~PrivacyBackend() = default;

PrivacyBackend *PrivacyBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new PrivacyBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

bool PrivacyBackend::rootIsEncrypted(const QByteArray &lsblkJson, bool *ok)
{
    const QJsonArray devices = QJsonDocument::fromJson(lsblkJson).object().value(u"blockdevices"_s).toArray();
    bool found = false;
    const bool enc = walkEncrypted(devices, false, &found);
    if (ok)
        *ok = found;
    return found && enc;
}

bool PrivacyBackend::ufwConfEnabled(const QString &conf)
{
    const QStringList lines = conf.split(u'\n');
    for (const QString &raw : lines) {
        const QString l = raw.trimmed();
        if (l.startsWith(u"ENABLED="_s))
            return l.mid(8).remove(u'"').remove(u'\'').trimmed().compare(u"yes"_s, Qt::CaseInsensitive) == 0;
    }
    return false;
}

bool PrivacyBackend::allowedValue(const QString &category, const QStringList &perms)
{
    if (perms.isEmpty())
        return false;
    if (category == u"location")   // [accuracy, last-used timestamp]
        return perms.constFirst().compare(u"NONE"_s, Qt::CaseInsensitive) != 0;
    return perms.constFirst() == u"yes";
}

QStringList PrivacyBackend::permissionFor(const QString &category, bool allowed)
{
    if (category == u"location")
        return {allowed ? u"EXACT"_s : u"NONE"_s, u"0"_s};
    return {allowed ? u"yes"_s : u"no"_s};
}

bool PrivacyBackend::storeAvailable() const { return m_store && m_store->available(); }

QVariantList PrivacyBackend::categories() const
{
    QVariantList out;
    for (const auto &c : kCategories) {
        const auto perms = m_store ? m_store->lookup(QLatin1String(c.table), QLatin1String(c.key)) : PermissionStoreClient::Permissions();
        out << QVariantMap{{u"id"_s, QLatin1String(c.id)}, {u"title"_s, QLatin1String(c.title)},
                           {u"symbol"_s, QLatin1String(c.symbol)}, {u"tint"_s, QLatin1String(c.tint)},
                           {u"count"_s, int(perms.size())}};
    }
    return out;
}

QString PrivacyBackend::appName(const QString &appId)
{
    if (appId.isEmpty())
        return tr("Apps outside the sandbox");
    const QString file = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, appId + u".desktop"_s);
    if (!file.isEmpty()) {
        QSettings d(file, QSettings::IniFormat);
        const QString name = d.value(u"Desktop Entry/Name"_s).toString();
        if (!name.isEmpty())
            return name;
    }
    return appId;
}

QVariantList PrivacyBackend::apps(const QString &category) const
{
    const Category *c = findCategory(category);
    if (!c || !m_store)
        return {};
    const auto perms = m_store->lookup(QLatin1String(c->table), QLatin1String(c->key));
    QVariantList out;
    for (auto it = perms.cbegin(); it != perms.cend(); ++it)
        out << QVariantMap{{u"app"_s, it.key()}, {u"name"_s, appName(it.key())}, {u"allowed"_s, allowedValue(category, it.value())}};
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"name"_s).toString().localeAwareCompare(b.toMap().value(u"name"_s).toString()) < 0;
    });
    return out;
}

bool PrivacyBackend::setAllowed(const QString &category, const QString &app, bool allowed)
{
    const Category *c = findCategory(category);
    if (!c || !m_store)
        return false;
    const bool ok = m_store->setPermission(QLatin1String(c->table), QLatin1String(c->key), app, permissionFor(category, allowed));
    Q_EMIT changed();
    return ok;
}

void PrivacyBackend::refresh()
{
    probeSystem();
    Q_EMIT changed();
}

void PrivacyBackend::probeSystem()
{
    if (m_runner->hasProgram(u"lsblk"_s)) {
        m_runner->run(u"lsblk"_s, {u"-J"_s, u"-o"_s, u"NAME,TYPE,FSTYPE,MOUNTPOINTS"_s}, 5000, this, [this](int code, const QString &out) {
            bool ok = false;
            const bool enc = rootIsEncrypted(out.toUtf8(), &ok);
            m_encryption = code != 0 || !ok ? u"unknown"_s : enc ? u"on"_s : u"off"_s;
            Q_EMIT changed();
        });
    }
    const bool ufw = m_runner->hasProgram(u"ufw"_s), firewalld = m_runner->hasProgram(u"firewall-cmd"_s);
    if (!ufw && !firewalld) {
        m_firewall = u"none"_s;
        m_firewallTool.clear();
        return;
    }
    m_firewallTool = ufw ? u"ufw"_s : u"firewalld"_s;
    const QString unit = ufw ? u"ufw.service"_s : u"firewalld.service"_s;
    m_runner->run(u"systemctl"_s, {u"is-active"_s, unit}, 5000, this, [this, ufw](int, const QString &out) {
        bool on = out.trimmed() == u"active";
        if (ufw && on) {   // ufw.service is active even with the firewall off: ENABLED= decides
            QFile f(m_ufwConf);
            on = f.open(QIODevice::ReadOnly) && ufwConfEnabled(QString::fromUtf8(f.readAll()));
        }
        m_firewall = on ? u"on"_s : u"off"_s;
        Q_EMIT changed();
    });
}
