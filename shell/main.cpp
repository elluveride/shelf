// shelf-shell: one process hosting every shell surface as a layer-shell window (IDEA.md 3).
// M0: menu bar placeholder on every screen, proving the session, layer-shell and tokens pipeline.

#include <LayerShellQt/window.h>

#include <QCommandLineParser>
#include <QDir>
#include <QTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

using namespace Qt::StringLiterals;

namespace {

// Called from QML (ShellSurfaces.configure) before a surface is first shown.
// Edges: "top", "bottom", "left", "right" combined; zone = exclusive zone in px (-1 = ignore others).
class LayerConfigurator : public QObject
{
    Q_OBJECT
public:
    explicit LayerConfigurator(bool windowed, QObject *parent = nullptr)
        : QObject(parent), m_windowed(windowed) {}

    Q_INVOKABLE void configure(QQuickWindow *w, const QString &scope, const QStringList &edges,
                               int exclusiveZone, const QString &layer, bool keyboard)
    {
        if (!w || m_windowed)
            return; // --windowed: plain toplevels for development under any compositor
        auto *lw = LayerShellQt::Window::get(w);
        LayerShellQt::Window::Anchors a;
        if (edges.contains(u"top"_s)) a |= LayerShellQt::Window::AnchorTop;
        if (edges.contains(u"bottom"_s)) a |= LayerShellQt::Window::AnchorBottom;
        if (edges.contains(u"left"_s)) a |= LayerShellQt::Window::AnchorLeft;
        if (edges.contains(u"right"_s)) a |= LayerShellQt::Window::AnchorRight;
        lw->setAnchors(a);
        lw->setScope(scope);
        lw->setExclusiveZone(exclusiveZone);
        lw->setLayer(layer == u"overlay"_s ? LayerShellQt::Window::LayerOverlay
                   : layer == u"bottom"_s  ? LayerShellQt::Window::LayerBottom
                   : layer == u"background"_s ? LayerShellQt::Window::LayerBackground
                                              : LayerShellQt::Window::LayerTop);
        lw->setKeyboardInteractivity(keyboard ? LayerShellQt::Window::KeyboardInteractivityOnDemand
                                              : LayerShellQt::Window::KeyboardInteractivityNone);
        // Screen follows QWindow::screen() (set per screen by Main.qml's Instantiator).
    }

private:
    bool m_windowed;
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-shell"_s);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_s);
    QGuiApplication::setDesktopFileName(u"org.shelf.shell"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption windowed(u"windowed"_s, u"Run surfaces as normal windows (development)."_s);
    p.addOption(windowed);
    QCommandLineOption grab(u"grab"_s, u"Save every surface as PNG into <dir> after 1.5 s, then exit (dev/visual tests)."_s,
                            u"dir"_s);
    p.addOption(grab);
    QCommandLineOption demo(u"demo"_s, u"Also show a Control Center-sized glass panel (glass/lens testing)."_s);
    p.addOption(demo);
    p.process(app);

    QQmlApplicationEngine engine;
    auto *cfg = new LayerConfigurator(p.isSet(windowed), &app);
    engine.rootContext()->setContextProperty(u"LayerShell"_s, cfg);
    engine.rootContext()->setContextProperty(u"shellWindowed"_s, p.isSet(windowed));
    engine.rootContext()->setContextProperty(u"shellDemo"_s, p.isSet(demo));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfShell"_s, u"Main"_s);

    if (p.isSet(grab)) {
        const QString dir = p.value(grab);
        QDir().mkpath(dir);
        QTimer::singleShot(1500, &app, [dir] {
            int i = 0, saved = 0;
            for (QWindow *w : QGuiApplication::topLevelWindows()) {
                auto *qw = qobject_cast<QQuickWindow *>(w);
                if (!qw || !qw->isVisible())
                    continue;
                const QString file = QStringLiteral("%1/%2-%3.png").arg(dir, qw->title()).arg(i++);
                if (qw->grabWindow().save(file)) {
                    qInfo("grabbed %s (%dx%d)", qPrintable(file), qw->width(), qw->height());
                    ++saved;
                }
            }
            QCoreApplication::exit(saved ? 0 : 3);
        });
    }
    return app.exec();
}

#include "main.moc"
