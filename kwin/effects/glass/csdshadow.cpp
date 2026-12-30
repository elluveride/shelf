/*
    shelf-glass, see csdshadow.h
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "csdshadow.h"

#include "../../../decoration/shadowimage.h"
#include "scene/itemgeometry.h"
#include "scene/windowitem.h"
#include "shelf_tokens.h"
#include "window.h"

namespace KWin
{
namespace t = shelf::tokens;

bool CsdShadow::wanted(const Window *window)
{
    const RectF frame = window->frameGeometry(), buffer = window->bufferGeometry();
    return !window->isDeleted() && !window->shadow() && buffer.left() < frame.left() && buffer.right() > frame.right() && buffer.bottom() > frame.bottom();
}

CsdShadow::CsdShadow(Window *window, bool dark)
    : ImageItem(window->windowItem())
    , m_window(window)
    , m_dark(dark)
{
    stackBefore(window->windowItem()->windowContainer());
    connect(window, &Window::activeChanged, this, &CsdShadow::updatePicture);
    connect(window, &Window::frameGeometryChanged, this, &CsdShadow::updateGeometry);
    connect(window, &Window::maximizedChanged, this, &CsdShadow::updateVisibility);
    connect(window, &Window::fullScreenChanged, this, &CsdShadow::updateVisibility);
    updatePicture();
    updateVisibility();
}

void CsdShadow::setDark(bool dark)
{
    if (dark == m_dark)
        return;
    m_dark = dark;
    updatePicture();
}

void CsdShadow::updatePicture()
{
    const bool active = m_window->isActive();
    static QImage pictures[4];   // the same for all windows
    static int pads[4];
    const int key = (active ? 1 : 0) | (m_dark ? 2 : 0);
    if (pictures[key].isNull()) {
        const auto &s = active ? t::shadow_active : t::shadow_inactive;
        QMarginsF padding;
        pictures[key] = Shelf::renderShadow(t::windowRadius, s.y, s.sigma, m_dark ? s.alphaDark : s.alphaLight, &padding);
        pads[key] = int(padding.left());
    }
    m_pad = pads[key];
    setImage(pictures[key]);
    updateGeometry();
}

void CsdShadow::updateGeometry()
{
    setGeometry(RectF(-m_pad, -m_pad, m_window->width() + 2 * m_pad, m_window->height() + 2 * m_pad));
}

void CsdShadow::updateVisibility()
{
    setVisible(m_window->wantsShadowToBeRendered());
}

WindowQuadList CsdShadow::buildQuads(ItemRenderer *) const
{
    const qreal w = rect().width(), h = rect().height(), size = image().width();
    const qreal corner = (size - 4) / 2;   // the picture: corner, 4 px that are stretched, corner
    const qreal cx = std::min(corner, w / 2), cy = std::min(corner, h / 2);
    const qreal x[] = {0, cx, w - cx, w}, y[] = {0, cy, h - cy, h};
    const qreal u[] = {0, cx, size - cx, size}, v[] = {0, cy, size - cy, size};
    WindowQuadList quads;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if ((row == 1 && col == 1) || x[col + 1] <= x[col] || y[row + 1] <= y[row])   // the middle is under the window
                continue;
            WindowQuad q;
            q[0] = WindowVertex(x[col], y[row], u[col], v[row]);
            q[1] = WindowVertex(x[col + 1], y[row], u[col + 1], v[row]);
            q[2] = WindowVertex(x[col + 1], y[row + 1], u[col + 1], v[row + 1]);
            q[3] = WindowVertex(x[col], y[row + 1], u[col], v[row + 1]);
            quads.append(q);
        }
    }
    return quads;
}

} // namespace KWin
