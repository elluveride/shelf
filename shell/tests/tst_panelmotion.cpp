// PanelMotion.qml and GrowPanel.qml: however a panel is opened, closed, pinched and turned round, with frames arriving or
// not, it ends up either in full sight or gone and without the keyboard. Never in between.
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QTest>

#include "providers.h"

using namespace Qt::StringLiterals;

class FakeLayerShell : public QObject
{
    Q_OBJECT
public:
    QString keyboard = u"none"_s;
    bool passes = true;          // input goes through to what is below
    qreal glass = 0;
    Q_INVOKABLE void setInputRect(QObject *, int, int, int w, int) { passes = w == 1; }
    Q_INVOKABLE void setKeyboard(QObject *, const QString &mode) { keyboard = mode; }
    Q_INVOKABLE void setGlassMotion(QObject *, qreal opacity, qreal, qreal = -1, qreal = -1, bool = false) { glass = opacity; }
Q_SIGNALS:
    void popupsMoving();
};

class TestPanelMotion : public QObject
{
    Q_OBJECT
    QObject *make(QQmlEngine &engine, FakeLayerShell &shell, const QByteArray &qml)
    {
        ShelfKit::registerImageProviders(&engine);
        engine.rootContext()->setContextProperty(u"LayerShell"_s, &shell);
        engine.rootContext()->setContextProperty(u"shellWindowed"_s, false);
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport ShelfKit\nimport \"file://" SHELL_DIR "\"\nimport \"file://" SHELL_DIR "/spotlight\"\n" + qml, QUrl(u"file://" SHELL_DIR "/tests/inline.qml"_s));
        QObject *o = c.create();
        if (!o)
            qWarning("%s", qPrintable(c.errorString()));
        return o;
    }

private Q_SLOTS:
    void neverInBetween_data()
    {
        QTest::addColumn<QByteArray>("kind");
        QTest::addColumn<bool>("frames");
        for (const bool frames : {true, false}) {   // false: the window is never shown, so no frame ever arrives
            QTest::addRow("menu, frames %d", frames) << QByteArray("scaleFrom: 1; inRole: \"menuIn\"; outRole: \"menuOut\"; fromFirstFrame: true") << frames;
            QTest::addRow("control center, frames %d", frames) << QByteArray("scaleFrom: 0.9; inRole: \"popover\"; fromFirstFrame: true") << frames;
            QTest::addRow("centre panel, frames %d", frames) << QByteArray("center: true") << frames;
            QTest::addRow("plain, frames %d", frames) << QByteArray() << frames;
        }
    }
    void neverInBetween()
    {
        QFETCH(QByteArray, kind);
        QFETCH(bool, frames);
        QQmlEngine engine;
        FakeLayerShell shell;
        QScopedPointer<QObject> o(make(engine, shell, "Window { id: w; width: 200; height: 200; property bool open: false; property bool pinch: false; property real progress: 0\n"
            " property alias m: motion; property alias stage: t; visible: " + QByteArray(frames ? "motion.shown" : "false") + "\n"
            " Rectangle { id: t; width: 100; height: 100; color: \"red\" }\n"
            " PanelMotion { id: motion; window: w; target: t; open: w.open; tracking: w.pinch; trackProgress: w.progress; " + kind + " } }"));
        QVERIFY(o);
        auto *m = o->property("m").value<QObject *>();
        auto *stage = o->property("stage").value<QQuickItem *>();
        QRandomGenerator random(7);
        const auto seen = [&] { return qAbs(stage->opacity() - 1) < 1e-6 && qAbs(m->property("zoom").toReal() - 1) < 1e-6 && m->property("soft").toReal() < 1e-6 && !m->property("waiting").toBool(); };
        for (int round = 0; round < 10; ++round) {
            for (int step = random.bounded(1, 8); step > 0; --step) {
                switch (random.bounded(kind.contains("center: true") ? 6 : 3)) {
                case 0: case 1: o->setProperty("open", !o->property("open").toBool()); break;
                case 2: Q_EMIT shell.popupsMoving(); break;
                case 3: o->setProperty("progress", random.bounded(1.0)); o->setProperty("pinch", true); break;
                case 4: o->setProperty("progress", random.bounded(1.0)); break;
                case 5: o->setProperty("pinch", false); break;
                }
                QTest::qWait(random.bounded(0, 60));
            }
            o->setProperty("pinch", false);
            const bool open = random.bounded(2);
            o->setProperty("open", open);
            if (open) {
                QTRY_VERIFY2_WITH_TIMEOUT(seen(), qPrintable(u"round %1: opacity %2 zoom %3 soft %4 waiting %5"_s.arg(round).arg(stage->opacity()).arg(m->property("zoom").toReal()).arg(m->property("soft").toReal()).arg(m->property("waiting").toBool())), 2000);
                QTRY_COMPARE(shell.glass, 1.0);
                QCOMPARE(shell.keyboard, u"exclusive"_s);
                QVERIFY(!shell.passes);
                QTRY_VERIFY(m->property("settled").toBool());
            } else {
                QTRY_VERIFY_WITH_TIMEOUT(!m->property("shown").toBool() && stage->opacity() < 1e-6, 2000);
                QCOMPARE(shell.keyboard, u"none"_s);
                QVERIFY(shell.passes);
            }
        }
    }
    // A pinch that takes the panel up while it blurs away: it sharpens with the fingers
    void pinchedWhileClosing()
    {
        QQmlEngine engine;
        FakeLayerShell shell;
        QScopedPointer<QObject> o(make(engine, shell, "Window { id: w; width: 200; height: 200; property bool open: true; property bool pinch: false; property real progress: 0\n"
            " property alias m: motion; visible: motion.shown; Item { id: t; width: 100; height: 100 }\n"
            " PanelMotion { id: motion; window: w; target: t; open: w.open; tracking: w.pinch; trackProgress: w.progress; center: true } }"));
        QVERIFY(o);
        auto *m = o->property("m").value<QObject *>();
        QTRY_VERIFY(m->property("settled").toBool());
        o->setProperty("open", false);
        QTRY_VERIFY(m->property("soft").toReal() > 0.2);
        o->setProperty("pinch", true);
        o->setProperty("progress", 1.0);
        QCOMPARE(m->property("soft").toReal(), 0.0);
    }
    // Results that come back while their panel is still fading: it takes the new height, whichever of the two is told first
    void growPanelTakesTheNewHeight()
    {
        QQmlEngine engine;
        FakeLayerShell shell;
        QScopedPointer<QObject> o(make(engine, shell, "Window { width: 400; height: 600; visible: true; property alias g: grow\n"
            " GrowPanel { id: grow; width: 300; fullHeight: 200; wanted: true } }"));
        QVERIFY(o);
        auto *g = o->property("g").value<QObject *>();
        QTRY_COMPARE(g->property("strength").toReal(), 1.0);
        for (const bool heightFirst : {true, false}) {
            const qreal height = g->property("fullHeight").toReal() + 150;
            g->setProperty("wanted", false);
            QTRY_VERIFY(g->property("strength").toReal() < 0.9);
            QVERIFY(g->property("strength").toReal() > 0);
            if (heightFirst) g->setProperty("fullHeight", height);
            g->setProperty("wanted", true);
            if (!heightFirst) g->setProperty("fullHeight", height);
            QTRY_COMPARE(g->property("strength").toReal(), 1.0);
            QTRY_COMPARE(g->property("liveHeight").toReal(), height);
            QTRY_COMPARE(g->property("rect").toRectF().height(), height);
        }
        // the surface goes away in the middle of it and comes back
        g->setProperty("mapped", false);
        QCOMPARE(g->property("strength").toReal(), 0.0);
        g->setProperty("mapped", true);
        QTRY_COMPARE(g->property("strength").toReal(), 1.0);
    }
};

QTEST_MAIN(TestPanelMotion)
#include "tst_panelmotion.moc"
