// The windows' shadow as a picture in nine parts: shelf-decoration's, and shelf-glass's for windows that draw their own frame.
#pragma once

#include <QImage>
#include <QMarginsF>
#include <QPainter>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Shelf
{
// Box sizes whose 3 successive passes approximate a Gaussian of standard deviation sigma
// (variance of a width-w box = (w^2 - 1) / 12; mixing two odd widths hits sigma exactly).
inline std::array<int, 3> boxRadiiForSigma(float sigma)
{
    constexpr int n = 3;
    const double ideal = std::sqrt(12.0 * sigma * sigma / n + 1);
    int wl = int(std::floor(ideal));
    if (wl % 2 == 0)
        --wl;
    wl = std::max(wl, 1);
    const int wu = wl + 2;
    const double mIdeal = (12.0 * sigma * sigma - n * wl * wl - 4.0 * n * wl - 3.0 * n) / (-4.0 * wl - 4);
    const int m = int(std::lround(mIdeal));
    std::array<int, 3> radii{};
    for (int i = 0; i < n; ++i)
        radii[i] = ((i < m ? wl : wu) - 1) / 2;
    return radii;
}

// Gaussian blur of the alpha channel: three box passes per axis.
inline void blurAlpha(QImage &img, float sigma)
{
    if (sigma <= 0)
        return;
    const int w = img.width(), h = img.height();
    std::vector<float> a(size_t(w) * h), tmp(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[size_t(y) * w + x] = qAlpha(line[x]);
    }
    auto pass = [&](std::vector<float> &src, std::vector<float> &dst, bool horizontal, int r) {
        const int n = horizontal ? w : h, m = horizontal ? h : w;
        for (int j = 0; j < m; ++j) {
            auto at = [&](int i) -> float & { return horizontal ? src[size_t(j) * w + i] : src[size_t(i) * w + j]; };
            auto out = [&](int i) -> float & { return horizontal ? dst[size_t(j) * w + i] : dst[size_t(i) * w + j]; };
            float acc = 0;
            for (int i = -r; i <= r; ++i)
                acc += at(std::clamp(i, 0, n - 1));
            for (int i = 0; i < n; ++i) {
                out(i) = acc / (2 * r + 1);
                acc += at(std::min(i + r + 1, n - 1)) - at(std::max(i - r, 0));
            }
        }
    };
    for (int r : boxRadiiForSigma(sigma)) {
        if (r < 1)
            continue;
        pass(a, tmp, true, r);
        pass(tmp, a, false, r);
    }
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x)
            line[x] = qRgba(0, 0, 0, std::clamp(int(std::lround(a[size_t(y) * w + x])), 0, 255)); // premultiplied black
    }
}

// Corner tile size of the 9-patch: the corner arc plus the whole falloff, so the 4 px edge strips in the middle
// see a straight, unattenuated edge profile (a box narrower than ~6 sigma would blur to a fraction of alpha).
inline int shadowCore(float radius, float offsetY, float sigma)
{
    return int(std::ceil(radius + 3 * sigma + std::abs(offsetY)));
}

inline QImage renderShadow(float radius, float offsetY, float sigma, float alpha, QMarginsF *padding)
{
    // 9-patch source: the window box (2 corner tiles + a 4 px strip) plus padding where the shadow spreads.
    const int pad = int(std::ceil(3 * sigma + std::abs(offsetY)));
    const int inner = 2 * shadowCore(radius, offsetY, sigma) + 4;
    QImage img(inner + 2 * pad, inner + 2 * pad, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor::fromRgbF(0, 0, 0, alpha));
        p.drawRoundedRect(QRectF(pad, pad + offsetY, inner, inner), radius, radius);
    }
    blurAlpha(img, sigma);
    // Punch out the window's own area so translucent windows don't show their shadow through themselves.
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawRoundedRect(QRectF(pad, pad, inner, inner), radius, radius);
    }
    if (padding)
        *padding = QMarginsF(pad, pad, pad, pad);
    return img;
}

} // namespace Shelf
