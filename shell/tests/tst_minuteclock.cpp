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
    // Many jumps, small and large, both ways, some while the last one is still being handled: what is reported adds up to what
    // the clock moved, and it is quiet when the clock is
    void clockSetAgainAndAgain()
    {
        QFile shim(qEnvironmentVariable("CLOCKSHIM"));
        if (!qEnvironmentVariable("LD_PRELOAD").contains(u"clockshim") || !shim.open(QIODevice::ReadWrite))
            QSKIP("needs tools/dev/clockshim");
        const auto set = [&shim](qint64 ms) { shim.seek(0); shim.write(reinterpret_cast<const char *>(&ms), sizeof ms); shim.flush(); };
        set(0);
        QTest::qWait(100);
        ClockWatch w;
        qint64 sum = 0, at = 0;
        int events = 0;
        connect(&w, &ClockWatch::jumped, this, [&](qint64 ms) { sum += ms; ++events; });
        const qint64 steps[] = {900, 900, 900, -1500, 7 * 3600'000, -7 * 3600'000, 1999, 1, 2001, -365LL * 86400'000, 365LL * 86400'000, 50, 3000, -3000,
                                40LL * 365 * 86400'000, -40LL * 365 * 86400'000};
        for (int round = 0; round < 3; ++round)
            for (const qint64 s : steps) {
                set(at += s);
                QTest::qWait(round * 25);
                QVERIFY(events <= 200);
            }
        QTest::qWait(300);
        QVERIFY2(qAbs(sum - at) < ClockWatch::SmallMs + 50, qPrintable(QStringLiteral("%1 reported, %2 moved").arg(sum).arg(at)));
        const int then = events;
        QTest::qWait(500);
        QCOMPARE(events, then);
        set(0);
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
