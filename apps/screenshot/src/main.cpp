#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTimer>

#include <csignal>
#include <cstdio>
#include <sys/eventfd.h>
#include <unistd.h>

#include "providers.h"
#include "recorder.h"
#include "screenshots.h"
#include "settings.h"
#include "surface.h"

static int s_signal = -1;

// shelf-screenshot: the Cmd+Shift+5 capture toolbar (Main.qml). KWin only serves ScreenShot2 to processes whose
// desktop file lists it in X-KDE-DBUS-Restricted-Interfaces (org.shelf.screenshot.desktop).
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("Screenshot"));
    QGuiApplication::setOrganizationName(QStringLiteral("shelf"));   // ~/.config/shelf/Screenshot.conf
    QGuiApplication::setDesktopFileName(QStringLiteral("org.shelf.screenshot"));
    // the toolbar window hides itself while KWin's window picker runs; quitting is explicit (Qt.quit)
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::quit, &app, &QGuiApplication::quit, Qt::QueuedConnection);
    ShelfKit::registerImageProviders(&engine);
    Screenshots screenshots(nullptr);
    // The toolbar is ours: KWin leaves the caller's windows out of the picture (the shell keeps its own in).
    screenshots.setHideCallerWindows(true);
    QObject::connect(&screenshots, &Screenshots::captured, &app, [](const QUrl &file) {
        std::fprintf(stderr, "shelf-screenshot: saved %s\n", qPrintable(file.toLocalFile()));
    });
    QObject::connect(&screenshots, &Screenshots::failed, &app, [](const QString &reason) {
        std::fprintf(stderr, "shelf-screenshot: capture failed: %s\n", qPrintable(reason));
    });
    Recorder recorder;
    QObject::connect(&recorder, &Recorder::started, &app, [] { std::fprintf(stderr, "shelf-screenshot: recording\n"); });
    QObject::connect(&recorder, &Recorder::saved, &app, [](const QUrl &file) {
        std::fprintf(stderr, "shelf-screenshot: saved %s\n", qPrintable(file.toLocalFile()));
    });
    QObject::connect(&recorder, &Recorder::failed, &app, [](const QString &reason) {
        std::fprintf(stderr, "shelf-screenshot: recording failed: %s\n", qPrintable(reason));
    });
    // logging out while recording: finish the file first
    s_signal = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    QSocketNotifier terminated(s_signal, QSocketNotifier::Read);
    QObject::connect(&terminated, &QSocketNotifier::activated, &app, [&] {
        terminated.setEnabled(false);
        if (!recorder.recording())
            return app.quit();
        QObject::connect(&recorder, &Recorder::saved, &app, &QGuiApplication::quit);
        QObject::connect(&recorder, &Recorder::failed, &app, &QGuiApplication::quit);
        recorder.stop();
    });
    for (const int sig : {SIGTERM, SIGINT, SIGHUP})
        std::signal(sig, [](int) { const eventfd_t one = 1; (void)!::write(s_signal, &one, sizeof one); });
    ScreenshotSurface surface;
    engine.rootContext()->setContextProperty(QStringLiteral("RecordBackend"), &recorder);
    engine.rootContext()->setContextProperty(QStringLiteral("CaptureBackend"), &screenshots);
    engine.rootContext()->setContextProperty(QStringLiteral("ShelfAppearance"), ShellSettings::create(nullptr, nullptr));
    engine.rootContext()->setContextProperty(QStringLiteral("ScreenshotSurface"), &surface);
    engine.loadFromModule("ShelfScreenshot", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());

    // Harness hooks. SHELF_SCREENSHOT_MODE=screen|window|portion|recordScreen|recordWindow|recordPortion preselects a mode; SHELF_SCREENSHOT_AUTOCAPTURE=1
    // presses Capture once the toolbar is up (same path as the button).
    const QString mode = qEnvironmentVariable("SHELF_SCREENSHOT_MODE");
    if (window && !mode.isEmpty())
        QMetaObject::invokeMethod(window, "selectMode", Q_ARG(QVariant, mode));
    if (window && qEnvironmentVariableIntValue("SHELF_SCREENSHOT_AUTOCAPTURE") == 1)
        QTimer::singleShot(1500, window, [window] { QMetaObject::invokeMethod(window, "capture"); });

    const QString renderPath = qEnvironmentVariable("SHELF_SCREENSHOT_RENDER_PATH");
    if (!renderPath.isEmpty()) {
        if (!window)
            return 2;
        QTimer::singleShot(500, &app, [&app, window, renderPath] {
            const QImage image = window->grabWindow();
            const bool visibleContent = !image.isNull() && image.width() >= 300 && image.height() >= 200;
            const bool parentReady = QDir().mkpath(QFileInfo(renderPath).absolutePath());
            const bool saved = parentReady && visibleContent && image.save(renderPath);
            app.exit(saved ? 0 : 3);
        });
    }
    return app.exec();
}
