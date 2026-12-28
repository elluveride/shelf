#include "vpn.h"

#include "commandrunner.h"
#include "wireguardfile.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{
const QString NM = u"org.freedesktop.NetworkManager"_s, Root = u"/org/freedesktop/NetworkManager"_s;
const QString Props = u"org.freedesktop.DBus.Properties"_s, ActiveIface = NM + u".Connection.Active"_s;
constexpr uint Activating = 1, Activated = 2, Deactivated = 4;
constexpr qint64 MostBytes = 1024 * 1024;
}

Vpn::Vpn(QObject *parent)
    : Vpn(QDBusConnection::systemBus(), CommandRunner::system(), {u"/usr/lib/NetworkManager/VPN"_s, u"/etc/NetworkManager/VPN"_s}, parent)
{
}

Vpn::Vpn(const QDBusConnection &bus, CommandRunner *runner, const QStringList &pluginDirs, QObject *parent)
    : QObject(parent), m_bus(bus), m_runner(runner), m_pluginDirs(pluginDirs)
{
    qDBusRegisterMetaType<Settings>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    m_soon.setSingleShot(true);
    m_soon.setInterval(60);
    connect(&m_soon, &QTimer::timeout, this, &Vpn::refresh);
}

bool Vpn::openVpn() const
{
    return std::any_of(m_pluginDirs.cbegin(), m_pluginDirs.cend(), [](const QString &d) { return !QDir(d).entryList({u"*openvpn*.name"_s}, QDir::Files).isEmpty(); });
}

void Vpn::setActive(bool on)
{
    if (m_active == on)
        return;
    m_active = on;
    Q_EMIT activeChanged();
    if (!on || !m_bus.isConnected())
        return;
    if (!std::exchange(m_subscribed, true)) {
        m_bus.connect(NM, Root, Props, u"PropertiesChanged"_s, this, SLOT(soon()));
        m_bus.connect(NM, Root + u"/Settings"_s, NM + u".Settings"_s, u"NewConnection"_s, this, SLOT(soon()));
        m_bus.connect(NM, Root + u"/Settings"_s, NM + u".Settings"_s, u"ConnectionRemoved"_s, this, SLOT(soon()));
        m_bus.connect(NM, QString(), NM + u".Settings.Connection"_s, u"Updated"_s, this, SLOT(soon()));
        m_bus.connect(NM, QString(), ActiveIface, u"StateChanged"_s, this, SLOT(activeStateChanged(uint,uint,QDBusMessage)));
        auto *owner = new QDBusServiceWatcher(NM, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this, &Vpn::soon);
    }
    refresh();
}

void Vpn::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, const std::function<void(const QDBusMessage &)> &done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(NM, path, iface, method);
    m.setArguments(args);
    m.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

void Vpn::refresh()
{
    if (!m_active)
        return;
    // everything that comes back later belongs to this round; a newer one makes it void
    const int round = ++m_round;
    struct Work { QMap<QString, Entry> entries; int left = 0; bool listed = false; };
    auto work = std::make_shared<Work>();
    const auto finish = [this, round, work] {
        if (round != m_round || !work->listed || work->left > 0)
            return;
        for (auto it = work->entries.begin(); it != work->entries.end(); ++it)
            it->error = m_errors.value(it.key());
        m_entries = work->entries;
        Q_EMIT changed();
    };
    call(Root + u"/Settings"_s, NM + u".Settings"_s, u"ListConnections"_s, {}, [this, round, work, finish](const QDBusMessage &r) {
        if (round != m_round)
            return;
        m_running = r.type() == QDBusMessage::ReplyMessage;
        work->listed = true;
        if (!m_running)
            return finish();
        const auto paths = qdbus_cast<QList<QDBusObjectPath>>(r.arguments().value(0));
        work->left = int(paths.size()) + 1;
        for (const QDBusObjectPath &p : paths)
            // GetSettings never has secrets in it
            call(p.path(), NM + u".Settings.Connection"_s, u"GetSettings"_s, {}, [work, finish, path = p.path()](const QDBusMessage &m) {
                const Settings s = m.type() == QDBusMessage::ReplyMessage ? qdbus_cast<Settings>(m.arguments().value(0)) : Settings();
                const QVariantMap c = s.value(u"connection"_s);
                const QString type = c.value(u"type"_s).toString();
                if (type == u"vpn" || type == u"wireguard") {
                    const QString service = s.value(u"vpn"_s).value(u"service-type"_s).toString().section(u'.', -1);
                    Entry &e = work->entries[path];
                    e.name = c.value(u"id"_s).toString();
                    e.kind = type == u"wireguard" ? u"WireGuard"_s : service == u"openvpn" ? u"OpenVPN"_s : service.isEmpty() ? u"VPN"_s : service;
                }
                --work->left;
                finish();
            });
        call(Root, Props, u"Get"_s, {NM, u"ActiveConnections"_s}, [this, round, work, finish](const QDBusMessage &m) {
            if (round != m_round)
                return;
            const auto list = m.type() == QDBusMessage::ReplyMessage
                ? qdbus_cast<QList<QDBusObjectPath>>(m.arguments().value(0).value<QDBusVariant>().variant()) : QList<QDBusObjectPath>();
            work->left += int(list.size()) - 1;
            for (const QDBusObjectPath &a : list)
                call(a.path(), Props, u"GetAll"_s, {ActiveIface}, [work, finish, active = a.path()](const QDBusMessage &p) {
                    if (p.type() == QDBusMessage::ReplyMessage) {
                        const QVariantMap v = qdbus_cast<QVariantMap>(p.arguments().value(0));
                        const uint state = v.value(u"State"_s).toUInt();
                        const QString conn = v.value(u"Connection"_s).value<QDBusObjectPath>().path();
                        // its settings may answer later; an entry without a name is dropped at the end
                        if (state == Activating || state == Activated) {
                            work->entries[conn].activePath = active;
                            work->entries[conn].state = state == Activated ? u"on"_s : u"connecting"_s;
                        }
                    }
                    --work->left;
                    finish();
                });
            finish();
        });
    });
}

QVariantList Vpn::connections() const
{
    QVariantList out;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        if (!it->name.isEmpty())
            out << QVariantMap{{u"path"_s, it.key()}, {u"name"_s, it->name}, {u"kind"_s, it->kind}, {u"state"_s, it->state}, {u"error"_s, it->error}};
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"name"_s).toString().localeAwareCompare(b.toMap().value(u"name"_s).toString()) < 0;
    });
    return out;
}

QString Vpn::summary() const
{
    const QVariantList l = connections();
    for (const QVariant &v : l)
        if (v.toMap().value(u"state"_s).toString() == u"on")
            return tr("Connected");
    return l.isEmpty() ? tr("Not Configured") : tr("Not Connected");
}

QString Vpn::reasonText(uint reason)
{
    switch (reason) {   // NMActiveConnectionStateReason
    case 0: case 1: case 2: case 11: return {};   // nothing to say: turned off, or the connection was deleted
    case 5: return tr("The server sent settings that can\u2019t be used.");
    case 6: return tr("The server didn\u2019t respond.");
    case 7: case 8: return tr("The VPN program couldn\u2019t be started.");
    case 9: return tr("No password was entered.");
    case 10: return tr("The user name or password was refused.");
    default: return tr("The connection was interrupted.");
    }
}

void Vpn::activeStateChanged(uint state, uint reason, const QDBusMessage &message)
{
    if (state == Deactivated)
        for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
            if (it->activePath == message.path())
                m_errors[it.key()] = reasonText(reason);
    soon();
}

void Vpn::connectTo(const QString &path)
{
    if (!m_entries.contains(path) || m_entries[path].state != u"off")
        return;
    m_errors.remove(path);
    m_entries[path].error.clear();
    m_entries[path].state = u"connecting"_s;
    Q_EMIT changed();
    const auto none = QVariant::fromValue(QDBusObjectPath(u"/"_s));
    call(Root, NM, u"ActivateConnection"_s, {QVariant::fromValue(QDBusObjectPath(path)), none, none}, [this, path](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage)
            m_errors[path] = r.errorName().endsWith(u"PermissionDenied"_s) ? tr("You aren\u2019t allowed to change this connection.") : tr("The connection couldn\u2019t be started.");
        else if (m_entries.contains(path))
            m_entries[path].activePath = r.arguments().value(0).value<QDBusObjectPath>().path();   // a failure may come before the next look
        soon();
    });
}

void Vpn::disconnectFrom(const QString &path)
{
    const QString active = m_entries.value(path).activePath;
    if (active.isEmpty())
        return;
    call(Root, NM, u"DeactivateConnection"_s, {QVariant::fromValue(QDBusObjectPath(active))}, [this](const QDBusMessage &) { soon(); });
}

void Vpn::remove(const QString &path)
{
    if (!m_entries.contains(path))
        return;
    call(path, NM + u".Settings.Connection"_s, u"Delete"_s, {}, [this, path](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage)
            m_errors[path] = tr("The connection couldn\u2019t be removed.");
        soon();
    });
}

void Vpn::setProblem(const QString &p)
{
    m_problem = p;
    Q_EMIT importChanged();
}

void Vpn::finishImport(const QString &problem, const QString &name)
{
    m_busy = false;
    setProblem(problem);
    if (problem.isEmpty())
        Q_EMIT imported(name);
    soon();
}

void Vpn::importFile(const QUrl &url)
{
    const QString file = url.toLocalFile();
    const QFileInfo fi(file);
    if (m_busy)
        return;
    if (!fi.isFile() || !fi.isReadable() || fi.size() > MostBytes)
        return setProblem(tr("\u201c%1\u201d can\u2019t be read.").arg(fi.fileName()));
    const QString name = fi.completeBaseName();
    if (fi.suffix().compare(u"ovpn"_s, Qt::CaseInsensitive) == 0) {
        if (!openVpn())
            return setProblem(tr("NetworkManager\u2019s OpenVPN support isn\u2019t installed (networkmanager-openvpn)."));
        m_busy = true;
        setProblem({});
        // the plugin reads the file itself; its messages can quote lines of it and stay here
        m_runner->run(u"nmcli"_s, {u"connection"_s, u"import"_s, u"type"_s, u"openvpn"_s, u"file"_s, fi.absoluteFilePath()}, 30000, this,
                      [this, name](int code, const QString &) { finishImport(code == 0 ? QString() : tr("\u201c%1\u201d isn\u2019t an OpenVPN configuration that can be used.").arg(name), name); });
        return;
    }
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return setProblem(tr("\u201c%1\u201d can\u2019t be read.").arg(fi.fileName()));
    QString problem;
    const Settings s = WireGuardFile::parse(f.readAll(), name, &problem);
    if (s.isEmpty())
        return setProblem(problem);
    m_busy = true;
    setProblem({});
    call(Root + u"/Settings"_s, NM + u".Settings"_s, u"AddConnection"_s, {QVariant::fromValue(s)}, [this, name](const QDBusMessage &r) {
        // NetworkManager's text names a setting, but nobody promised that it never quotes one
        finishImport(r.type() != QDBusMessage::ErrorMessage ? QString()
                     : r.errorName().endsWith(u"PermissionDenied"_s) ? tr("You aren\u2019t allowed to add connections.") : tr("NetworkManager didn\u2019t accept this configuration."), name);
    });
}
