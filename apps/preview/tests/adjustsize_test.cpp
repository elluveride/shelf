#include "../src/adjustsize.h"
#include <QtTest>

class AdjustSizeTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void pixelsKeepProportions();
    void pixelsFreeAspect();
    void percentUnits();
    void inchesUseResolution();
    void noResampleChangesResolutionOnly();
    void resolutionWithResampleScalesPixels();
};

void AdjustSizeTest::pixelsKeepProportions() {
    SizeModel m(QSize(400, 300), 72);
    QVERIFY(m.keepProportions());
    m.setWidth(200);
    QCOMPARE(m.pixelSize(), QSize(200, 150));
    m.setHeight(600);
    QCOMPARE(m.pixelSize(), QSize(800, 600));
    QCOMPARE(m.width(), 800.0);
}

void AdjustSizeTest::pixelsFreeAspect() {
    SizeModel m(QSize(400, 300), 72);
    m.setKeepProportions(false);
    m.setWidth(100);
    QCOMPARE(m.pixelSize(), QSize(100, 300));
    m.setWidth(0);   // clamped to at least one pixel
    QCOMPARE(m.pixelSize().width(), 1);
}

void AdjustSizeTest::percentUnits() {
    SizeModel m(QSize(400, 300), 72);
    m.setUnit(SizeModel::Percent);
    QCOMPARE(m.width(), 100.0);
    m.setWidth(50);
    QCOMPARE(m.pixelSize(), QSize(200, 150));
    QCOMPARE(m.height(), 50.0);
}

void AdjustSizeTest::inchesUseResolution() {
    SizeModel m(QSize(300, 150), 150);
    m.setUnit(SizeModel::Inches);
    QCOMPARE(m.width(), 2.0);
    m.setWidth(4);
    QCOMPARE(m.pixelSize(), QSize(600, 300));
    m.setUnit(SizeModel::Centimeters);
    QVERIFY(qAbs(m.width() - 10.16) < 1e-6);
}

void AdjustSizeTest::noResampleChangesResolutionOnly() {
    SizeModel m(QSize(300, 150), 150);
    m.setResample(false);
    m.setUnit(SizeModel::Inches);
    m.setWidth(1);   // same pixels in half the paper size -> twice the resolution
    QCOMPARE(m.pixelSize(), QSize(300, 150));
    QVERIFY(qAbs(m.resolution() - 300) < 1e-6);
    QVERIFY(qAbs(m.height() - 0.5) < 1e-6);
    m.setUnit(SizeModel::Pixels);
    m.setWidth(10);   // pixel size is fixed without resampling
    QCOMPARE(m.pixelSize(), QSize(300, 150));
}

void AdjustSizeTest::resolutionWithResampleScalesPixels() {
    SizeModel m(QSize(300, 150), 150);
    m.setResolution(300);   // keep paper size, double the pixels
    QCOMPARE(m.pixelSize(), QSize(600, 300));
}

QTEST_MAIN(AdjustSizeTest)
#include "adjustsize_test.moc"
