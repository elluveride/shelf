// Battery > Last 24 Hours and Last 10 Days: what is made of UPower's points, and against tools/dev/netmock/mock-upower.py
#include "batteryhistory.h"
#include "netmock.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using P = BatteryHistory::Point;

class TestBatteryHistory : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void levels()
    {
        const qint64 end = 2'000'000'000;
        // newest first, as UPower gives them; off for a while in between
        const auto l = BatteryHistory::levelsOf({{end - 900, 40, 2}, {end - 3 * 3600, 60, 1}, {end - 4 * 3600, 0, 0}, {end - 10 * 3600, 80, 2}}, end);
        QCOMPARE(l.size(), 96);
        QCOMPARE(l.at(0).percent, -1.0);                    // nothing is known that early
        QCOMPARE(l.at(95 - 40).percent, 80.0);
        QCOMPARE(l.at(95 - 20).percent, 80.0);              // no news: still the same
        QCOMPARE(l.at(95 - 14).percent, -1.0);              // it was off
        QCOMPARE(l.at(95 - 12).percent, 60.0);
        QVERIFY(l.at(95 - 12).charging && !l.at(95).charging);
        QCOMPARE(l.at(95).percent, 40.0);
        QCOMPARE(BatteryHistory::levelsOf({}, end).at(95).percent, -1.0);
    }
    void days()
    {
        const QDate today(2027, 1, 1);
        const auto at = [&](int day, int hour) { return QDateTime(today.addDays(day), QTime(hour, 0)).toSecsSinceEpoch(); };
        const auto u = BatteryHistory::usedOf({{at(0, 9), 70, 2}, {at(0, 8), 90, 2}, {at(-1, 20), 100, 4}, {at(-1, 18), 20, 1}, {at(-1, 12), 20, 2}, {at(-1, 8), 95, 2},
                                               {at(-3, 8), 50, 2}, {at(-12, 8), 90, 2}}, today);
        QCOMPARE(u.size(), 10);
        QCOMPARE(u.at(9), 30.0);                            // 100 -> 90 -> 70
        QCOMPARE(u.at(8), 75.0);                            // charging gives nothing back
        QCOMPARE(u.at(7), -1.0);
        QCOMPARE(u.at(6), 40.0);
        QCOMPARE(u.at(0), -1.0);
    }
    void fromUPower()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real UPower");
        BatteryHistory none(QDBusConnection::systemBus(), nullptr);
        QTRY_VERIFY(none.asked());                          // no such service
        QVERIFY(!none.known());
        auto *mock = netmock::start(u"mock-upower.py"_s, {u"--history"_s});
        BatteryHistory h(QDBusConnection::systemBus(), nullptr);
        QTRY_VERIFY(h.asked());
        QVERIFY(h.known());
        QCOMPARE(h.levels().size(), 96);
        QCOMPARE(h.days().size(), 10);
        QCOMPARE(h.levels().last().toMap().value(u"level"_s).toDouble(), 50.0);   // the mouse, at 7 %, isn't counted
        QCOMPARE(netmock::calls(u"org.freedesktop.UPower"_s, u"GetHistory"_s).size(), 1);
        netmock::stop(mock);
    }
};

QTEST_GUILESS_MAIN(TestBatteryHistory)
#include "tst_batteryhistory.moc"
