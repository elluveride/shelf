#include "calendarevents.h"
#include "launch.h"
#include "minuteclock.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

CalendarEvents *CalendarEvents::create(QQmlEngine *engine, QJSEngine *)
{
    auto *c = new CalendarEvents(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/agent/calendar/upcoming.json"_s);
    if (auto *clock = engine->singletonInstance<MinuteClock *>(u"ShelfShell"_s, u"MinuteClock"_s)) {
        connect(clock, &MinuteClock::nowChanged, c, [c, clock] { c->setNow(clock->now()); });
        c->setNow(clock->now());
    }
    return c;
}

CalendarEvents::CalendarEvents(const QString &file, QObject *parent)
    : QObject(parent), m_file(file), m_now(QDateTime::currentDateTime())
{
    // The folder has to be there to be watched. It is private, like the daemon makes it.
    const QString dir = QFileInfo(file).path();
    if (!QFileInfo::exists(dir) && QDir().mkpath(QFileInfo(dir).path()))
        QDir().mkdir(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    m_watch.addPath(dir);   // the file itself is replaced each time
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, &CalendarEvents::read);
    read();
}

void CalendarEvents::setClock24h(bool on)
{
    if (on == m_clock24h)
        return;
    m_clock24h = on;
    m_coming.clear();   // `changed` is due even without events
    update();
    Q_EMIT changed();
}

void CalendarEvents::setNow(const QDateTime &now)
{
    const bool zone = now.offsetFromUtc() != m_now.offsetFromUtc();
    m_now = now;
    if (zone)
        read();   // all-day events are days here
    else
        update();
}

void CalendarEvents::read()
{
    m_events.clear();
    QFile f(m_file);
    if (f.open(QIODevice::ReadOnly) && f.size() <= MaxBytes) {
        const QJsonArray list = QJsonDocument::fromJson(f.readAll()).object().value(u"events"_s).toArray();
        for (const auto &v : list) {
            const QJsonObject o = v.toObject();
            Event e{o.value(u"key"_s).toString(), o.value(u"title"_s).toString(), o.value(u"place"_s).toString(), {}, {}, false};
            if (o.value(u"start"_s).isDouble()) {
                const double a = o.value(u"start"_s).toDouble(), b = o.value(u"end"_s).toDouble();
                if (std::abs(a) > 1e11 || std::abs(b) > 1e11)
                    continue;
                e.start = QDateTime::fromSecsSinceEpoch(qint64(a));
                e.end = QDateTime::fromSecsSinceEpoch(qint64(b));
            } else {
                const QDate first = QDate::fromString(o.value(u"day"_s).toString(), Qt::ISODate), last = QDate::fromString(o.value(u"last_day"_s).toString(), Qt::ISODate);
                e.allDay = true;
                if (first.isValid() && last.isValid()) {
                    e.start = first.startOfDay();
                    e.end = last.addDays(1).startOfDay();
                }
            }
            if (!e.key.isEmpty() && e.start.isValid() && e.end >= e.start)
                m_events.append(e);
        }
    }
    update();
}

void CalendarEvents::update()
{
    const QDate today = m_now.date();
    struct Row {
        QDate day;
        const Event *e;
    };
    QVector<Row> rows;
    for (const Event &e : std::as_const(m_events)) {
        if (e.end <= m_now && !(e.start == e.end && e.start >= m_now))
            continue;
        const QDate day = std::max(e.start.date(), today);   // one that has begun is on today
        if (today.daysTo(day) < Days)
            rows.append({day, &e});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        if (a.day != b.day)
            return a.day < b.day;
        if (a.e->allDay != b.e->allDay)
            return a.e->allDay;
        return a.e->start < b.e->start;
    });
    QVariantList out;
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    for (const Row &r : std::as_const(rows)) {
        if (out.size() == Shown)
            break;
        const qint64 off = today.daysTo(r.day);
        out.append(QVariantMap{{u"key"_s, r.e->key}, {u"title"_s, r.e->title}, {u"place"_s, r.e->place}, {u"today"_s, off == 0},
                               {u"day"_s, off == 0 ? u"Today"_s : off == 1 ? u"Tomorrow"_s : en.dayName(r.day.dayOfWeek())}, {u"time"_s, times(*r.e, r.day)}});
    }
    if (out == m_coming)
        return;
    m_coming = out;
    Q_EMIT changed();
}

// "3:00 – 4:00 PM", "11:00 AM – 1:00 PM"; one over midnight: its start on the first day, "until 9:00 AM" on the last
QString CalendarEvents::times(const Event &e, const QDate &day) const
{
    if (e.allDay)
        return u"all-day"_s;
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    const auto text = [&](const QTime &t, bool half = true) {
        const QString s = en.toString(t, m_clock24h ? u"HH:mm"_s : u"h:mm AP"_s);   // without AP "h" would count to 24
        return half || m_clock24h ? s : s.section(u' ', 0, 0);
    };
    if (e.start.date() < day)
        return e.end.date() > day ? u"all-day"_s : u"until "_s + text(e.end.time());
    if (e.end == e.start || (e.end.date() > day && e.end != day.addDays(1).startOfDay()))
        return text(e.start.time());
    const bool sameHalf = (e.start.time().hour() < 12) == (e.end.time().hour() < 12);
    return text(e.start.time(), !sameHalf) + u" – "_s + text(e.end.time());
}

void CalendarEvents::open(const QString &key)
{
    Launch::detached(u"shelf-jarvis"_s, {u"--event"_s, key});
}
