#include "../backend/minuteclock.h"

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
};

QTEST_GUILESS_MAIN(TestMinuteClock)
#include "tst_minuteclock.moc"
