#include "userswitch.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QFileSystemWatcher>

#include <memory>
#include <unistd.h>

using namespace Qt::StringLiterals;

static const QString kSaver = u"org.freedesktop.ScreenSaver"_s;
static const QString kLogind = u"org.freedesktop.login1"_s;
static const QString kSddm = u"org.freedesktop.DisplayManager"_s;

UserSwitch::UserSwitch(const QString &passwdFile, QObject *parent) : QObject(parent), m_passwd(passwdFile)
{
    m_seatPath = qEnvironmentVariable("XDG_SEAT_PATH");   // SDDM sets it for the sessions it starts
    if (!m_seatPath.startsWith(u"/org/freedesktop/DisplayManager/"_s))
        m_seatPath = u"/org/freedesktop/DisplayManager/Seat0"_s;
    m_lockLimit.setSingleShot(true);
    connect(&m_lockLimit, &QTimer::timeout, this, [this] {
        fail(tr("The screen couldn\u2019t be locked, so the login window wasn\u2019t opened."));
    });
    // an account added or deleted (useradd puts a new file in place of the old one), SDDM started or stopped
    auto *files = new QFileSystemWatcher({m_passwd}, this);
    auto *soon = new QTimer(this);
    soon->setSingleShot(true);
    soon->setInterval(500);
    connect(files, &QFileSystemWatcher::fileChanged, soon, qOverload<>(&QTimer::start));
    connect(soon, &QTimer::timeout, this, [this, files] {
        if (!files->files().contains(m_passwd))
            files->addPath(m_passwd);
        refresh();
    });
    auto *sddm = new QDBusServiceWatcher(kSddm, QDBusConnection::systemBus(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(sddm, &QDBusServiceWatcher::serviceOwnerChanged, this, &UserSwitch::refresh);
    refresh();
}

UserSwitch *UserSwitch::instance()
{
    static auto *s = new UserSwitch(nullptr);
    return s;
}

UserSwitch *UserSwitch::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

QVariantList UserSwitch::people(const QByteArray &passwd, uint current)
{
    QVariantList out;
    for (const QByteArray &line : passwd.split('\n')) {
        const QList<QByteArray> f = line.split(':');
        if (f.size() < 7)
            continue;
        const uint uid = f[2].toUInt();
        const QByteArray shell = f[6].trimmed();
        if (uid < 1000 || uid >= 60000 || shell.isEmpty() || shell.endsWith("nologin") || shell.endsWith("/false"))
            continue;
        const QString login = QString::fromUtf8(f[0]), name = QString::fromUtf8(f[4]).section(u',', 0, 0).trimmed();
        out << QVariantMap{{u"login"_s, login}, {u"name"_s, name.isEmpty() ? login : name}, {u"current"_s, uid == current}};
    }
    return out;
}

void UserSwitch::call(bool system, const QString &service, const QString &path, const QString &interface, const QString &method,
                      const QVariantList &args, int timeout, std::function<void(const QDBusMessage &)> done)
{
    auto m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    m.setAutoStartService(false);
    const auto bus = system ? QDBusConnection::systemBus() : QDBusConnection::sessionBus();
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, timeout), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done = std::move(done)] {
        w->deleteLater();
        done(w->reply());
    });
}

void UserSwitch::refresh()
{
    const bool was = available();
    QFile f(m_passwd);
    const QVariantList now = f.open(QIODevice::ReadOnly) ? people(f.readAll(), getuid()) : QVariantList();
    if (now != m_users) {
        m_users = now;
        Q_EMIT usersChanged();
    }
    if (available() != was)
        Q_EMIT availableChanged();
    if (m_users.size() < 2)
        return;   // most computers: SDDM isn't even asked
    call(true, u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s, u"NameHasOwner"_s, {kSddm}, answerMs,
         [this](const QDBusMessage &r) {
             const bool before = available();
             m_seat = r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toBool();
             if (available() != before)
                 Q_EMIT availableChanged();
         });
}

void UserSwitch::setStep(Step s)
{
    const bool was = busy();
    m_step = s;
    if (busy() != was)
        Q_EMIT busyChanged();
}

void UserSwitch::fail(const QString &problem)
{
    m_lockLimit.stop();
    ++m_run;
    m_problem = problem;
    setStep(Idle);
    Q_EMIT failed(problem);
}

void UserSwitch::start()
{
    if (busy() || !available())
        return;
    m_problem.clear();
    ++m_run;
    setStep(Locking);
    m_lockLimit.start(lockMs);
    if (!m_listening)
        m_listening = QDBusConnection::sessionBus().connect(QString(), u"/ScreenSaver"_s, kSaver, u"ActiveChanged"_s, this, SLOT(lockChanged(bool)));
    // Lock() on a locked screen does nothing; its answer isn't taken for the lock itself, GetActive's is
    call(false, kSaver, u"/ScreenSaver"_s, kSaver, u"Lock"_s, {}, lockMs, [this, run = m_run](const QDBusMessage &) {
        if (run == m_run)
            askLocked();
    });
    askLocked();
}

void UserSwitch::askLocked()
{
    call(false, kSaver, u"/ScreenSaver"_s, kSaver, u"GetActive"_s, {}, answerMs, [this, run = m_run](const QDBusMessage &r) {
        if (run == m_run && r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toBool())
            lockChanged(true);
    });
}

void UserSwitch::lockChanged(bool locked)
{
    if (m_step == Locking && locked) {
        m_lockLimit.stop();
        setStep(Switching);
        findGreeter();
    } else if (m_step == Switching && !locked) {
        fail(tr("The screen was unlocked, so the login window wasn\u2019t opened."));
    }
}

// A login window left open on this seat: SDDM would put another one next to it
void UserSwitch::findGreeter()
{
    struct Search {
        int open = 1;
        QString id;
    };
    auto search = std::make_shared<Search>();
    const auto close = [this, search, run = m_run] {
        if (--search->open > 0 || run != m_run)
            return;
        if (search->id.isEmpty())
            return openGreeter();
        call(true, kLogind, u"/org/freedesktop/login1"_s, u"org.freedesktop.login1.Manager"_s, u"ActivateSession"_s, {search->id}, answerMs,
             [this, run](const QDBusMessage &r) {
                 if (run != m_run)
                     return;
                 if (r.type() == QDBusMessage::ErrorMessage)
                     return openGreeter();   // it closed meanwhile
                 setStep(Idle);
                 Q_EMIT switched();
             });
    };
    call(true, kLogind, u"/org/freedesktop/login1"_s, u"org.freedesktop.login1.Manager"_s, u"ListSessions"_s, {}, answerMs,
         [this, search, close](const QDBusMessage &r) {
             if (r.type() == QDBusMessage::ReplyMessage && r.signature() == "a(susso)"_L1) {
                 const QString seat = u"seat"_s + m_seatPath.section(u"Seat"_s, -1);
                 const auto list = r.arguments().constFirst().value<QDBusArgument>();
                 list.beginArray();
                 while (!list.atEnd()) {
                     uint uid = 0;
                     QString id, user, on;
                     QDBusObjectPath path;
                     list.beginStructure();
                     list >> id >> uid >> user >> on >> path;
                     list.endStructure();
                     if (on != seat || uid >= 1000)
                         continue;
                     ++search->open;
                     call(true, kLogind, path.path(), u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s, {u"org.freedesktop.login1.Session"_s}, answerMs,
                          [search, close, id](const QDBusMessage &r) {
                              const QVariantMap p = r.type() == QDBusMessage::ReplyMessage ? qdbus_cast<QVariantMap>(r.arguments().value(0)) : QVariantMap();
                              if (p.value(u"Class"_s).toString() == u"greeter"_s && p.value(u"State"_s).toString() != u"closing"_s)
                                  search->id = id;
                              close();
                          });
                 }
                 list.endArray();
             }
             close();
         });
}

void UserSwitch::openGreeter()
{
    call(true, kSddm, m_seatPath, u"org.freedesktop.DisplayManager.Seat"_s, u"SwitchToGreeter"_s, {}, answerMs, [this, run = m_run](const QDBusMessage &r) {
        if (run != m_run)
            return;
        if (r.type() == QDBusMessage::ErrorMessage)
            return fail(tr("The login screen (SDDM) couldn\u2019t open another login window: %1").arg(r.errorMessage()));
        setStep(Idle);
        Q_EMIT switched();
    });
}
