// shelf-not-responding: the alert for an app that ignores a close request, started by KWin through
// /usr/bin/kwin_killer_helper with KWin's own arguments:
//   -platform wayland|xcb --pid N --windowname S --applicationname ID --wid HANDLE --hostname localhost --timestamp T
// KWin ends this process (SIGTERM) when the app answers after all. Anything this can't handle (a remote X client,
// another user's process, an alert that doesn't load) goes to KDE's helper, so the user is never left without a way out.
#include "hungapp.h"
#include "providers.h"
#include "windowshadow.h"
#include "xwaylandguard.h"

#include <KWindowSystem>

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>

#include <cstdio>
#include <unistd.h>

using namespace Qt::StringLiterals;

static int kdeHelper(char **argv)
{
    const QByteArray helper = qEnvironmentVariable("SHELF_KDE_KILLER", u"/usr/lib/kwin_killer_helper"_s).toLocal8Bit();
    argv[0] = const_cast<char *>(helper.constData());
    execv(helper.constData(), argv);
    std::perror("shelf-not-responding: KDE's helper");
    return 1;
}

int main(int argc, char *argv[])
{
    // QGuiApplication takes "-platform x" out of argv: KDE's helper needs all of it
    QList<QByteArray> kept;
    for (int i = 0; i < argc; ++i)
        kept << QByteArray(argv[i]);
    QList<char *> original;
    for (QByteArray &a : kept)
        original << a.data();
    original << nullptr;

    // An X11 app's alert is an X11 window too, so that KWin can put it on the app's. With Xwayland stuck it would never show
    bool stuck = false;
    for (int i = 1; i + 1 < argc; ++i)
        if (qstrcmp(argv[i], "-platform") == 0 && qstrcmp(argv[i + 1], "xcb") == 0
            && ShelfKit::Xwayland::state(1500) == ShelfKit::Xwayland::State::Stuck) {
            stuck = true;
            argv[i + 1] = const_cast<char *>("wayland");
        }

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-not-responding"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.notresponding"_s);

    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption pid(u"pid"_s, u"Process of the app"_s, u"pid"_s), window(u"windowname"_s, u"Its window's title"_s, u"title"_s),
        id(u"applicationname"_s, u"Its desktop file name"_s, u"id"_s), wid(u"wid"_s, u"Exported window handle"_s, u"handle"_s),
        host(u"hostname"_s, u"Where it runs"_s, u"host"_s, u"localhost"_s), stamp(u"timestamp"_s, u"X11 time"_s, u"time"_s);
    p.addOptions({pid, window, id, wid, host, stamp});
    p.process(app);

    HungApp hung(p.value(pid).toLongLong(), p.value(id));
    // The app has ended and only its window is left: nothing to ask, and KDE's helper would hang as well
    if (stuck && p.value(host) == u"localhost" && hung.isGone() && ShelfKit::Xwayland::endIfStuck())
        return 0;
    if (p.value(host) != u"localhost" || !hung.canQuit())
        return kdeHelper(original.data());

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.loadFromModule(u"ShelfNotResponding"_s, u"Appearance"_s);   // binds Tokens to Shelf's appearance
    QQmlComponent alert(&engine, u"ShelfNotResponding"_s, u"HungAlert"_s);
    QObject *o = alert.createWithInitialProperties({{u"hung"_s, QVariant::fromValue<QObject *>(&hung)}});
    auto *w = qobject_cast<QQuickWindow *>(o);
    if (!w) {
        std::fprintf(stderr, "shelf-not-responding: the alert doesn't load: %s\n", qPrintable(alert.errorString()));
        return kdeHelper(original.data());
    }
    new ShelfWindowShadow(w);
    if (!stuck && p.isSet(wid) && !p.value(wid).isEmpty())
        KWindowSystem::setMainWindow(w, p.value(wid));   // KWin centres it on the hung window and keeps it above
    QObject::connect(&hung, &HungApp::done, &app, &QCoreApplication::quit);
    w->show();
    w->requestActivate();
    const int rc = app.exec();
    w->hide();
    if (stuck && hung.quitChosen())   // the app is gone, but its window would stay
        ShelfKit::Xwayland::endIfStuck();
    return rc;
}
