#include "packagekit.h"

#include <QDateTime>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace packagekit
{

namespace
{
const QString kService = u"org.freedesktop.PackageKit"_s;
const QString kTransaction = u"org.freedesktop.PackageKit.Transaction"_s;
constexpr qulonglong kOnlyTrusted = 1 << 1;     // PK_TRANSACTION_FLAG_ENUM_ONLY_TRUSTED: signed packages only
enum { ExitSuccess = 1, ExitCancelled = 3 };
enum { ErrNoNetwork = 2, ErrDownload = 10, ErrDependencies = 13, ErrCancelled = 17, ErrLock = 26, ErrSignature = 30, ErrNoSignature = 31, ErrFiles = 35,
       ErrMirrors = 43, ErrSpace = 46, ErrNotAuthorized = 48, ErrLockRequired = 67 };
}

static QString s_cache = u"/var/cache/PackageKit/alpm"_s;

void Transaction::setCacheDir(const QString &dir)
{
    s_cache = dir;
}

static bool fetchedSince(qint64 seconds)
{
    const auto files = QDir(s_cache).entryInfoList({u"*.db.timestamp"_s}, QDir::Files);
    return std::any_of(files.begin(), files.end(), [seconds](const QFileInfo &f) { return f.lastModified().toSecsSinceEpoch() >= seconds; });
}

Transaction::Transaction(QObject *parent)
    : QObject(parent)
{
}

void Transaction::getUpdates()
{
    m_checkFrom = QDateTime::currentSecsSinceEpoch();
    begin(u"GetUpdates"_s, {QVariant::fromValue<qulonglong>(0)});
}

void Transaction::installAndUpdate(const QString &package, const QString &repo)
{
    // of an id only the name and the repository count: the version is whatever the fresh lists say
    installAndUpdate(QStringList{repo + u'/' + package});
}

void Transaction::installAndUpdate(const QStringList &packages)
{
    QStringList ids;
    for (const QString &p : packages)
        ids << p.section(u'/', 1) + u";0;any;"_s + p.section(u'/', 0, 0);
    begin(u"UpdatePackages"_s, {QVariant::fromValue(kOnlyTrusted), ids});
}

void Transaction::installFiles(const QStringList &files)
{
    // Without the flag polkit is asked about untrusted packages, which is what these are, and never remembers the answer. The backend
    // takes .pkg.tar.gz and .xz, not .zst. It removes what conflicts without a word: whoever calls this has asked about that.
    begin(u"InstallFiles"_s, {QVariant::fromValue<qulonglong>(0), files});
}

void Transaction::remove(const QString &package)
{
    // allow_deps = false: refused when something else needs it. autoremove: what only it needed goes too.
    begin(u"RemovePackages"_s, {QVariant::fromValue(kOnlyTrusted), QStringList{package + u";0;any;installed"_s}, false, true});
}

void Transaction::begin(const QString &method, const QVariantList &args)
{
    auto bus = QDBusConnection::systemBus();
    auto *gone = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(gone, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (!m_path.isEmpty())
            finish({false, false, tr("The package service stopped unexpectedly.")});
    });
    const auto failed = [this](const QDBusError &e) { finish({false, false, e.message()}); };
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(kService, u"/org/freedesktop/PackageKit"_s, kService, u"CreateTransaction"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, method, args, failed] {
        w->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> r = *w;
        if (r.isError())
            return failed(r.error());
        if (m_stop)
            return finish({false, true, {}});
        m_path = r.value().path();
        auto bus = QDBusConnection::systemBus();
        bus.connect(kService, m_path, kTransaction, u"Package"_s, this, SLOT(onPackage(uint,QString,QString)));
        bus.connect(kService, m_path, kTransaction, u"ErrorCode"_s, this, SLOT(onError(uint,QString)));
        bus.connect(kService, m_path, kTransaction, u"Finished"_s, this, SLOT(onFinished(uint,uint)));
        bus.connect(kService, m_path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this, SLOT(onProperties(QString,QVariantMap,QStringList)));
        auto hints = QDBusMessage::createMethodCall(kService, m_path, kTransaction, u"SetHints"_s);
        hints << QStringList{u"interactive=true"_s, u"background=false"_s};
        bus.asyncCall(hints);
        auto call = QDBusMessage::createMethodCall(kService, m_path, kTransaction, method);
        call.setArguments(args);
        auto *w2 = new QDBusPendingCallWatcher(bus.asyncCall(call, 10 * 60 * 1000), this);   // somebody may be typing a password
        connect(w2, &QDBusPendingCallWatcher::finished, this, [w2, failed] {
            w2->deleteLater();
            if (w2->isError())
                failed(w2->error());
        });
    });
}

void Transaction::cancel()
{
    m_stop = true;
    if (!m_path.isEmpty() && !m_over)
        QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(kService, m_path, kTransaction, u"Cancel"_s));
}

void Transaction::onPackage(uint, const QString &id, const QString &)
{
    const QStringList f = id.split(u';');
    if (f.size() == 4)
        m_updates.append({f[0], f[1], f[3]});
}

void Transaction::onError(uint code, const QString &details)
{
    if (code == ErrCancelled || code == ErrNotAuthorized)
        m_result.cancelled = true;
    else
        m_result.error = errorText(code, details);
}

void Transaction::onFinished(uint exit, uint)
{
    m_result.ok = exit == ExitSuccess;
    // Without a network GetUpdates "succeeds" with what it knew before, or nothing. Only lists that were really fetched get a new
    // time stamp, and "no updates" must be true: the question about them, and the check for a new KWin, depend on it.
    if (m_result.ok && m_checkFrom && !fetchedSince(m_checkFrom)) {
        m_result.ok = false;
        m_result.error = errorText(ErrDownload, {});
    }
    m_result.cancelled = !m_result.ok && (m_result.cancelled || exit == ExitCancelled);
    if (!m_result.ok && !m_result.cancelled && m_result.error.isEmpty())
        m_result.error = tr("The package service reported an error.");
    finish(m_result);
}

void Transaction::onProperties(const QString &, const QVariantMap &changed, const QStringList &)
{
    if (const auto it = changed.constFind(u"Percentage"_s); it != changed.constEnd() && it->toUInt() <= 100)   // 101: not known
        Q_EMIT progress(it->toUInt() / 100.0);
}

void Transaction::finish(const Result &r)
{
    if (m_over)
        return;
    m_over = true;
    Q_EMIT done(r);
    deleteLater();
}

bool present()
{
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    if (bus.interface()->isServiceRegistered(kService))
        return true;
    const QDBusReply<QStringList> act = bus.interface()->activatableServiceNames();
    return act.isValid() && act.value().contains(kService);
}

QString errorText(uint code, const QString &details)
{
    switch (code) {
    case ErrNoNetwork:
    case ErrDownload:
    case ErrMirrors:
        return Transaction::tr("The download failed. Check your internet connection and try again.");
    case ErrLock:
    case ErrLockRequired:
        return Transaction::tr("Another program is installing software. Try again when it is done.");
    case ErrSpace:
        return Transaction::tr("There isn\u2019t enough free space.");
    case ErrSignature:
    case ErrNoSignature:
        return Transaction::tr("A package isn\u2019t signed properly, so nothing was installed.");
    default:
        return details.simplified();
    }
}

QString withoutRelease(const QString &version)
{
    return version.section(u'-', 0, -2).isEmpty() ? version : version.section(u'-', 0, -2);
}

QString wouldBreakShelf(const QList<Update> &updates, const QHash<QString, QString> &installed)
{
    for (const auto &u : updates)
        for (const auto &n : {u"kwin"_s, u"kdecoration"_s, u"qt6-base"_s, u"qt6-declarative"_s})
            if (u.name == n && installed.contains(n) && withoutRelease(u.version) != withoutRelease(installed[n]))
                return n;
    return {};
}

bool needsRestart(const QList<Update> &updates)
{
    for (const auto &u : updates)
        for (const auto &n : {u"mesa"_s, u"mesa-git"_s, u"systemd"_s, u"glibc"_s, u"nvidia-utils"_s})
            if (u.name == n)
                return true;
    // every kernel, by whatever name (linux-zen, linux-cachyos-bore), with the NVIDIA modules built for it (linux-cachyos-nvidia-open)
    static const QRegularExpression kernel(u"^(linux(-(?!api-headers|docs|firmware|headers|tools)[a-z0-9]+)*|nvidia(-[0-9]+xx)?(-open)?(-lts|-dkms)?|nvidia-[0-9]+xx-utils)$"_s);
    for (const auto &u : updates)
        if (kernel.match(u.name).hasMatch() && !u.name.endsWith(u"-headers"_s))
            return true;
    return false;
}

} // namespace packagekit
