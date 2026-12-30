// Two fingers sideways turn the page (swipearea.h, SwipePages.qml): with what a touchpad sends on Wayland, and never with a wheel.
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

using namespace Qt::StringLiterals;

class TestSwipe : public QObject
{
    Q_OBJECT
    QTemporaryDir m_home;
    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_root;
    QQuickWindow *m_w = nullptr;
    QQuickItem *m_s = nullptr;
    ulong m_ms = 1000;

    void event(QPoint d, Qt::ScrollPhase phase, int after = 8, QPoint at = {200, 100}, Qt::KeyboardModifiers mods = {})
    {
        m_ms += after;
        QWheelEvent e(at, m_w->mapToGlobal(QPointF(at)), phase == Qt::NoScrollPhase ? QPoint() : d, d * 8, Qt::NoButton, mods, phase, false,
                      Qt::MouseEventNotSynthesized, QPointingDevice::primaryPointingDevice());
        e.setTimestamp(m_ms);
        QCoreApplication::sendEvent(m_w, &e);
    }
    // `steps` times d, then the fingers rest and are lifted
    void swipe(QPoint d, int steps, int rest = 200, QPoint at = {200, 100})
    {
        event(d, Qt::ScrollBegin, 8, at);
        for (int i = 1; i < steps; ++i)
            event(d, Qt::ScrollUpdate, 8, at);
        event({}, Qt::ScrollEnd, rest, at);
    }
    int back() const { return m_root->property("backs").toInt(); }
    int forward() const { return m_root->property("forwards").toInt(); }
    qreal shift() const { return m_s->property("shift").toReal(); }
    bool busy() const { return m_s->property("busy").toBool(); }
    QQuickItem *item(const QString &name) const { return m_root->findChild<QQuickItem *>(name); }

private Q_SLOTS:
    void initTestCase() { qputenv("XDG_CONFIG_HOME", m_home.path().toLocal8Bit()); }
    void init()
    {
        QQmlComponent c(&m_engine);
        c.setData("import QtQuick\nimport QtQuick.Window\nimport ShelfKit\n"
                  "Window { id: w; width: 400; height: 300; visible: true; property int backs: 0; property int forwards: 0\n"
                  "SwipePages { objectName: \"s\"; anchors.fill: parent; canGoBack: true; canGoForward: true; onBack: w.backs++; onForward: w.forwards++\n"
                  "Flickable { id: f; objectName: \"f\"; anchors.fill: parent; contentHeight: 900; contentWidth: width; Scroller { of: f }\n"
                  "Flickable { id: strip; objectName: \"strip\"; y: 200; width: 400; height: 60; contentWidth: 2000; contentHeight: 60; Scroller { of: strip } } } } }", QUrl());
        m_root.reset(c.create());
        QVERIFY2(m_root, qPrintable(c.errorString()));
        m_w = qobject_cast<QQuickWindow *>(m_root.get());
        m_s = item(u"s"_s);
        QVERIFY(m_w && m_s);
        QVERIFY(QTest::qWaitForWindowExposed(m_w));
    }

    void followsTheFingers()
    {
        event({10, 0}, Qt::ScrollBegin);
        QVERIFY(busy());
        QCOMPARE(m_s->property("way").toInt(), 1);
        for (int i = 1; i <= 5; ++i) {
            event({20, 1}, Qt::ScrollUpdate);
            QCOMPARE(shift(), 20.0 * i);
        }
        event({-60, 0}, Qt::ScrollUpdate);
        QCOMPARE(shift(), 40.0);
        event({-90, 0}, Qt::ScrollUpdate);
        QCOMPARE(shift(), 0.0);   // never past where it was
        event({}, Qt::ScrollEnd, 200);
        QCOMPARE(back() + forward(), 0);
        QTRY_VERIFY(!busy());
    }
    void farEnough()
    {
        swipe({10, 0}, 16);       // 150 of 400
        QCOMPARE(back(), 1);
        QTRY_VERIFY(!busy());
        QCOMPARE(shift(), 0.0);
        swipe({-10, 0}, 16);
        QCOMPARE(forward(), 1);
        QTRY_VERIFY(!busy());
        swipe({10, 0}, 9);        // 80, and rested: not far enough
        QCOMPARE(back(), 1);
        QTRY_VERIFY(!busy());
    }
    void flick()
    {
        swipe({10, 0}, 7, 4);     // 60, let go at 1.25 px a ms
        QCOMPARE(back(), 1);
        event({10, 0}, Qt::ScrollBegin);      // far along, then thrown back
        for (int i = 0; i < 18; ++i)
            event({10, 0}, Qt::ScrollUpdate);
        for (int i = 0; i < 6; ++i)
            event({-10, 0}, Qt::ScrollUpdate);
        event({}, Qt::ScrollEnd, 4);
        QCOMPARE(back(), 1);
    }
    void nowhereToGo()
    {
        m_s->setProperty("canGoBack", false);
        swipe({10, 0}, 30);
        QVERIFY(!busy());
        m_s->setProperty("canGoForward", false);
        swipe({-10, 0}, 30);
        QCOMPARE(back() + forward(), 0);
    }
    void upAndDownAndWheelsDont()
    {
        QQuickItem *f = item(u"f"_s);
        event({0, -10}, Qt::ScrollBegin);
        for (int i = 0; i < 20; ++i)
            event({-10, -4}, Qt::ScrollUpdate);   // turned sideways later: still scrolling
        event({}, Qt::ScrollEnd, 200);
        QVERIFY(f->property("contentY").toReal() > 20);
        swipe({8, -6}, 30);                       // across
        for (int i = 0; i < 6; ++i)
            event({120, 0}, Qt::NoScrollPhase);   // a wheel that tilts
        event({10, 0}, Qt::ScrollBegin, 8, {200, 100}, Qt::ControlModifier);
        for (int i = 0; i < 20; ++i)
            event({10, 0}, Qt::ScrollUpdate, 8, {200, 100}, Qt::ControlModifier);
        event({}, Qt::ScrollEnd, 200);
        QCOMPARE(back() + forward(), 0);
        QVERIFY(!busy());
    }
    void aStripKeepsItsOwn()
    {
        swipe({-10, 0}, 20, 200, {200, 230});
        QCOMPARE(forward(), 0);
        QVERIFY(item(u"strip"_s)->property("contentX").toReal() > 100);
    }
    void leftHalfway()   // the page went away under the fingers
    {
        event({10, 0}, Qt::ScrollBegin);
        event({200, 0}, Qt::ScrollUpdate);
        QVERIFY(busy());
        m_s->setVisible(false);
        QTRY_VERIFY(!busy());
        m_s->setVisible(true);
        event({200, 0}, Qt::ScrollUpdate);
        event({}, Qt::ScrollEnd);
        QCOMPARE(back(), 0);
    }
};

QTEST_MAIN(TestSwipe)
#include "tst_swipe.moc"
