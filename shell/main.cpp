// shelf-shell: one process hosting every shell surface as a layer-shell window (IDEA.md 3).
// M0: menu bar placeholder on every screen, proving the session, layer-shell and tokens pipeline.

#include <LayerShellQt/window.h>

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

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
        if (edges.contains(u"top"_qs)) a |= LayerShellQt::Window::AnchorTop;
        if (edges.contains(u"bottom"_qs)) a |= LayerShellQt::Window::AnchorBottom;
        if (edges.contains(u"left"_qs)) a |= LayerShellQt::Window::AnchorLeft;
        if (edges.contains(u"right"_qs)) a |= LayerShellQt::Window::AnchorRight;
        lw->setAnchors(a);
        lw->setScope(scope);
        lw->setExclusiveZone(exclusiveZone);
        lw->setLayer(layer == u"overlay"_qs ? LayerShellQt::Window::LayerOverlay
                   : layer == u"bottom"_qs  ? LayerShellQt::Window::LayerBottom
                   : layer == u"background"_qs ? LayerShellQt::Window::LayerBackground
                                              : LayerShellQt::Window::LayerTop);
        lw->setKeyboardInteractivity(keyboard ? LayerShellQt::Window::KeyboardInteractivityOnDemand
                                              : LayerShellQt::Window::KeyboardInteractivityNone);
        lw->setScreenConfiguration(LayerShellQt::Window::ScreenFromQWindow);
    }

private:
    bool m_windowed;
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"shelf-shell"_qs);
    QGuiApplication::setOrganizationDomain(u"shelf.org"_qs);
    QGuiApplication::setDesktopFileName(u"org.shelf.shell"_qs);
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption windowed(u"windowed"_qs, u"Run surfaces as normal windows (development)."_qs);
    p.addOption(windowed);
    p.process(app);

    QQmlApplicationEngine engine;
    auto *cfg = new LayerConfigurator(p.isSet(windowed), &app);
    engine.rootContext()->setContextProperty(u"LayerShell"_qs, cfg);
    engine.rootContext()->setContextProperty(u"shellWindowed"_qs, p.isSet(windowed));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"ShelfShell"_qs, u"Main"_qs);
    return app.exec();
}

#include "main.moc"
