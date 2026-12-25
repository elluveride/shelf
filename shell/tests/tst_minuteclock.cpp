#include "../backend/minuteclock.h"

#include <QFile>
#include <QSignalSpy>
#include <QTest>

class TestMinuteClock : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void nextMinute_data()
    {
        QTest::addColumn<qint64>("now");
        QTest::addColumn<qint64>("next");
        QTest::newRow("on the minute") << qint64(1'800'000'000) << qint64(1'800'000'060);
        QTest::newRow("just after") << qint64(1'800'000'001) << qint64(1'800'000'060);
        QTest::newRow("just before") << qint64(1'800'000'059) << qint64(1'800'000'060);
    }
    void nextMinute()
    {
        QFETCH(qint64, now);
        QFETCH(qint64, next);
        QCOMPARE(MinuteClock::nextMinute(now), next);
    }
    // the real timer: silent within the minute, fires once when it turns
    void ticksWhenTheMinuteTurns()
    {
        MinuteClock c;
        QSignalSpy spy(&c, &MinuteClock::nowChanged);
        const QDateTime before = c.now();
        QVERIFY(spy.wait(62'000));
        QCOMPARE(c.now().time().second(), 0);
        QVERIFY(c.now() > before);
        QCOMPARE(spy.count(), 1);
    }
    // The clock is set by hours, both ways, with the stand-in clock of tools/dev/clockshim (CTest shell-clockwatch)
    void clockSet_data()
    {
        QTest::addColumn<qint64>("ms");
        QTest::newRow("7 h forward") << qint64(7 * 3600'000);
        QTest::newRow("7 h back") << qint64(-7 * 3600'000);
    }
    void clockSet()
    {
        QFile shim(qEnvironmentVariable("CLOCKSHIM"));
        if (!qEnvironmentVariable("LD_PRELOAD").contains(u"clockshim") || !shim.open(QIODevice::ReadWrite))
            QSKIP("needs tools/dev/clockshim");
        const auto set = [&shim](qint64 ms) {
            QVERIFY(shim.seek(0));
            QCOMPARE(shim.write(reinterpret_cast<const char *>(&ms), sizeof ms), qint64(sizeof ms));
            QVERIFY(shim.flush());
        };
        QFETCH(qint64, ms);
        set(0);
        QTest::qWait(100);
        MinuteClock c;
        ClockWatch w;
        QSignalSpy shown(&c, &MinuteClock::nowChanged), jumped(&w, &ClockWatch::jumped);
        const QDateTime before = QDateTime::currentDateTime();
        set(500);   // the network's fine tuning
        QTest::qWait(200);
        QCOMPARE(jumped.count(), 0);
        shown.clear();
        set(ms);
        QTRY_COMPARE_WITH_TIMEOUT(jumped.count(), 1, 1000);
        QVERIFY(qAbs(jumped.first().first().toLongLong() - ms) < 1000);
        QVERIFY(shown.count() >= 1);   // the menu bar shows the new time at once
        QVERIFY(qAbs(before.msecsTo(c.now()) - ms) < 3000);
        set(0);
        QTRY_COMPARE_WITH_TIMEOUT(jumped.count(), 2, 1000);
    }
    // seconds in the menu bar: silent until asked for, silent again afterwards
    void secondsOnlyWhileRunning()
    {
        SecondClock c;
        QSignalSpy spy(&c, &SecondClock::nowChanged);
        QVERIFY(!c.running());
        QVERIFY(!spy.wait(2'300));
        c.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 3, 4'000);   // at once, then every second
        c.setRunning(false);
        spy.clear();
        QVERIFY(!spy.wait(2'300));
    }
};

QTEST_GUILESS_MAIN(TestMinuteClock)
#include "tst_minuteclock.moc"
