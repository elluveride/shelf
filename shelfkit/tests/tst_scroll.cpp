// The one scroll bar of all Shelf apps (scrollcore.h, Scroller.qml): what the settings, the wheel and a touchpad do.
#include "../src/scrollcore.h"

#include <QDir>
#include <QFile>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

using namespace Qt::StringLiterals;
using namespace ShelfScroll;

class TestScroll : public QObject
{
    Q_OBJECT
    QTemporaryDir m_home;
    QQmlEngine m_engine;

    void conf(const QByteArray &text)
    {
        const QString file = m_home.path() + u"/shelf/shell.conf"_s;
        QFile f(file + u".new"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text);
        f.close();
        QFile::remove(file);
        QVERIFY(QFile::rename(f.fileName(), file));   // replaced, as QSettings does it
    }
    std::unique_ptr<QQuickWindow> window()
    {
        QQmlComponent c(&m_engine);
        c.setData("import QtQuick\nimport QtQuick.Window\nimport ShelfKit\n"
                  "Window { width: 300; height: 200; visible: true\n"
                  "Flickable { id: f; objectName: \"f\"; anchors.fill: parent; contentHeight: 1000; contentWidth: width; Scroller { of: f }\n"
                  "Rectangle { width: 300; height: 1000 } } }", QUrl());
        std::unique_ptr<QObject> o(c.create());
        if (!o) qWarning("%s", qPrintable(c.errorString()));
        return std::unique_ptr<QQuickWindow>(qobject_cast<QQuickWindow *>(o.release()));
    }
    static void wheel(QQuickWindow *w, QPoint pixel, QPoint angle, Qt::ScrollPhase phase, ulong ms, const QPointingDevice *dev = QPointingDevice::primaryPointingDevice())
    {
        QWheelEvent e({100, 100}, w->mapToGlobal(QPointF(100, 100)), pixel, angle, Qt::NoButton, Qt::NoModifier, phase, false, Qt::MouseEventNotSynthesized, dev);
        e.setTimestamp(ms);
        QCoreApplication::sendEvent(w, &e);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.path().toLocal8Bit());
        qputenv("SHELF_POINTING", "touchpad");
        QVERIFY(QDir(m_home.path()).mkdir(u"shelf"_s));
        QVERIFY(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) == m_home.path());
    }

    void settingsAreFollowedLive()
    {
        Prefs *p = Prefs::instance();
        QVERIFY(!p->always());   // automatically, with nothing but a touchpad
        QVERIFY(!p->jumpsToSpot(false));
        QVERIFY(p->jumpsToSpot(true));   // Option does the other
        conf("[Scroll]\nbars=always\nclick=spot\n");
        QTRY_VERIFY(p->always());
        QVERIFY(p->jumpsToSpot(false));
        QVERIFY(!p->jumpsToSpot(true));
        conf("[Scroll]\nbars=scrolling\n");
        QTRY_VERIFY(!p->always());
        qputenv("SHELF_POINTING", "mouse");
        p->reload();
        QVERIFY(!p->always());   // when scrolling, mouse or not
        conf("[Scroll]\nbars=auto\n");
        QTRY_VERIFY(p->always());
        qputenv("SHELF_POINTING", "touchpad");
        p->reload();
        QVERIFY(!p->always());
    }

    void knobGeometry()
    {
        const Bounds b{0, 900, 100};
        QCOMPARE(knob(100, b, 0).start, 0.0);
        const Knob end = knob(100, b, 900);
        QCOMPARE(end.start + end.length, 100.0);
        QVERIFY(end.length >= 26);
        QVERIFY(knob(100, b, 940).length < end.length);        // squeezed while stretched past the end
        QCOMPARE(positionAt(end.start, 100, b), 900.0);
        QCOMPARE(positionAt(-50, 100, b), 0.0);
    }

    void barComesAndGoes()
    {
        const auto w = window();
        QVERIFY(w && QTest::qWaitForWindowExposed(w.get()));
        auto *f = w->findChild<QQuickItem *>(u"f"_s), *bar = w->findChild<QQuickItem *>(u"verticalBar"_s);
        QVERIFY(f && bar);
        QCOMPARE(bar->opacity(), 0.0);
        f->setProperty("contentY", 100);
        QTRY_COMPARE(bar->opacity(), 1.0);
        QTRY_COMPARE_WITH_TIMEOUT(bar->opacity(), 0.0, 3000);
        conf("[Scroll]\nbars=always\n");
        QTRY_COMPARE(bar->opacity(), 1.0);
        QTest::qWait(1200);
        QCOMPARE(bar->opacity(), 1.0);
        // the pointer on it widens it; a click below the knob goes on a page, with Option to the spot
        const double narrow = bar->property("drawn").toDouble();
        QTest::mouseMove(w.get(), QPoint(294, 150));
        QTRY_VERIFY(bar->property("drawn").toDouble() > narrow + 3);
        f->setProperty("contentY", 0);
        QTest::mouseClick(w.get(), Qt::LeftButton, Qt::NoModifier, QPoint(294, 180));
        QTRY_COMPARE(f->property("contentY").toDouble(), 180.0);
        f->setProperty("contentY", 0);
        QTest::mouseClick(w.get(), Qt::LeftButton, Qt::AltModifier, QPoint(294, 180));
        QTRY_VERIFY(f->property("contentY").toDouble() > 600);
        conf("[Scroll]\nbars=auto\n");
        QTRY_VERIFY(!Prefs::instance()->always());
    }

    void mouseWheelStopsDead()
    {
        const auto w = window();
        QVERIFY(w && QTest::qWaitForWindowExposed(w.get()));
        auto *f = w->findChild<QQuickItem *>(u"f"_s);
        double least = 0, most = 0;
        const auto watch = [&](int ms) {
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < ms) {
                QTest::qWait(4);
                least = std::min(least, f->property("contentY").toDouble());
                most = std::max(most, f->property("contentY").toDouble());
            }
        };
        wheel(w.get(), {}, {0, 120}, Qt::NoScrollPhase, 1);   // up, at the top already
        watch(200);
        QCOMPARE(least, 0.0);
        QCOMPARE(most, 0.0);
        // scrolling from a program: a "touchpad" that never says it is over must not leave the page stretched
        const QPointingDevice pad(u"remote"_s, 7, QInputDevice::DeviceType::TouchPad, QPointingDevice::PointerType::Finger, QInputDevice::Capability::Scroll, 1, 3);
        wheel(w.get(), {0, 15}, {0, 120}, Qt::NoScrollPhase, 1, &pad);
        watch(200);
        QCOMPARE(least, 0.0);
        wheel(w.get(), {}, {0, -120}, Qt::NoScrollPhase, 2);
        watch(250);
        QCOMPARE(f->property("contentY").toDouble(), 72.0);
        for (int i = 0; i < 30; ++i) wheel(w.get(), {}, {0, -120}, Qt::NoScrollPhase, 3 + i);
        watch(400);
        QCOMPARE(f->property("contentY").toDouble(), 800.0);
        QCOMPARE(most, 800.0);   // never past the end
    }

    void touchpadStretchesAndCoasts()
    {
        const auto w = window();
        QVERIFY(w && QTest::qWaitForWindowExposed(w.get()));
        auto *f = w->findChild<QQuickItem *>(u"f"_s);
        const auto y = [f] { return f->property("contentY").toDouble(); };
        // past the top: it stretches less than the fingers go, and springs back
        wheel(w.get(), {}, {}, Qt::ScrollBegin, 1000);
        for (int i = 1; i <= 10; ++i) wheel(w.get(), {0, 10}, {0, 80}, Qt::ScrollUpdate, 1000 + i * 8);
        QVERIFY2(y() < -20 && y() > -100, qPrintable(QString::number(y())));
        wheel(w.get(), {}, {}, Qt::ScrollEnd, 1088);
        QTRY_COMPARE(y(), 0.0);
        // in the middle: 1:1, and it goes on after the fingers left
        wheel(w.get(), {}, {}, Qt::ScrollBegin, 3000);
        for (int i = 1; i <= 10; ++i) wheel(w.get(), {0, -5}, {0, -40}, Qt::ScrollUpdate, 3000 + i * 8);
        QCOMPARE(y(), 50.0);
        wheel(w.get(), {}, {}, Qt::ScrollEnd, 3084);
        QTest::qWait(300);
        QVERIFY(y() > 100);
        QTest::qWait(1800);
        const double rests = y();
        QTest::qWait(200);
        QCOMPARE(y(), rests);
        // a rest before letting go: no coasting
        f->setProperty("contentY", 300);
        wheel(w.get(), {}, {}, Qt::ScrollBegin, 9000);
        for (int i = 1; i <= 5; ++i) wheel(w.get(), {0, -5}, {0, -40}, Qt::ScrollUpdate, 9000 + i * 8);
        wheel(w.get(), {}, {}, Qt::ScrollEnd, 9300);
        QTest::qWait(150);
        QCOMPARE(y(), 325.0);
    }
};

QTEST_MAIN(TestScroll)
#include "tst_scroll.moc"
