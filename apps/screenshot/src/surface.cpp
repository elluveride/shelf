#include "surface.h"

#include <KWindowEffects>
#include <LayerShellQt/window.h>
#include <KWaylandExtras>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QProcess>
#include <QRegion>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>

static QRegion roundedRegion(const QRect &r, int radius)
{
    radius = qBound(0, radius, qMin(r.width(), r.height()) / 2);
    if (radius <= 0)
        return QRegion(r);
    const int d = 2 * radius;
    QRegion region(r.adjusted(radius, 0, -radius, 0));
    region += QRegion(r.adjusted(0, radius, 0, -radius));
    region += QRegion(QRect(r.left(), r.top(), d, d), QRegion::Ellipse);
    region += QRegion(QRect(r.right() - d + 1, r.top(), d, d), QRegion::Ellipse);
    region += QRegion(QRect(r.left(), r.bottom() - d + 1, d, d), QRegion::Ellipse);
    region += QRegion(QRect(r.right() - d + 1, r.bottom() - d + 1, d, d), QRegion::Ellipse);
    return region;
}

bool ScreenshotSurface::makeOverlay(QWindow *window)
{
    if (!window || QGuiApplication::platformName() != u"wayland")
        return false;
    using LayerWindow = LayerShellQt::Window;
    LayerWindow *lw = LayerWindow::get(window);
    if (!lw)
        return false;
    lw->setScope(QStringLiteral("screenshot-toolbar"));   // not shelf-*: glass follows the blur region alone
    lw->setLayer(LayerWindow::LayerOverlay);
    lw->setAnchors(LayerWindow::Anchors(LayerWindow::AnchorTop | LayerWindow::AnchorBottom | LayerWindow::AnchorLeft
                                        | LayerWindow::AnchorRight));
    lw->setExclusiveZone(-1);
    lw->setKeyboardInteractivity(LayerWindow::KeyboardInteractivityOnDemand);
    lw->setWantsToBeOnActiveScreen(true);
    return true;
}

void ScreenshotSurface::setInputRects(QWindow *window, const QVariantList &rects)
{
    if (!window)
        return;
    QRegion region;
    for (const QVariant &v : rects)
        region += v.toRectF().toAlignedRect();
    window->setMask(region);  // Qt Wayland: wl_surface input region; empty = whole surface
}

void ScreenshotSurface::setBlurRects(QWindow *window, const QVariantList &rects, qreal radius)
{
    if (!window)
        return;
    QRegion region;
    for (const QVariant &v : rects) {
        const QRect r = v.toRectF().toAlignedRect();
        region += roundedRegion(r, radius < 0 ? qMin(r.width(), r.height()) / 2 : qRound(radius));
    }
    KWindowEffects::enableBlurBehind(window, !region.isEmpty(), region);
}

bool ScreenshotSurface::openMarkup(QWindow *window, const QUrl &file)
{
    return openWith(window, file, QStringLiteral("shelf-preview"), QStringLiteral("org.shelf.preview"), QStringLiteral("--markup"));
}

bool ScreenshotSurface::askJarvis(QWindow *window, const QUrl &file)
{
    return openWith(window, file, QStringLiteral("shelf-jarvis"), QStringLiteral("org.shelf.jarvis"), QStringLiteral("--ask-files"));
}

bool ScreenshotSurface::reveal(QWindow *window, const QUrl &file)
{
    return openWith(window, file, QStringLiteral("shelf-finder"), QStringLiteral("org.shelf.finder"), QStringLiteral("--select"));
}

bool ScreenshotSurface::openWith(QWindow *window, const QUrl &file, const QString &name, const QString &appId, const QString &option)
{
    const QString program = QStandardPaths::findExecutable(name);
    if (program.isEmpty() || !file.isLocalFile())
        return false;
    const auto start = [this, program, option, path = file.toLocalFile(), done = std::make_shared<bool>(false)](const QString &token) {
        if (std::exchange(*done, true))
            return;
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.remove(QStringLiteral("XDG_ACTIVATION_TOKEN"));
        if (!token.isEmpty())
            env.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
        p.setProcessEnvironment(env);
        p.setProgram(program);
        p.setArguments({option, path});
        p.startDetached();
        Q_EMIT opened();
    };
    if (window && QGuiApplication::platformName() == u"wayland") {
        KWaylandExtras::xdgActivationToken(window, KWaylandExtras::lastInputSerial(window), appId)
            .then(this, start);
        QTimer::singleShot(500, this, [start] { start({}); });   // a compositor that never answers
    } else {
        QTimer::singleShot(0, this, [start] { start({}); });
    }
    return true;
}
