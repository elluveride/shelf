#include "overlay.h"
#include "providers.h"

#include <LayerShellQt/window.h>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>

#include <cstdio>

using namespace Qt::StringLiterals;

static const char *const Help =
    "shelf-overlay [STILL] [options]   a macOS still over the live desktop; clicks and keys go through it\n"
    "  STILL              a piece of its name (\"control-center\"), or a picture file\n"
    "  --opacity 0.5      --scale 1 | 0.98 | fit (the display's width)      --grow 0.001\n"
    "  --nudge 1,0        by device pixels      --at 0,0   back to its place\n"
    "  --anchor bottom    which edges lie together: top-left, top, top-right, left, center, ... bottom-right\n"
    "  --mode blend | difference | blink        --gain 4   (difference: how much it is amplified)\n"
    "  --show  --hide     --panel on | off      --screen DP-1 (at the start only)\n"
    "  list   status   off\n"
    "A second call changes the overlay that is already up. The panel takes the keyboard only while its Keys button is on.\n"
    "Stills: $SHELF_STILLS, or design/reference-pack/web of the repository.\n";

int main(int argc, char **argv)
{
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    if (args.contains(u"--help"_s) || args.contains(u"-h"_s)) {
        std::fputs(Help, stdout);
        return 0;
    }
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-overlay"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.overlay"_s);

    QDBusConnection bus = QDBusConnection::sessionBus();
    const auto print = [](const QString &s) { std::fputs(qPrintable(s), stdout); std::fflush(stdout); };
    if (!bus.registerService(u"org.shelf.Overlay"_s)) {
        QDBusInterface other(u"org.shelf.Overlay"_s, u"/Overlay"_s, u"org.shelf.Overlay"_s);
        const QDBusReply<QString> r = other.call(u"Command"_s, args, QDir::currentPath());
        print(r.isValid() ? r.value() : r.error().message() + u'\n');
        return r.isValid() ? 0 : 1;
    }

    Overlay overlay;
    if (args.contains(u"off"_s) || args == QStringList{u"status"_s} || args == QStringList{u"list"_s}) {   // nothing is up
        print(args.contains(u"list"_s) ? overlay.run({u"list"_s}, {}) : u"no overlay\n"_s);
        return 0;
    }
    QScreen *screen = QGuiApplication::primaryScreen();
    if (const int i = int(args.indexOf(u"--screen"_s)); i >= 0) {
        const QString name = args.value(i + 1);
        args.remove(i, std::min<qsizetype>(2, args.size() - i));
        for (QScreen *s : QGuiApplication::screens())
            if (s->name() == name)
                screen = s;
    }
    overlay.setScreen(screen);
    print(overlay.run(args, QDir::currentPath()));

    QQmlApplicationEngine engine;
    ShelfKit::registerImageProviders(&engine);
    engine.addImageProvider(u"difference"_s, new DifferenceProvider(&overlay));
    engine.rootContext()->setContextProperty(u"Overlay"_s, &overlay);
    engine.loadFromModule("ShelfOverlay", "Picture");
    engine.loadFromModule("ShelfOverlay", "Panel");
    if (engine.rootObjects().size() != 2)
        return 1;
    QQuickWindow *windows[2];
    for (int i = 0; i < 2; ++i) {
        windows[i] = qobject_cast<QQuickWindow *>(engine.rootObjects()[i]);
        windows[i]->setScreen(screen);
        using L = LayerShellQt::Window;
        if (!QGuiApplication::platformName().startsWith("wayland"_L1))
            continue;
        L *l = L::get(windows[i]);
        l->setScope(i ? u"overlay-panel"_s : u"overlay-picture"_s);   // not shelf-*: no glass
        l->setLayer(L::LayerOverlay);
        l->setExclusiveZone(-1);
        l->setKeyboardInteractivity(L::KeyboardInteractivityNone);
        l->setActivateOnShow(false);
        if (i == 0) {
            l->setAnchors(L::Anchors(L::AnchorTop | L::AnchorBottom | L::AnchorLeft | L::AnchorRight));
            windows[0]->setMask(QRegion(-1, -1, 1, 1));   // the pointer goes through
        } else {
            const auto place = [&overlay, l, w = windows[1]] {
                const int c = overlay.property("corner").toInt();   // clockwise from the top left
                l->setAnchors(L::Anchors((c == 0 || c == 1 ? L::AnchorTop : L::AnchorBottom) | (c == 0 || c == 3 ? L::AnchorLeft : L::AnchorRight)));
                l->setMargins(QMargins(12, 40, 12, 96));
                const auto want = overlay.property("keys").toBool() ? L::KeyboardInteractivityOnDemand : L::KeyboardInteractivityNone;
                if (l->keyboardInteractivity() != want)
                    l->setKeyboardInteractivity(want);
                w->requestUpdate();   // both count from the next commit
            };
            QObject::connect(&overlay, &Overlay::changed, windows[1], place);
            place();
        }
    }
    for (QQuickWindow *w : windows)
        w->show();
    overlay.attach(windows[0], windows[1]);
    bus.registerObject(u"/Overlay"_s, &overlay, QDBusConnection::ExportScriptableSlots);
    return app.exec();
}
