#pragma once
#include <KConfig>
#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <QDateTime>
#include <QObject>
#include <QTimer>

#include <algorithm>

// Night Shift > "Turn on until tomorrow": Night Light runs constantly until a time, then what was set before comes back. System
// Settings starts it, the shell ends it (also after a restart or a night asleep). It lies in ~/.config/shelf/nightshift beside
// what Control Center's button keeps there (nightlight.h): [Before] Active, Mode and [Until] At.
namespace NightUntil
{
inline QString file() { return QStringLiteral("shelf/nightshift"); }

// the next time it is `morning`, so at 23:00 tomorrow's and at 2:00 today's
inline QDateTime next(QTime morning, const QDateTime &now)
{
    const QDateTime today(now.date(), morning);
    return today > now ? today : QDateTime(now.date().addDays(1), morning);
}

inline QDateTime at()
{
    const KConfig own(file(), KConfig::SimpleConfig);
    return QDateTime::fromString(own.group(QStringLiteral("Until")).readEntry("At", QString()), Qt::ISODate);
}

struct Before { bool active; QString mode; };
inline Before before()
{
    const KConfig own(file(), KConfig::SimpleConfig);
    const KConfigGroup g = own.group(QStringLiteral("Before"));
    return {g.readEntry("Active", false), g.readEntry("Mode", QStringLiteral("DarkLight"))};
}

inline KConfig::WriteConfigFlags flags(bool notify) { return notify ? KConfig::Persistent | KConfig::Notify : KConfig::Persistent; }

inline void start(const QDateTime &until, bool notify = true)
{
    KConfig kwin(QStringLiteral("kwinrc"), KConfig::FullConfig), own(file(), KConfig::SimpleConfig);
    KConfigGroup g = kwin.group(QStringLiteral("NightColor")), mine = own.group(QStringLiteral("Before")), end = own.group(QStringLiteral("Until"));
    const QString mode = g.readEntry("Mode", QStringLiteral("DarkLight"));
    if (!(g.readEntry("Active", false) && mode == QStringLiteral("Constant") && mine.exists())) {   // else Control Center's button has it on: end that
        mine.writeEntry("Active", g.readEntry("Active", false));
        mine.writeEntry("Mode", mode);
    }
    end.writeEntry("At", until.toString(Qt::ISODate), flags(notify));
    own.sync();
    g.writeEntry("Mode", "Constant", flags(notify));
    g.writeEntry("Active", true, flags(notify));
    kwin.sync();
}

// `restore`: false when something else has been chosen meanwhile
inline void stop(bool restore = true, bool notify = true)
{
    const Before was = before();
    KConfig own(file(), KConfig::SimpleConfig);
    own.deleteGroup(QStringLiteral("Before"));
    own.group(QStringLiteral("Until")).deleteEntry("At", flags(notify));
    own.sync();
    if (!restore)
        return;
    KConfig kwin(QStringLiteral("kwinrc"), KConfig::FullConfig);
    KConfigGroup g = kwin.group(QStringLiteral("NightColor"));
    g.writeEntry("Mode", was.mode, flags(notify));
    g.writeEntry("Active", was.active, flags(notify));
    kwin.sync();
}

// The shell's part. Without a time set it waits for KConfig's change signal and does nothing.
class Watch : public QObject
{
public:
    explicit Watch(QObject *parent = nullptr) : QObject(parent), m_config(KConfigWatcher::create(KSharedConfig::openConfig(file(), KConfig::SimpleConfig)))
    {
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, &Watch::check);
        connect(m_config.data(), &KConfigWatcher::configChanged, this, &Watch::check);
        check();
    }
    void check()   // also after sleep and when the clock was set: timers stand still meanwhile
    {
        const QDateTime end = at();
        m_timer.stop();
        if (!end.isValid())
            return;
        const qint64 left = QDateTime::currentDateTime().msecsTo(end);
        if (left <= 0)
            stop();
        else
            m_timer.start(int(std::min<qint64>(left + 200, 10 * 60 * 1000)));
    }

private:
    KConfigWatcher::Ptr m_config;
    QTimer m_timer;
};
}
