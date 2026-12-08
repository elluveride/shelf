#include "surface.h"

#include <KWindowEffects>
#include <QRegion>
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
