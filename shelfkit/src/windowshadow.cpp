#include "windowshadow.h"
#include "shelf_tokens.h"

#include <KWindowShadow>
#include <QGuiApplication>
#include <QPainter>
#include <QStyleHints>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <vector>

namespace t = shelf::tokens;

namespace
{

// Gaussian blur of standard deviation sigma via three box passes on the alpha channel: a radius-r box has variance
// r(r+1)/3, three passes r(r+1), so r = sigma (rounded). shelf-decoration mixes box widths to hit sigma exactly.
void blurAlpha(QImage &img, float sigma)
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
    const int r = std::max(1, int(std::lround(std::sqrt(double(sigma) * sigma + 0.25) - 0.5)));
    auto pass = [&](std::vector<float> &src, std::vector<float> &dst, bool horizontal) {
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
    for (int k = 0; k < 3; ++k) {
        pass(a, tmp, true);
        pass(tmp, a, false);
    }
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x)
            line[x] = qRgba(0, 0, 0, std::clamp(int(a[size_t(y) * w + x]), 0, 255));
    }
}

} // namespace

ShelfWindowShadow::ShelfWindowShadow(QWindow *w)
    : QObject(w), m_window(w)
{
    connect(w, &QWindow::activeChanged, this, &ShelfWindowShadow::update);
    connect(w, &QWindow::visibleChanged, this, &ShelfWindowShadow::update);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { m_dirty = true; update(); });
    update();
}

void ShelfWindowShadow::update()
{
    if (!m_window->isVisible())
        return;
    const bool active = m_window->isActive() || !m_shadow;
    if (m_shadow && m_active == active && !m_dirty)
        return;
    m_dirty = false;
    m_active = active;
    const auto &s = active ? t::shadow_active : t::shadow_inactive;
    const int pad = int(std::ceil(3 * s.sigma + std::abs(s.y)));
    const bool dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    // The corner tile reaches this far inside the window: the arc plus the whole falloff, as in shelf-decoration. A box
    // narrower than about 6 sigma blurs to a fraction of its alpha (with radius + 2 the shadow had half its strength).
    const int c = int(std::ceil(t::windowRadius + 3 * s.sigma + std::abs(s.y)));
    const int inner = 2 * c + 1;                           // 1 px middle row/column for the edge tiles
    static QImage images[4];   // every window of the app gets the same ones, at every change of focus
    QImage &img = images[(active ? 1 : 0) | (dark ? 2 : 0)];
    if (img.isNull()) {
        img = QImage(inner + 2 * pad, inner + 2 * pad, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor::fromRgbF(0, 0, 0, dark ? s.alphaDark : s.alphaLight));
        p.drawRoundedRect(QRectF(pad, pad + s.y, inner, inner), t::windowRadius, t::windowRadius);
        p.end();
        blurAlpha(img, s.sigma);
        p.begin(&img);   // never show the shadow through the window's own (rounded) area
        p.setRenderHint(QPainter::Antialiasing);
        p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawRoundedRect(QRectF(pad, pad, inner, inner), t::windowRadius, t::windowRadius);
    }
    auto tile = [&img](int x, int y, int w, int h) {
        auto tl = KWindowShadowTile::Ptr::create();
        tl->setImage(img.copy(x, y, w, h));
        tl->create();
        return tl;
    };
    const int far = pad + c + 1;   // x/y where the right/bottom corner tiles start
    delete m_shadow;
    m_shadow = new KWindowShadow(this);
    m_shadow->setTopLeftTile(tile(0, 0, pad + c, pad + c));
    m_shadow->setTopTile(tile(pad + c, 0, 1, pad));
    m_shadow->setTopRightTile(tile(far, 0, pad + c, pad + c));
    m_shadow->setRightTile(tile(far + c, pad + c, pad, 1));
    m_shadow->setBottomRightTile(tile(far, far, pad + c, pad + c));
    m_shadow->setBottomTile(tile(pad + c, far + c, 1, pad));
    m_shadow->setBottomLeftTile(tile(0, far, pad + c, pad + c));
    m_shadow->setLeftTile(tile(0, pad + c, pad, 1));
    m_shadow->setPadding(QMargins(pad, pad, pad, pad));
    m_shadow->setWindow(m_window);
    if (!m_shadow->create())
        qWarning("KWin window shadow unavailable");
}
