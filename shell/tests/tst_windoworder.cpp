#include "windoworder.h"
#include "gesturesettle.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestWindowOrder : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void touchMovesToFront()
    {
        QCOMPARE(WindowOrder::touch({u"a"_s, u"b"_s, u"c"_s}, u"c"_s), QStringList({u"c"_s, u"a"_s, u"b"_s}));
        QCOMPARE(WindowOrder::touch({u"a"_s, u"b"_s}, u"n"_s), QStringList({u"n"_s, u"a"_s, u"b"_s}));
    }
    void cycleVisitsEveryWindow()
    {
        // app windows a1 a2 a3 interleaved with another app's x; a1 is frontmost
        QStringList mru = {u"a1"_s, u"x"_s, u"a2"_s, u"a3"_s};
        const QStringList app = {u"a3"_s, u"a2"_s, u"a1"_s};
        QStringList seen;
        for (int i = 0; i < 3; ++i) {
            const auto c = WindowOrder::cycle(mru, app, false);
            QVERIFY(!c.target.isEmpty());
            seen << c.target;
            mru = WindowOrder::touch(c.mru, c.target);   // what WindowTracker does once KWin reports it active
        }
        QCOMPARE(seen, QStringList({u"a2"_s, u"a3"_s, u"a1"_s}));   // not a2, a1, a2 (toggling)
    }
    void cycleReverse()
    {
        QStringList mru = {u"a1"_s, u"a2"_s, u"a3"_s};
        const auto c = WindowOrder::cycle(mru, mru, true);
        QCOMPARE(c.target, u"a3"_s);
        const auto d = WindowOrder::cycle(WindowOrder::touch(c.mru, c.target), mru, true);
        QCOMPARE(d.target, u"a2"_s);
    }
    void cycleNeedsTwoWindows()
    {
        QVERIFY(WindowOrder::cycle({u"a1"_s, u"x"_s}, {u"a1"_s}, false).target.isEmpty());
        QVERIFY(WindowOrder::cycle({}, {}, false).target.isEmpty());
    }
    void gestureSettle()
    {
        using S = QList<QPair<qint64, double>>;
        QVERIFY(GestureSettle::stayOpen(S{{0, 0.5}, {10, 0.6}}, 400, 0.6));            // past halfway, at rest
        QVERIFY(!GestureSettle::stayOpen(S{{0, 0.2}, {10, 0.3}}, 400, 0.3));           // short, at rest
        QVERIFY(GestureSettle::stayOpen(S{{100, 0.1}, {115, 0.3}}, 120, 0.3));        // flick open (13/s)
        QVERIFY(!GestureSettle::stayOpen(S{{100, 0.9}, {115, 0.7}}, 120, 0.7));       // flick back
        QVERIFY(!GestureSettle::stayOpen(S{{100, 0.1}, {115, 0.3}}, 400, 0.3));       // rested before lifting
    }
    void raiseKeepsStackingAndSkipsMinimized()
    {
        // on-screen windows least recent first; minimized ones left alone
        QCOMPARE(WindowOrder::raiseOrder({u"b"_s, u"x"_s, u"a"_s, u"m"_s}, {u"a"_s, u"b"_s}, {u"m"_s}), QStringList({u"a"_s, u"b"_s}));
        // nothing on screen: only the most recent minimized window comes back
        QCOMPARE(WindowOrder::raiseOrder({u"m2"_s, u"m1"_s}, {}, {u"m1"_s, u"m2"_s}), QStringList({u"m2"_s}));
        QCOMPARE(WindowOrder::raiseOrder({}, {}, {}), QStringList());
    }

    void unhideBringsMostRecentLast()
    {
        QCOMPARE(WindowOrder::unhideOrder({u"x"_s, u"a2"_s, u"a1"_s}, {u"a1"_s, u"a2"_s, u"a3"_s}), QStringList({u"a3"_s, u"a1"_s, u"a2"_s}));
    }
};

QTEST_GUILESS_MAIN(TestWindowOrder)
#include "tst_windoworder.moc"
