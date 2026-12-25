#pragma once
// Where the still lies, and what differs from it: no windows in here, so tst_overlay can check it.
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Placement
{
// "top-left" ... "bottom-right"; "top", "left", "center" ... leave the other direction in the middle
struct Anchor {
    double x = 0, y = 0;   // 0 = left/top edges together, 1 = right/bottom edges, 0.5 = middles
};
inline bool anchorFrom(const QString &name, Anchor &a)
{
    static const QStringList known{QStringLiteral("top-left"), QStringLiteral("top"), QStringLiteral("top-right"), QStringLiteral("left"),
                                   QStringLiteral("center"), QStringLiteral("right"), QStringLiteral("bottom-left"), QStringLiteral("bottom"),
                                   QStringLiteral("bottom-right")};
    const int i = int(known.indexOf(name));
    if (i < 0)
        return false;
    a = {(i % 3) / 2.0, (i / 3) / 2.0};
    return true;
}

// The still in device pixels of the display. `picture` is its size in points (half its pixels), nudge in device pixels. The top left
// corner always lands on a whole pixel: otherwise the still itself would be blurred.
inline QRectF rect(const QSizeF &picture, double scale, const Anchor &a, const QPoint &nudge, const QSize &screenPx, double dpr)
{
    const double w = picture.width() * scale * dpr, h = picture.height() * scale * dpr;
    return {std::round((screenPx.width() - w) * a.x) + nudge.x(), std::round((screenPx.height() - h) * a.y) + nudge.y(), w, h};
}

struct Difference {
    QImage picture;      // |live - still| x gain, transparent where the still isn't
    double mean = 0;     // of all channels, 0..255
    double off = 0;      // share of the pixels that differ by more than 8
};
inline Difference difference(const QImage &live, const QImage &still, const QRectF &at, int gain)
{
    QImage under = live.convertToFormat(QImage::Format_RGB32);
    QImage over(under.size(), QImage::Format_ARGB32_Premultiplied);
    over.fill(Qt::transparent);
    {
        QPainter p(&over);
        // halved in steps first: one smooth step down to less than half skips pixels
        QImage s = still;
        while (s.width() > 2 * at.width() + 1)
            s = s.scaled(s.width() / 2, s.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(at, s);
    }
    Difference d;
    d.picture = QImage(under.size(), QImage::Format_ARGB32_Premultiplied);
    qint64 sum = 0, n = 0, off = 0;
    for (int y = 0; y < under.height(); ++y) {
        const QRgb *a = reinterpret_cast<const QRgb *>(under.constScanLine(y));
        const QRgb *b = reinterpret_cast<const QRgb *>(over.constScanLine(y));
        QRgb *o = reinterpret_cast<QRgb *>(d.picture.scanLine(y));
        for (int x = 0; x < under.width(); ++x) {
            if (qAlpha(b[x]) < 255) {   // a window's shadow and what lies outside
                o[x] = 0;
                continue;
            }
            const int r = std::abs(qRed(a[x]) - qRed(b[x])), g = std::abs(qGreen(a[x]) - qGreen(b[x])), l = std::abs(qBlue(a[x]) - qBlue(b[x]));
            sum += r + g + l;
            ++n;
            off += std::max({r, g, l}) > 8;
            o[x] = qRgb(std::min(255, r * gain), std::min(255, g * gain), std::min(255, l * gain));
        }
    }
    if (n) {
        d.mean = double(sum) / double(3 * n);
        d.off = double(off) / double(n);
    }
    return d;
}
}
