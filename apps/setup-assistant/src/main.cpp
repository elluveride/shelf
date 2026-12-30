// shelf-setup-assistant: Shelf's first-login Setup Assistant (IDEA.md 9.3). QML UI in apps/setup-assistant/qml.
//   shelf-setup-assistant                 show it (any time; e.g. to redo the choices)
//   shelf-setup-assistant --autostart     what the XDG autostart entry runs: show it only in a Shelf session while
//                                         ~/.local/share/shelf/setup-assistant.pending exists and .done doesn't
//   shelf-setup-assistant --autostart-check   exit 0 if --autostart would show it, else 1 (reason on stderr)
#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QGuiApplication>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QtQml/qqmlextensionplugin.h>

#include <cstdio>
#include <cstring>

#include "frontkeeper.h"
#include "providers.h"
#include "setupassistant.h"
#include "windowshadow.h"

Q_IMPORT_QML_PLUGIN(ShelfSetupPlugin)

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    // The autostart decision runs at every login: answer it before any GUI setup.
    bool autostart = false, check = false;
    for (int i = 1; i < argc; ++i) {
        autostart = autostart || std::strcmp(argv[i], "--autostart") == 0;
        check = check || std::strcmp(argv[i], "--autostart-check") == 0;
    }
    if (autostart || check) {
        QString why;
        const bool go = SetupAssistant::shouldAutostart(SetupAssistant::dataDir(), qgetenv("SHELF_SESSION") == "1", &why);
        if (check || !go) {
            std::fprintf(stderr, "shelf-setup-assistant: %s\n", qPrintable(why));
            return check && !go ? 1 : 0;
        }
    }

    QApplication app(argc, argv);   // KDE's platform theme hands only these the portal's file panel (Choose a Picture)
    QGuiApplication::setApplicationName(u"shelf-setup-assistant"_s);
    QGuiApplication::setApplicationDisplayName(u"Setup Assistant"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.setupassistant"_s);
    QQuickStyle::setStyle(u"Basic"_s);   // popups use QtQuick.Controls.Basic; never an unknown env style

    QCommandLineParser p;
    p.setApplicationDescription(u"Shelf Setup Assistant"_s);
    p.addHelpOption();
    QCommandLineOption autostartOpt(u"autostart"_s, u"Show only on the first Shelf login (setup-assistant.pending present, .done absent)"_s);
    QCommandLineOption checkOpt(u"autostart-check"_s, u"Exit 0 if --autostart would show the assistant, else 1"_s);
    QCommandLineOption pageOpt(u"page"_s, u"Open at a page: welcome, wifi, appearance, accent, wallpaper, dock, music, keyboard, picture, done"_s, u"id"_s);
    p.addOptions({autostartOpt, checkOpt, pageOpt});
    p.process(app);

    // one assistant at a time
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    QLockFile lock((runtime.isEmpty() ? QDir::tempPath() : runtime) + u"/shelf-setup-assistant.lock"_s);
    lock.setStaleLockTime(0);
    if (!lock.tryLock(100)) {
        std::fprintf(stderr, "shelf-setup-assistant: already running\n");
        return 0;
    }

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.rootContext()->setContextProperty(u"initialPage"_s, p.value(pageOpt));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfSetup"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    if (auto *w = qobject_cast<QWindow *>(engine.rootObjects().constFirst())) {
        new ShelfWindowShadow::WindowShadow(w, w->property("cornerRadius").toFloat());
        std::fprintf(stderr, "shelf-setup-assistant: shown (%s)\n", autostart ? "first login" : "on request");
        if (autostart)
            new FrontKeeper(w, [] {   // a window can't raise itself on Wayland; the shell can
                auto call = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"ActivateApp"_s);
                call << u"org.shelf.setupassistant"_s;
                QDBusConnection::sessionBus().asyncCall(call);
            });
    }
    return app.exec();
}
