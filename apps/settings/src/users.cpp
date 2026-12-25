#include "users.h"
#include "userpicture.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>

#include <algorithm>
#include <unistd.h>

using namespace Qt::StringLiterals;

static QString readText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static QString iconUrl(const QString &file)
{
    const QFileInfo fi(file);
    return fi.isFile() && fi.size() > 0 ? QUrl::fromLocalFile(file).toString() : QString();
}

static QVariantList accountsServiceUsers()
{
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return {};
    auto list = QDBusMessage::createMethodCall(u"org.freedesktop.Accounts"_s, u"/org/freedesktop/Accounts"_s,
                                               u"org.freedesktop.Accounts"_s, u"ListCachedUsers"_s);
    const QDBusMessage reply = bus.call(list, QDBus::Block, 3000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    QVariantList out;
    const auto paths = qdbus_cast<QList<QDBusObjectPath>>(reply.arguments().constFirst());
    for (const QDBusObjectPath &p : paths) {
        auto get = QDBusMessage::createMethodCall(u"org.freedesktop.Accounts"_s, p.path(), u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
        get << u"org.freedesktop.Accounts.User"_s;
        const QDBusMessage r = bus.call(get, QDBus::Block, 3000);
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
            continue;
        const QVariantMap props = qdbus_cast<QVariantMap>(r.arguments().constFirst());
        if (props.value(u"SystemAccount"_s).toBool())
            continue;
        out << QVariantMap{{u"login"_s, props.value(u"UserName"_s)},
                           {u"path"_s, p.path()},
                           {u"name"_s, props.value(u"RealName"_s)},
                           {u"admin"_s, props.value(u"AccountType"_s).toInt() == 1},
                           {u"icon"_s, iconUrl(props.value(u"IconFile"_s).toString())},
                           {u"uid"_s, props.value(u"Uid"_s).toULongLong()}};
    }
    return out;
}

static QVariantList passwdUsers()
{
    return UsersBackend::parsePasswd(readText(u"/etc/passwd"_s), readText(u"/etc/group"_s));
}

static QStringList sddmConfigFiles()
{
    QStringList files;
    for (const QString &dir : {u"/usr/lib/sddm/sddm.conf.d"_s, u"/etc/sddm.conf.d"_s}) {
        const QDir d(dir);
        for (const QString &f : d.entryList({u"*.conf"_s}, QDir::Files, QDir::Name))
            files << d.filePath(f);
    }
    files << u"/etc/sddm.conf"_s;
    return files;
}

UsersBackend::UsersBackend(QObject *parent)
    : UsersBackend(accountsServiceUsers, passwdUsers, sddmConfigFiles(), getuid(), parent)
{
}

UsersBackend::UsersBackend(Source accounts, Source passwd, QStringList sddmConfigs, uint currentUid, QObject *parent)
    : QObject(parent), m_accounts(std::move(accounts)), m_passwd(std::move(passwd)), m_sddmConfigs(std::move(sddmConfigs)), m_uid(currentUid)
{
    refresh();
}

UsersBackend *UsersBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new UsersBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QVariantList UsersBackend::parsePasswd(const QString &passwd, const QString &group)
{
    QStringList admins;
    for (const QString &line : group.split(u'\n')) {
        const QStringList f = line.split(u':');
        if (f.size() >= 4 && (f[0] == u"wheel" || f[0] == u"sudo" || f[0] == u"admin"))
            admins += f[3].split(u',', Qt::SkipEmptyParts);
    }
    QVariantList out;
    for (const QString &line : passwd.split(u'\n')) {
        const QStringList f = line.split(u':');
        if (f.size() < 7)
            continue;
        const uint uid = f[2].toUInt();
        const QString shell = f[6].trimmed();
        if (uid < 1000 || uid >= 60000 || shell.endsWith(u"nologin") || shell.endsWith(u"/false") || shell.isEmpty())
            continue;
        out << QVariantMap{{u"login"_s, f[0]}, {u"name"_s, f[4].section(u',', 0, 0).trimmed()},
                           {u"admin"_s, admins.contains(f[0])}, {u"icon"_s, iconUrl(f[5] + u"/.face"_s)},
                           {u"uid"_s, uid}};
    }
    return out;
}

QString UsersBackend::parseSddmAutologin(const QStringList &texts)
{
    QString user;
    for (const QString &text : texts) {
        bool inSection = false;
        for (const QString &raw : text.split(u'\n')) {
            const QString l = raw.trimmed();
            if (l.startsWith(u'['))
                inSection = l == u"[Autologin]";
            else if (inSection && l.startsWith(u"User="_s))
                user = l.mid(5).trimmed();
        }
    }
    return user;
}

void UsersBackend::refresh()
{
    QVariantList users = m_accounts ? m_accounts() : QVariantList();
    m_source = u"accountsservice"_s;
    if (users.isEmpty()) {
        users = m_passwd ? m_passwd() : QVariantList();
        m_source = u"passwd"_s;
    }
    m_path.clear();
    for (QVariant &v : users) {
        QVariantMap m = v.toMap();
        m[u"current"_s] = m.value(u"uid"_s).toUInt() == m_uid;
        if (m[u"current"_s].toBool())
            m_path = m.value(u"path"_s).toString();
        if (m.value(u"name"_s).toString().isEmpty())
            m[u"name"_s] = m.value(u"login"_s);
        v = m;
    }
    std::stable_sort(users.begin(), users.end(), [](const QVariant &a, const QVariant &b) {
        const bool ca = a.toMap().value(u"current"_s).toBool(), cb = b.toMap().value(u"current"_s).toBool();
        if (ca != cb)
            return ca;
        return a.toMap().value(u"uid"_s).toUInt() < b.toMap().value(u"uid"_s).toUInt();
    });
    m_users = users;
    QStringList texts;
    for (const QString &f : m_sddmConfigs)
        texts << readText(f);
    m_autoLogin = parseSddmAutologin(texts);
    Q_EMIT changed();
}

QString UsersBackend::nameProblem(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return tr("Enter a name.");
    if (n.toUtf8().size() > 200)
        return tr("This name is too long.");
    for (const QChar c : n)
        if (c == u':' || c == u',' || c == u'=' || c.category() == QChar::Other_Control)
            return tr("A name can\u2019t contain a colon, a comma or an equals sign.");
    return {};
}

void UsersBackend::setRealName(const QString &name)
{
    if (nameProblem(name).isEmpty())
        change(u"SetRealName"_s, name.trimmed());
}

QVariantList UsersBackend::pictures() const { return UserPicture::available(); }

void UsersBackend::setPicture(const QUrl &image)
{
    if (!canEdit())
        return;
    if (!UserPicture::save(image)) {
        m_problem = tr("This picture couldn\u2019t be used.");
        Q_EMIT changed();
        return;
    }
    ++m_revision;
    change(u"SetIconFile"_s, QDir::homePath() + u"/.face.icon"_s);   // AccountsService keeps a copy of its own
}

void UsersBackend::change(const QString &method, const QString &value)
{
    if (!canEdit())
        return;
    auto m = QDBusMessage::createMethodCall(u"org.freedesktop.Accounts"_s, m_path, u"org.freedesktop.Accounts.User"_s, method);
    m << value;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 20000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<> r = *w;
        m_problem = r.isError() ? tr("The change couldn\u2019t be saved: %1").arg(r.error().message()) : QString();
        refresh();
    });
}
