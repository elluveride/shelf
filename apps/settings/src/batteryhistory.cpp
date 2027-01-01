#include "batteryhistory.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <algorithm>

using namespace Qt::StringLiterals;

static const QString kUPower = u"org.freedesktop.UPower"_s, kDevice = u"org.freedesktop.UPower.Device"_s;

BatteryHistory::BatteryHistory(const QDBusConnection &bus, QObject *parent)
    : QObject(parent), m_bus(bus)
{
    refresh();
}

static void tidy(QList<BatteryHistory::Point> &points)
{
    std::sort(points.begin(), points.end(), [](const auto &a, const auto &b) { return a.at < b.at; });
}

// UPower writes a point when something changes and one of state 0 when it starts: a level holds until the next point
QList<BatteryHistory::Level> BatteryHistory::levelsOf(QList<Point> points, qint64 end)
{
    tidy(points);
    QList<Level> out(kQuarters);
    Level now;
    qsizetype next = 0;
    for (int i = 0; i < kQuarters; ++i) {
        const qint64 until = end - qint64(kQuarters - 1 - i) * 900;
        for (; next < points.size() && points.at(next).at <= until; ++next) {
            const Point &p = points.at(next);
            now = p.state == 0 ? Level() : Level{std::clamp(p.percent, 0.0, 100.0), p.state == 1 || p.state == 4};
        }
        out[i] = now;
    }
    return out;
}

QList<double> BatteryHistory::usedOf(QList<Point> points, const QDate &today)
{
    tidy(points);
    QList<double> out(kDays, -1);
    const Point *last = nullptr;
    for (const Point &p : std::as_const(points)) {
        if (p.state == 0) { last = nullptr; continue; }
        const qint64 i = kDays - 1 - QDateTime::fromSecsSinceEpoch(p.at).date().daysTo(today);
        if (i >= 0 && i < kDays) {
            out[i] = std::max(0.0, out[i]);
            if (last && last->percent > p.percent) out[i] += last->percent - p.percent;
        }
        last = &p;
    }
    return out;
}

void BatteryHistory::refresh()
{
    if (m_open) return;
    m_batteries.clear();
    ++m_open;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(kUPower, u"/org/freedesktop/UPower"_s, kUPower, u"EnumerateDevices"_s), 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (const QDBusPendingReply<QList<QDBusObjectPath>> r = *w; r.isValid())
            for (const QDBusObjectPath &p : r.value()) device(p.path());
        answered();
    });
}

void BatteryHistory::device(const QString &path)
{
    ++m_open;
    auto get = QDBusMessage::createMethodCall(kUPower, path, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    get << kDevice;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(get, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, path] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        // a mouse's battery is one too, but doesn't supply the computer
        if (r.isValid() && r.value().value(u"Type"_s).toUInt() == 2 && r.value().value(u"PowerSupply"_s).toBool() && r.value().value(u"HasHistory"_s).toBool()) {
            ++m_open;
            auto ask = QDBusMessage::createMethodCall(kUPower, path, kDevice, u"GetHistory"_s);
            ask << u"charge"_s << uint(kDays * 86400) << uint(20000);   // the last: at most so many points, or they are averaged
            auto *h = new QDBusPendingCallWatcher(m_bus.asyncCall(ask, 10000), this);
            connect(h, &QDBusPendingCallWatcher::finished, this, [this, h] {
                h->deleteLater();
                if (const QDBusMessage m = h->reply(); m.type() == QDBusMessage::ReplyMessage && m.signature() == u"a(udu)") {
                    QList<Point> points;
                    const auto list = m.arguments().constFirst().value<QDBusArgument>();
                    list.beginArray();
                    while (!list.atEnd()) {
                        uint at = 0, state = 0;
                        double percent = 0;
                        list.beginStructure();
                        list >> at >> percent >> state;
                        list.endStructure();
                        points.append({at, percent, state});
                    }
                    list.endArray();
                    if (!points.isEmpty()) m_batteries.append(points);
                }
                answered();
            });
        }
        answered();
    });
}

void BatteryHistory::answered()
{
    if (--m_open == 0) work();
}

void BatteryHistory::work()
{
    m_asked = true;
    m_end = QDateTime::currentDateTime();
    m_levels.clear();
    m_days.clear();
    m_known = false;
    QList<QList<Level>> levels;
    QList<QList<double>> used;
    for (const auto &b : std::as_const(m_batteries)) {
        levels << levelsOf(b, m_end.toSecsSinceEpoch());
        used << usedOf(b, m_end.date());
    }
    for (int i = 0; i < kQuarters; ++i) {          // two batteries: their mean
        double sum = 0;
        int n = 0;
        bool charging = false;
        for (const auto &l : std::as_const(levels))
            if (l.at(i).percent >= 0) { sum += l.at(i).percent; ++n; charging = charging || l.at(i).charging; }
        m_known = m_known || n;
        m_levels << QVariantMap{{u"level"_s, n ? sum / n : -1}, {u"charging"_s, charging}};
    }
    for (int i = 0; i < kDays; ++i) {
        double sum = 0;
        int n = 0;
        for (const auto &u : std::as_const(used))
            if (u.at(i) >= 0) { sum += u.at(i); ++n; }
        m_known = m_known || n;
        m_days << QVariantMap{{u"date"_s, QDateTime(m_end.date().addDays(i - kDays + 1), QTime(12, 0))}, {u"used"_s, n ? sum / n : -1}};
    }
    Q_EMIT changed();
}
