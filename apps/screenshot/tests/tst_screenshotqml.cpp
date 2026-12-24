// Cmd+Shift+5 toolbar (apps/screenshot/Main.qml) against a stub capture backend: every mode reaches the right
// backend call through real clicks on the toolbar, recording stays disabled, the timer delays the call, and the
// app closes / shows its thumbnail afterwards.
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include "providers.h"

class CaptureStub : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE void captureScreen() { calls << QStringLiteral("screen"); }
    Q_INVOKABLE void captureWindowUnderCursor() { calls << QStringLiteral("window"); }
    Q_INVOKABLE void captureArea(qreal x, qreal y, qreal w, qreal h)
    {
        calls << QStringLiteral("area");
        area = {x, y, w, h};
    }
    QStringList calls;
    QList<qreal> area;
Q_SIGNALS:
    void captured(const QUrl &file);
    void failed(const QString &reason);
};

class RecordStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available MEMBER available CONSTANT)
    Q_PROPERTY(bool microphone MEMBER microphone NOTIFY optionsChanged)
    Q_PROPERTY(bool systemAudio MEMBER systemAudio NOTIFY optionsChanged)
    Q_PROPERTY(bool showPointer MEMBER showPointer NOTIFY optionsChanged)
public:
    Q_INVOKABLE void recordScreen(QWindow *) { calls << QStringLiteral("screen"); }
    Q_INVOKABLE void recordWindow() { calls << QStringLiteral("window"); }
    Q_INVOKABLE void recordArea(qreal x, qreal y, qreal w, qreal h) { calls << QStringLiteral("area %1,%2 %3x%4").arg(x).arg(y).arg(w).arg(h); }
    bool available = true, microphone = false, systemAudio = false, showPointer = true;
    QStringList calls;
Q_SIGNALS:
    void optionsChanged();
    void saved(const QUrl &file);
    void failed(const QString &reason);
};

class SurfaceStub : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE bool makeOverlay(QWindow *) { return false; }
    Q_INVOKABLE void setInputRects(QWindow *, const QVariantList &) {}
    Q_INVOKABLE void setBlurRects(QWindow *, const QVariantList &, qreal) {}
    Q_INVOKABLE bool openMarkup(QWindow *, const QUrl &file) { marked << file; return true; }
    Q_INVOKABLE bool askJarvis(QWindow *, const QUrl &file) { asked << file; return true; }
    Q_INVOKABLE bool reveal(QWindow *, const QUrl &) { return true; }
    QList<QUrl> marked, asked;
Q_SIGNALS:
    void opened();
};

class ScreenshotQmlTest : public QObject
{
    Q_OBJECT
    CaptureStub *stub = nullptr;
    RecordStub record;
    SurfaceStub surface;
    QQmlEngine *engine = nullptr;
    QQuickWindow *win = nullptr;

    QQuickItem *item(const char *name)
    {
        auto *i = win->findChild<QQuickItem *>(QString::fromLatin1(name));
        if (!i)
            qWarning("no item %s", name);
        return i;
    }
    bool click(const char *name)
    {
        QQuickItem *i = item(name);
        if (!i || !i->isVisible()) {
            qWarning("cannot click %s", name);
            return false;
        }
        const QPointF c = i->mapToScene(QPointF(i->width() / 2, i->height() / 2));
        QTest::mouseClick(win, Qt::LeftButton, {}, c.toPoint());
        return true;
    }

private Q_SLOTS:
    void init()
    {
        stub = new CaptureStub;
        record.calls.clear();
        record.microphone = false;
        record.available = !QByteArray(QTest::currentTestFunction()).contains("Disabled") && qstrcmp(QTest::currentTestFunction(), "recordingDoesNothing") != 0;
        engine = new QQmlEngine;
        engine->rootContext()->setContextProperty(QStringLiteral("RecordBackend"), &record);
        engine->rootContext()->setContextProperty(QStringLiteral("ScreenshotSurface"), &surface);
        surface.marked.clear();
        engine->addImportPath(QString::fromLocal8Bit(qgetenv("QML_IMPORT_PATH")));
        engine->rootContext()->setContextProperty(QStringLiteral("CaptureBackend"), stub);
        ShelfKit::registerImageProviders(engine);
        QQmlComponent c(engine, QUrl(QStringLiteral("qrc:/qt/qml/ShelfScreenshot/Main.qml")));
        QVERIFY2(c.isReady(), qPrintable(c.errorString()));
        win = qobject_cast<QQuickWindow *>(c.create());
        QVERIFY2(win, qPrintable(c.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(win));
        win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(win));
    }
    void cleanup()
    {
        delete win;
        delete engine;
        delete stub;
        win = nullptr;
    }

    void layoutOrderAndDisabledRecording()
    {
        const char *order[] = {"closeButton", "modeScreen", "modeWindow", "modePortion", "recordScreen", "recordWindow", "recordPortion",
                               "optionsButton", "captureButton"};
        qreal lastX = -1;
        for (const char *n : order) {
            QQuickItem *i = item(n);
            QVERIFY2(i && i->isVisible(), n);
            const qreal x = i->mapToScene(QPointF()).x();
            QVERIFY2(x > lastX, n);
            lastX = x;
        }
        QVERIFY(!item("recordScreen")->isEnabled());
        QVERIFY(!item("recordPortion")->isEnabled());
        // the toolbar sits in the bottom half, horizontally centred
        QQuickItem *bar = item("toolbar");
        const QPointF tl = bar->mapToScene(QPointF());
        QVERIFY(tl.y() > win->height() / 2);
        QVERIFY(qAbs(tl.x() + bar->width() / 2 - win->width() / 2) <= 1);
    }

    void entireScreen()
    {
        QVERIFY(click("modeScreen"));
        QCOMPARE(win->property("mode").toString(), QStringLiteral("screen"));
        QVERIFY(item("portionSelector") && !item("portionSelector")->isVisible());
        QVERIFY(click("captureButton"));
        QCOMPARE(stub->calls, QStringList{QStringLiteral("screen")});
    }

    void selectedWindow()
    {
        QVERIFY(click("modeWindow"));
        QCOMPARE(win->property("mode").toString(), QStringLiteral("window"));
        QVERIFY(click("captureButton"));
        QCOMPARE(stub->calls, QStringList{QStringLiteral("window")});
    }

    void selectedPortion()
    {
        win->setProperty("originX", 37);
        win->setProperty("originY", 41);
        QVERIFY(click("modePortion"));
        QVERIFY(item("portionSelector")->isVisible());
        QVERIFY(QMetaObject::invokeMethod(win, "setSelection", Q_ARG(QVariant, 20), Q_ARG(QVariant, 30), Q_ARG(QVariant, 70),
                                          Q_ARG(QVariant, 80)));
        QVERIFY(click("captureButton"));
        QCOMPARE(stub->calls, QStringList{QStringLiteral("area")});
        QCOMPARE(stub->area, QList<qreal>({37 + 20, 41 + 30, 70, 80}));
    }

    void tinyPortionIsRejected()
    {
        QVERIFY(click("modePortion"));
        QVERIFY(QMetaObject::invokeMethod(win, "setSelection", Q_ARG(QVariant, 4), Q_ARG(QVariant, 4), Q_ARG(QVariant, 1),
                                          Q_ARG(QVariant, 30)));
        QVERIFY(click("captureButton"));
        QVERIFY(stub->calls.isEmpty());
    }

    void recordingDoesNothing()
    {
        QVERIFY(click("modeWindow"));
        QVERIFY(click("recordScreen"));
        QVERIFY(click("recordPortion"));
        QCOMPARE(win->property("mode").toString(), QStringLiteral("window"));
        QVariant ok;
        QVERIFY(QMetaObject::invokeMethod(win, "selectMode", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QStringLiteral("recordScreen"))));
        QCOMPARE(ok.toBool(), false);
        QVERIFY(stub->calls.isEmpty());
    }

    void recording_data()
    {
        QTest::addColumn<QString>("button");
        QTest::addColumn<QString>("call");
        QTest::newRow("screen") << "recordScreen" << "screen";
        QTest::newRow("window") << "recordWindow" << "window";
        QTest::newRow("portion") << "recordPortion" << "area 20,30 70x80";
    }
    void recording()
    {
        QFETCH(QString, button);
        QFETCH(QString, call);
        QSignalSpy quit(engine, &QQmlEngine::quit);
        win->setProperty("thumbnailMs", 60);
        QVERIFY(QMetaObject::invokeMethod(win, "setSelection", Q_ARG(QVariant, 20), Q_ARG(QVariant, 30), Q_ARG(QVariant, 70), Q_ARG(QVariant, 80)));
        QVERIFY(click(button.toLatin1().constData()));
        QVERIFY(click("optionsButton"));
        QTest::qWait(50);   // the menu lays itself out
        QVERIFY(click("menuMicrophone"));
        QVERIFY(record.microphone);
        QVERIFY(click("captureButton"));
        QVERIFY(!win->isVisible());   // the toolbar isn't in the picture
        QTRY_COMPARE(record.calls, QStringList{call});
        QVERIFY(stub->calls.isEmpty());
        Q_EMIT record.failed(QStringLiteral("x"));
        QVERIFY(win->isVisible() && item("toolbar")->isVisible() && item("errorLabel")->isVisible());
        QVERIFY(click("captureButton"));
        QTRY_COMPARE(record.calls.size(), 2);
        Q_EMIT record.saved(QUrl::fromLocalFile(QStringLiteral("/tmp/Screen Recording.mp4")));
        QVERIFY(win->isVisible() && item("thumbnail")->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(quit.count(), 1, 2000);
    }

    void optionsTimerDelaysCapture()
    {
        win->setProperty("timerUnitMs", 40);
        QVERIFY(click("optionsButton"));
        QVERIFY(item("optionsMenu")->isVisible());
        QVERIFY(click("menuTimer5"));
        QCOMPARE(win->property("timerSeconds").toInt(), 5);
        QVERIFY(!item("optionsMenu")->isVisible());
        QVERIFY(click("modeScreen"));
        QVERIFY(click("captureButton"));
        QVERIFY(stub->calls.isEmpty());
        QCOMPARE(win->property("phase").toString(), QStringLiteral("countdown"));
        QTRY_COMPARE_WITH_TIMEOUT(stub->calls, QStringList{QStringLiteral("screen")}, 2000);
    }

    void thumbnailThenQuit()
    {
        QSignalSpy quit(engine, &QQmlEngine::quit);
        win->setProperty("thumbnailMs", 60);
        QVERIFY(click("modeScreen"));
        QVERIFY(click("captureButton"));
        Q_EMIT stub->captured(QUrl::fromLocalFile(QStringLiteral("/tmp/Screenshot.png")));
        QCOMPARE(win->property("phase").toString(), QStringLiteral("thumbnail"));
        QVERIFY(item("thumbnail")->isVisible());
        QVERIFY(!item("toolbar")->isVisible());
        QTRY_COMPARE_WITH_TIMEOUT(quit.count(), 1, 2000);
    }

    void thumbnailClickOpensMarkup()
    {
        QSignalSpy quit(engine, &QQmlEngine::quit);
        const QUrl file = QUrl::fromLocalFile(QStringLiteral("/tmp/Screenshot.png"));
        QVERIFY(click("captureButton"));
        Q_EMIT stub->captured(file);
        QVERIFY(click("thumbnail"));
        QCOMPARE(surface.marked, QList<QUrl>{file});
        QCOMPARE(quit.count(), 0);   // Preview gets its activation token from this window: it stays until then
        Q_EMIT surface.opened();
        QCOMPARE(quit.count(), 1);
    }

    void thumbnailSwipePutsItAway()
    {
        QSignalSpy quit(engine, &QQmlEngine::quit);
        QVERIFY(click("captureButton"));
        Q_EMIT stub->captured(QUrl::fromLocalFile(QStringLiteral("/tmp/Screenshot.png")));
        QQuickItem *t = item("thumbnail");
        const QPoint c = t->mapToScene(QPointF(20, 20)).toPoint();
        QTest::mousePress(win, Qt::LeftButton, {}, c);
        for (int dx = 10; dx <= 60; dx += 10) QTest::mouseMove(win, c + QPoint(dx, 0));
        QCOMPARE(item("thumbnailGestures")->property("swipe").toReal(), 60.0);
        QTest::mouseRelease(win, Qt::LeftButton, {}, c + QPoint(60, 0));
        QCOMPARE(quit.count(), 1);
        QVERIFY(surface.marked.isEmpty());
    }

    void thumbnailMenuAsksJarvis()
    {
        QVERIFY(click("captureButton"));
        const QUrl shot = QUrl::fromLocalFile(QStringLiteral("/tmp/Screenshot.png"));
        Q_EMIT stub->captured(shot);
        QQuickItem *t = item("thumbnail");
        QVERIFY(t && t->isVisible());
        QTest::mouseClick(win, Qt::RightButton, {}, t->mapToScene(QPointF(20, 20)).toPoint());
        QVERIFY(win->property("thumbMenuOpen").toBool());
        QVERIFY(surface.asked.isEmpty() && surface.marked.isEmpty());   // the menu alone does nothing
        QVERIFY(click("thumbJarvis"));
        QCOMPARE(surface.asked, QList<QUrl>{shot});
        QVERIFY(!win->property("thumbMenuOpen").toBool());
    }

    void noThumbnailQuitsRightAway()
    {
        QSignalSpy quit(engine, &QQmlEngine::quit);
        QVERIFY(click("optionsButton"));
        QVERIFY(click("menuThumbnail"));
        QCOMPARE(win->property("showThumbnail").toBool(), false);
        QVERIFY(click("captureButton"));
        Q_EMIT stub->captured(QUrl::fromLocalFile(QStringLiteral("/tmp/Screenshot.png")));
        QCOMPARE(quit.count(), 1);
    }

    void failureReturnsToToolbar()
    {
        QVERIFY(click("modeScreen"));
        QVERIFY(click("captureButton"));
        Q_EMIT stub->failed(QStringLiteral("org.kde.KWin.ScreenShot2.Error.NoAuthorized"));
        QCOMPARE(win->property("phase").toString(), QStringLiteral("toolbar"));
        QVERIFY(item("toolbar")->isVisible());
        QVERIFY(item("errorLabel")->isVisible());
    }

    void closeButtonQuits()
    {
        QSignalSpy quit(engine, &QQmlEngine::quit);
        QVERIFY(click("closeButton"));
        QCOMPARE(quit.count(), 1);
        QVERIFY(stub->calls.isEmpty());
    }

    void keyboard()
    {
        QVERIFY(click("modeScreen"));
        QTest::keyClick(win, Qt::Key_Return);
        QCOMPARE(stub->calls, QStringList{QStringLiteral("screen")});
        QSignalSpy quit(engine, &QQmlEngine::quit);
        Q_EMIT stub->failed(QStringLiteral("x"));
        QTest::keyClick(win, Qt::Key_Escape);
        QCOMPARE(quit.count(), 1);
    }
};

QTEST_MAIN(ScreenshotQmlTest)
#include "tst_screenshotqml.moc"
