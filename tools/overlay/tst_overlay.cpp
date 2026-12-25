#include "placement.h"

#include <QTest>

class TestOverlay : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void anchors()
    {
        using namespace Placement;
        Anchor a;
        QVERIFY(!anchorFrom(QStringLiteral("middle"), a));
        QVERIFY(anchorFrom(QStringLiteral("top-left"), a));
        // a 2816 x 1762 still is 1408 x 881 pt
        const QSizeF still(1408, 881);
        QCOMPARE(rect(still, 1, a, {3, -2}, {1920, 1080}, 1), QRectF(3, -2, 1408, 881));
        QVERIFY(anchorFrom(QStringLiteral("bottom"), a));
        QCOMPARE(rect(still, 1, a, {}, {1920, 1080}, 1), QRectF(256, 199, 1408, 881));
        QVERIFY(anchorFrom(QStringLiteral("bottom-right"), a));
        QCOMPARE(rect(still, 1, a, {-1, 0}, {3840, 2160}, 2), QRectF(3840 - 2816 - 1, 2160 - 1762, 2816, 1762));
        // always on a whole pixel, at any scale of still and display
        QVERIFY(anchorFrom(QStringLiteral("center"), a));
        const QRectF r = rect(still, 0.973, a, {}, {2400, 1350}, 1.25);
        QCOMPARE(r.x(), std::round(r.x()));
        QCOMPARE(r.y(), std::round(r.y()));
    }
    void difference()
    {
        QImage live(40, 20, QImage::Format_RGB32), still(40, 20, QImage::Format_ARGB32_Premultiplied);
        live.fill(QColor(100, 100, 100));
        still.fill(QColor(100, 100, 100));
        const QRectF at(10, 5, 20, 10);   // the 2x still lands on 20 x 10 pixels
        auto same = Placement::difference(live, still, at, 4);
        QCOMPARE(same.mean, 0.0);
        QCOMPARE(same.off, 0.0);
        QCOMPARE(qAlpha(same.picture.pixel(0, 0)), 0);
        QCOMPARE(same.picture.pixel(15, 8), qRgb(0, 0, 0));
        live.fill(QColor(110, 100, 97));
        auto d = Placement::difference(live, still, at, 4);
        QCOMPARE(d.picture.pixel(15, 8), qRgb(40, 0, 12));
        QVERIFY(std::abs(d.mean - 13.0 / 3) < 0.01);
        QCOMPARE(d.off, 1.0);
    }
};
QTEST_MAIN(TestOverlay)
#include "tst_overlay.moc"
