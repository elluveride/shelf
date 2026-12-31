// The room of a full-screen window under a menu bar that stays (fullscreenrule.h)
#include "fullscreenrule.h"

#include <QTest>

using namespace FullScreenRule;

class TstFullScreenRule : public QObject
{
    Q_OBJECT
    const QRectF out{0, 0, 1920, 1080}, under{0, 28, 1920, 1052};
private Q_SLOTS:
    void roomUnderTheBar()
    {
        QCOMPARE(room(out, 28, 1), under);
        QCOMPARE(room(QRectF(1920, 300, 1440, 900), 28, 2), QRectF(1920, 328, 1440, 872));
        for (double scale : {1.0, 1.25, 1.5, 1.75, 2.0}) {
            const QRectF o(0, 0, 1920 / scale, 1080 / scale), r = room(o, 28, scale);
            QCOMPARE(r.bottom(), o.bottom());
            QVERIFY(std::abs(r.top() * scale - std::round(r.top() * scale)) < 1e-9);
            QVERIFY(std::abs(r.top() - 28) <= 0.5 / scale);
        }
    }
    void fitsOnce()
    {
        Stay s;
        QCOMPARE(s.filled(out, out, under), Answer::Fit);
        QCOMPARE(s.filled(under, out, under), Answer::Leave);   // its own request comes by again
        QCOMPARE(s.settled(under, {}), Answer::Leave);
        QVERIFY(!s.whole);
    }
    void otherDisplay()   // plugged out, another mode, moved: as often as it takes
    {
        Stay s;
        for (int i = 0; i < 20; ++i) {
            const QRectF o(0, 0, 1000 + 10 * i, 800);
            QCOMPARE(s.filled(o, o, room(o, 28, 1)), Answer::Fit);
        }
        for (int i = 0; i < 20; ++i)
            QCOMPARE(s.filled(out, out, under), Answer::Fit);
        QVERIFY(!s.whole);
    }
    void needsMore()   // its smallest size doesn't fit: never asked
    {
        Stay s;
        QCOMPARE(s.filled(out, out, under, QSizeF(1920, 1080)), Answer::Leave);
        QVERIFY(s.whole);
        QCOMPARE(s.filled(out, out, under), Answer::Leave);
        Stay small;
        QCOMPARE(small.filled(out, out, under, QSizeF(640, 480)), Answer::Fit);
    }
    void answersWithMore()
    {
        Stay s;
        s.filled(out, out, under);
        QCOMPARE(s.settled(out, {}), Answer::Leave);   // hasn't answered yet
        QCOMPARE(s.settled(QRectF(0, 28, 800, 600), {}), Answer::Leave);   // smaller: nothing is cut off
        QCOMPARE(s.settled(QRectF(0, 28, 1920, 1052.6), {}), Answer::Leave);   // whole pixels at an odd scale
        QCOMPARE(s.settled(QRectF(0, 28, 1920, 1080), {}), Answer::Whole);
        QCOMPARE(s.settled(QRectF(0, 28, 1920, 1080), {}), Answer::Leave);   // once
        Stay x;
        x.filled(out, out, under);
        QCOMPARE(x.settled(under, QSizeF(1920, 1080)), Answer::Whole);   // Xwayland stretches a game of 1280 x 720
    }
    void severalDisplays()
    {
        Stay s;
        QCOMPARE(s.filled(QRectF(0, 0, 3840, 1080), out, under), Answer::Leave);
    }
};
QTEST_GUILESS_MAIN(TstFullScreenRule)
#include "tst_fullscreenrule.moc"
