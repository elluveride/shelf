#include "users.h"
#include "secret.h"
#include "userpicture.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <grp.h>
#include <memory>
#include <pwd.h>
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

static const QString kService = u"org.freedesktop.Accounts"_s;
static const QString kRoot = u"/org/freedesktop/Accounts"_s;
static const QString kUser = u"org.freedesktop.Accounts.User"_s;

static QVariantMap accountFrom(const QString &path, const QVariantMap &props)
{
    return {{u"login"_s, props.value(u"UserName"_s)},
            {u"path"_s, path},
            {u"name"_s, props.value(u"RealName"_s)},
            {u"admin"_s, props.value(u"AccountType"_s).toInt() == 1},
            {u"icon"_s, iconUrl(props.value(u"IconFile"_s).toString())},
            {u"home"_s, props.value(u"HomeDirectory"_s)},
            // locked, or to be given a password at the next login: nobody gets in with it as it is
            {u"noPassword"_s, props.value(u"Locked"_s).toBool() || props.value(u"PasswordMode"_s).toInt() != 0},
            {u"homed"_s, props.value(u"UsesHomed"_s).toBool()},
            {u"remote"_s, !props.value(u"LocalAccount"_s, true).toBool()},
            {u"uid"_s, props.value(u"Uid"_s).toULongLong()}};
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
    : UsersBackend(Source(), passwdUsers, sddmConfigFiles(), getuid(), parent)
{
    auto bus = QDBusConnection::systemBus();
    for (const char *signal : {"UserAdded", "UserDeleted"})
        bus.connect(kService, kRoot, kService, QLatin1StringView(signal), this, SLOT(refreshSoon()));
    bus.connect(kService, QString(), kUser, u"Changed"_s, this, SLOT(refreshSoon()));
}

UsersBackend::UsersBackend(Source accounts, Source passwd, QStringList sddmConfigs, uint currentUid, QObject *parent)
    : QObject(parent), m_accounts(std::move(accounts)), m_passwd(std::move(passwd)), m_sddmConfigs(std::move(sddmConfigs)), m_uid(currentUid)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(100);
    connect(&m_soon, &QTimer::timeout, this, &UsersBackend::refresh);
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
    if (m_accounts) {   // tests
        take(m_accounts(), nullptr);
        return;
    }
    if (m_users.isEmpty())
        take({}, nullptr);   // /etc/passwd at once: the service may have to start first
    fetch([this, number = ++m_fetch](const Snapshot &s) {
        if (number == m_fetch)
            take(s.users, s.sessionsKnown ? &s.loggedIn : nullptr);
    });
}

void UsersBackend::take(QVariantList users, const QSet<uint> *loggedIn)
{
    m_source = u"accountsservice"_s;
    if (users.isEmpty()) {
        users = m_passwd ? m_passwd() : QVariantList();
        m_source = u"passwd"_s;
    }
    m_path.clear();
    const QVariantList all = users;
    for (QVariant &v : users) {
        QVariantMap m = v.toMap();
        const uint uid = m.value(u"uid"_s).toUInt();
        m[u"current"_s] = uid == m_uid;
        m[u"loggedIn"_s] = uid == m_uid || (loggedIn && loggedIn->contains(uid));
        m[u"deleteRefusal"_s] = refusal(Delete, uid, m_uid, all, loggedIn);
        m[u"homeRefusal"_s] = refusal(DeleteWithHome, uid, m_uid, all, loggedIn);
        m[u"demoteRefusal"_s] = refusal(Demote, uid, m_uid, all, loggedIn);
        if (uid == m_uid)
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

void UsersBackend::call(const QString &path, const QString &interface, const QString &method, const QVariantList &args,
                        std::function<void(const QDBusMessage &)> done, int timeout)
{
    const QString service = interface.startsWith(u"org.freedesktop.login1"_s) ? u"org.freedesktop.login1"_s : kService;
    auto m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);   // AccountsService asks polkit for a dialog only then
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, timeout), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done = std::move(done)] {
        w->deleteLater();
        done(w->reply());
    });
}

// The accounts and who is logged in, as they are now
void UsersBackend::fetch(std::function<void(const Snapshot &)> done)
{
    struct Work {
        Snapshot s;
        int open = 2;   // questions without an answer yet
        bool failed = false;
        std::function<void(const Snapshot &)> done;
        void close()
        {
            if (--open > 0)
                return;
            s.answered = !failed && !s.users.isEmpty();
            if (failed)
                s.users.clear();   // half a list could hide an administrator, or show one too few
            done(s);
        }
    };
    auto work = std::make_shared<Work>();
    work->done = std::move(done);
    call(u"/org/freedesktop/login1"_s, u"org.freedesktop.login1.Manager"_s, u"ListUsers"_s, {}, [work](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && r.signature() == u"a(uso)") {
            const auto list = r.arguments().constFirst().value<QDBusArgument>();
            list.beginArray();
            while (!list.atEnd()) {
                uint uid = 0;
                QString name;
                QDBusObjectPath path;
                list.beginStructure();
                list >> uid >> name >> path;
                list.endStructure();
                work->s.loggedIn.insert(uid);
            }
            list.endArray();
            work->s.sessionsKnown = true;
        }
        work->close();
    }, answerMs);
    call(kRoot, kService, u"ListCachedUsers"_s, {}, [this, work](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
            const auto paths = qdbus_cast<QList<QDBusObjectPath>>(r.arguments().constFirst());
            work->open += int(paths.size());
            for (const QDBusObjectPath &p : paths)
                call(p.path(), u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s, {kUser}, [work, path = p.path()](const QDBusMessage &r) {
                    const QVariantMap props = r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()
                        ? qdbus_cast<QVariantMap>(r.arguments().constFirst()) : QVariantMap();
                    if (props.value(u"UserName"_s).toString().isEmpty())
                        work->failed = true;
                    else if (!props.value(u"SystemAccount"_s).toBool())
                        work->s.users << accountFrom(path, props);
                    work->close();
                }, answerMs);
        } else {
            work->failed = true;
        }
        work->close();
    }, answerMs);
}

// ---------------------------------------------------------------- what is never done
static QVariantMap accountOf(const QVariantList &users, uint uid)
{
    for (const QVariant &v : users)
        if (v.toMap().value(u"uid"_s).toUInt() == uid)
            return v.toMap();
    return {};
}

// `userdel -f -r` erases the folder whoever it belongs to
static QString homeRefusal(const QVariantMap &user, const QVariantList &users)
{
    const QString home = user.value(u"home"_s).toString();
    const QFileInfo info(home);
    const QString real = info.canonicalFilePath();
    if (!home.startsWith(u'/') || real.isEmpty())
        return UsersBackend::tr("There is no home folder to delete.");
    if (info.isSymLink() || !info.isDir() || info.ownerId() != user.value(u"uid"_s).toUInt() || real.count(u'/') < 2)
        return UsersBackend::tr("The home folder %1 isn\u2019t this account\u2019s own, so it can only be kept.").arg(home);
    QStringList others{QDir::homePath()};
    for (const QVariant &v : users)
        if (v.toMap().value(u"uid"_s) != user.value(u"uid"_s))
            others << v.toMap().value(u"home"_s).toString();
    for (const QString &other : std::as_const(others)) {
        const QString o = QFileInfo(other).canonicalFilePath();
        if (!o.isEmpty() && (o == real || o.startsWith(real + u'/')))
            return UsersBackend::tr("The home folder %1 is also used by another account, so it can only be kept.").arg(home);
    }
    return {};
}

QString UsersBackend::refusal(Change change, uint uid, uint me, const QVariantList &users, const QSet<uint> *loggedIn)
{
    const QVariantMap user = accountOf(users, uid);
    if (user.isEmpty() || uid == 0)
        return tr("This account is no longer there.");
    const bool removing = change != Demote;
    if (uid == me)
        return removing ? tr("This is your own account. Another administrator has to log in to delete it.")
                        : tr("This is your own account. Another administrator has to log in to change its type.");
    if (user.value(u"admin"_s).toBool()) {
        int others = 0;   // administrators who can log in and put things right
        for (const QVariant &v : users) {
            const QVariantMap u = v.toMap();
            others += u.value(u"uid"_s).toUInt() != uid && u.value(u"admin"_s).toBool() && !u.value(u"noPassword"_s).toBool();
        }
        if (others == 0)
            return tr("This is the only administrator who can log in. Make somebody else an administrator first.");
    }
    if (!loggedIn)
        return tr("Shelf can\u2019t tell whether this user is logged in right now.");
    if (loggedIn->contains(uid))
        return tr("This user is logged in. They have to log out first.");
    if (user.value(u"homed"_s).toBool() || user.value(u"remote"_s).toBool())   // homed deletes the files even when told to keep them
        return tr("This account isn\u2019t managed on this computer in the usual way (systemd-homed or a server).");
    return change == DeleteWithHome ? homeRefusal(user, users) : QString();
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

// Your own name and picture: polkit lets everybody do that without asking
void UsersBackend::change(const QString &method, const QString &value)
{
    if (!canEdit())
        return;
    call(m_path, kUser, method, {value}, [this](const QDBusMessage &r) {
        m_problem = r.type() == QDBusMessage::ErrorMessage ? tr("The change couldn\u2019t be saved: %1").arg(r.errorMessage()) : QString();
        refresh();
        Q_EMIT changed();
    }, 20000);
}

// ---------------------------------------------------------------- changes an administrator has to allow
QString UsersBackend::loginProblem(const QString &login) const
{
    static const QRegularExpression good(u"^[a-z_][a-z0-9_-]*$"_s);
    if (login.isEmpty())
        return tr("Enter an account name.");
    if (!good.match(login).hasMatch())
        return tr("An account name has small letters (a\u2013z), digits, hyphens and underscores, and doesn\u2019t start with a digit.");
    if (login.size() > 31)
        return tr("This account name is too long.");
    const QByteArray name = login.toLatin1();
    if (getpwnam(name.constData()) || getgrnam(name.constData()))
        return tr("\u201c%1\u201d is already in use. Choose another account name.").arg(login);
    // useradd would hand somebody's old files to the new user, or leave them a home they can't write to
    if (const QString home = homeBase + u'/' + login; QFileInfo::exists(home) || QFileInfo(home).isSymLink())
        return tr("There is already a folder %1. Choose another account name.").arg(home);
    return {};
}

QString UsersBackend::suggestedLogin(const QString &name)
{
    QString out;
    for (const QChar c : name.normalized(QString::NormalizationForm_KD).toLower())
        if ((c >= u'a' && c <= u'z') || (!out.isEmpty() && c >= u'0' && c <= u'9'))
            out += c;
    return out.left(31);
}

void UsersBackend::clearProblem()
{
    if (m_problem.isEmpty())
        return;
    m_problem.clear();
    Q_EMIT changed();
}

void UsersBackend::begin()
{
    m_busy = true;
    m_problem.clear();
    Q_EMIT busyChanged();
    Q_EMIT changed();
}

void UsersBackend::end(const QString &problem, bool partly)
{
    m_busy = false;
    m_problem = problem;
    Q_EMIT busyChanged();
    Q_EMIT changed();
    refresh();
    Q_EMIT finished(problem.isEmpty(), partly);
}

QString UsersBackend::why(const QDBusMessage &reply)
{
    const QString name = reply.errorName();
    if (name.endsWith(u".PermissionDenied"))
        return tr("Nothing was changed: an administrator has to allow this with their password.");
    if (name.endsWith(u".UserExists"))
        return tr("There is already an account with this name.");
    if (name.endsWith(u".NoReply") || name.endsWith(u".Timeout") || name.endsWith(u".TimedOut"))
        return tr("The accounts service didn\u2019t answer in time. The change may still come through; look at the list before you try again.");
    if (name.endsWith(u".ServiceUnknown") || name.endsWith(u".NameHasNoOwner") || name.endsWith(u".Disconnected"))
        return tr("The accounts service (AccountsService) isn\u2019t running, so nothing was changed.");
    return tr("The accounts service couldn\u2019t do this: %1").arg(reply.errorMessage());
}

static QByteArray hashAndWipe(QObject *input)
{
    auto *source = qobject_cast<SecretSource *>(input);
    if (!source)
        return {};
    const QByteArray hash = source->secret().crypted();
    source->wipeSecret();
    return hash;
}

static QString noAnswer() { return UsersBackend::tr("The accounts service (AccountsService) doesn\u2019t answer, so nothing was changed."); }

void UsersBackend::addUser(const QString &name, const QString &login, bool admin, QObject *password)
{
    const QByteArray hash = hashAndWipe(password);   // first: a password that can't be used must not leave an account without one
    if (m_busy)
        return;
    begin();
    const QString full = name.trimmed();
    QString problem = !full.isEmpty() ? nameProblem(full) : QString();
    if (problem.isEmpty())
        problem = loginProblem(login);
    if (problem.isEmpty() && hash.isEmpty())
        problem = tr("This password can\u2019t be used. Choose another one.");
    if (!problem.isEmpty())
        return end(problem);
    fetch([=, this](const Snapshot &s) {   // a service that hangs is noticed before anybody is asked for a password
        if (!s.answered)
            return end(noAnswer());
        call(kRoot, kService, u"CreateUser"_s, {login, full, admin ? 1 : 0}, [this, login, hash](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage)
                return end(why(r));
            // until this is through the account is locked (useradd puts "!" in place of a password)
            const QString path = r.arguments().value(0).value<QDBusObjectPath>().path();
            call(path, kUser, u"SetPassword"_s, {QString::fromLatin1(hash), QString()}, [this, login](const QDBusMessage &r) {
                const bool failed = r.type() == QDBusMessage::ErrorMessage;
                end(failed ? tr("The account \u201c%1\u201d was added, but it has no password yet, so nobody can log in to it. Set one with its info button.").arg(login)
                           : QString(), failed);
            }, authorizeMs);
        }, authorizeMs);
    });
}

// Looks the account up afresh and lets `refuse` see it before anything is sent
void UsersBackend::changeAccount(const QString &login, std::function<QString(const QVariantMap &, const Snapshot &)> refuse,
                                 const QString &interface, const QString &method, std::function<QVariantList(const QVariantMap &)> args)
{
    begin();
    fetch([=, this](const Snapshot &s) {
        if (!s.answered)
            return end(noAnswer());
        QVariantMap user;
        for (const QVariant &v : s.users)
            if (v.toMap().value(u"login"_s).toString() == login)
                user = v.toMap();
        const QString no = user.isEmpty() ? tr("This account is no longer there.") : refuse(user, s);
        if (!no.isEmpty())
            return end(no);
        call(interface == kUser ? user.value(u"path"_s).toString() : kRoot, interface, method, args(user), [this](const QDBusMessage &r) {
            end(r.type() == QDBusMessage::ErrorMessage ? why(r) : QString());
        }, authorizeMs);
    });
}

void UsersBackend::setPassword(const QString &login, QObject *password)
{
    const QByteArray hash = hashAndWipe(password);
    if (m_busy)
        return;
    if (hash.isEmpty()) {
        begin();
        return end(tr("This password can\u2019t be used. Choose another one."));
    }
    changeAccount(login, [](const QVariantMap &user, const Snapshot &) {
        return user.value(u"homed"_s).toBool() || user.value(u"remote"_s).toBool()
            ? tr("This account\u2019s password is kept somewhere else (systemd-homed or a server).") : QString();
    }, kUser, u"SetPassword"_s, [hash](const QVariantMap &) { return QVariantList{QString::fromLatin1(hash), QString()}; });
}

void UsersBackend::setAdmin(const QString &login, bool admin)
{
    if (m_busy)
        return;
    changeAccount(login, [this, admin](const QVariantMap &user, const Snapshot &s) {
        return admin ? QString() : refusal(Demote, user.value(u"uid"_s).toUInt(), m_uid, s.users, s.sessionsKnown ? &s.loggedIn : nullptr);
    }, kUser, u"SetAccountType"_s, [admin](const QVariantMap &) { return QVariantList{admin ? 1 : 0}; });
}

void UsersBackend::deleteUser(const QString &login, bool removeHome)
{
    if (m_busy)
        return;
    changeAccount(login, [this, removeHome](const QVariantMap &user, const Snapshot &s) {
        return refusal(removeHome ? DeleteWithHome : Delete, user.value(u"uid"_s).toUInt(), m_uid, s.users, s.sessionsKnown ? &s.loggedIn : nullptr);
    }, kService, u"DeleteUser"_s, [removeHome](const QVariantMap &user) {
        return QVariantList{qlonglong(user.value(u"uid"_s).toLongLong()), removeHome};
    });
}
