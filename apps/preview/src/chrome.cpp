#include "chrome.h"
#include "documenttitle.h"
#include "symbols.h"
#include "theme.h"

#include <QGuiApplication>
#include <QLineF>
#include <QMouseEvent>
#include <QtMath>
#include <QPainter>
#include <QPainterPath>
#include <QHBoxLayout>
#include <QStyleHints>
#include <QVariantAnimation>
#include <QWindow>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;
using namespace shelfui;

// ---------------------------------------------------------------- traffic lights (port of shelf-decoration's)
namespace {
struct LightColors { QColor top, mid, bottom, rim, arcTop, arcBottom, glow, glyph; };
#define SHELF_LIGHT(name, m)                                                                                           \
    LightColors{qc(t::trafficGlass_##name##_top_##m), qc(t::trafficGlass_##name##_mid_##m),                         \
                qc(t::trafficGlass_##name##_bottom_##m), qc(t::trafficGlass_##name##_rim_##m),                      \
                qc(t::trafficGlass_##name##_arcTop_##m), qc(t::trafficGlass_##name##_arcBottom_##m),                \
                qc(t::trafficGlass_##name##_glow_##m), QColor()}
LightColors lightColors(int kind, bool dark)   // 0 close, 1 minimize, 2 zoom, 3 inactive
{
    LightColors c;
    switch (kind) {
    case 0: c = dark ? SHELF_LIGHT(close, dark) : SHELF_LIGHT(close, light);
            c.glyph = qc(dark ? t::trafficGlass_close_glyph_dark : t::trafficGlass_close_glyph_light); break;
    case 1: c = dark ? SHELF_LIGHT(minimize, dark) : SHELF_LIGHT(minimize, light);
            c.glyph = qc(dark ? t::trafficGlass_minimize_glyph_dark : t::trafficGlass_minimize_glyph_light); break;
    case 2: c = dark ? SHELF_LIGHT(zoom, dark) : SHELF_LIGHT(zoom, light);
            c.glyph = qc(dark ? t::trafficGlass_zoom_glyph_dark : t::trafficGlass_zoom_glyph_light); break;
    default: c = dark ? SHELF_LIGHT(inactive, dark) : SHELF_LIGHT(inactive, light); break;
    }
    return c;
}
#undef SHELF_LIGHT

QColor withAlpha(QColor c, qreal f) { c.setAlphaF(c.alphaF() * f); return c; }

QConicalGradient edgeGradient(const QColor &upper, const QColor &lower, bool sides)
{
    QConicalGradient g(QPointF(0, 0), 0);
    constexpr int steps = 48;
    for (int i = 0; i <= steps; ++i) {
        const qreal f = qreal(i) / steps, theta = f * 2 * M_PI;
        const qreal s = std::sin(theta), c = std::cos(theta);
        g.setColorAt(f, withAlpha(s >= 0 ? upper : lower, sides ? c * c : s * s));
    }
    return g;
}
} // namespace

TrafficLights::TrafficLights(QWidget *parent)
    : QWidget(parent)
    , m_tileMenu(this, [this] {
        const qreal c = t::preview_trafficCenter;
        return QPointF(mapTo(window(), QPointF(c + 2 * t::trafficSpacing, c + t::trafficDiameter / 2).toPoint()));
    })
{
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover);
    setFixedSize(sizeHint());
}

QSize TrafficLights::sizeHint() const
{
    return QSize(qCeil(t::preview_trafficCenter + 2 * t::trafficSpacing + t::trafficDiameter), int(t::preview_toolbarHeight));
}

int TrafficLights::lightAt(const QPointF &pos) const
{
    // Cells one light spacing wide that tile without gaps; the close cell runs to the window's left edge and every
    // cell to its top, so the corner closes like on macOS (a disc-only hit test made near misses move the window).
    const qreal cy = t::preview_trafficCenter;
    if (pos.y() > cy + t::trafficSpacing / 2) return -1;
    for (int i = 0; i < 3; ++i) {
        const qreal cx = t::preview_trafficCenter + i * t::trafficSpacing;
        const qreal left = i == 0 ? -1 : cx - t::trafficSpacing / 2;
        if (pos.x() >= left && pos.x() < cx + t::trafficSpacing / 2) return i;
    }
    return -1;
}

bool TrafficLights::event(QEvent *e)
{
    if (e->type() == QEvent::WindowActivate || e->type() == QEvent::WindowDeactivate) update();
    return QWidget::event(e);
}

void TrafficLights::mouseMoveEvent(QMouseEvent *e)
{
    const QRectF group(t::preview_trafficCenter - t::trafficDiameter, 0, 2 * t::trafficSpacing + 2 * t::trafficDiameter, height());
    const bool hover = group.contains(e->position());
    if (hover != m_hover) { m_hover = hover; update(); }
    m_tileMenu.hover(lightAt(e->position()) == 2);
}

void TrafficLights::leaveEvent(QEvent *) { m_hover = false; m_tileMenu.hover(false); update(); }
void TrafficLights::mousePressEvent(QMouseEvent *e)
{
    m_pressed = lightAt(e->position());
    if (m_pressed < 0 && window()->windowHandle()) window()->windowHandle()->startSystemMove();
    if (m_pressed == 2) m_tileMenu.press();
    update();
}
void TrafficLights::mouseReleaseEvent(QMouseEvent *e)
{
    const int hit = lightAt(e->position());
    if (m_pressed == 2 && m_tileMenu.release()) m_pressed = -1;   // the press opened the tile menu, no click
    if (hit >= 0 && hit == m_pressed) {
        if (hit == 0) Q_EMIT closeClicked();
        else if (hit == 1) Q_EMIT minimizeClicked();
        else Q_EMIT zoomClicked();
    }
    m_pressed = -1;
    update();
}

void TrafficLights::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = theme().dark;
    const bool lit = isActiveWindow() || m_hover;
    const qreal r = t::trafficDiameter / 2;
    for (int i = 0; i < 3; ++i) {
        LightColors c = lightColors(lit ? i : 3, dark);
        if (m_pressed == i) for (QColor *col : {&c.top, &c.mid, &c.bottom}) *col = col->darker(115);
        p.save();
        p.translate(t::preview_trafficCenter + i * t::trafficSpacing, t::preview_trafficCenter);
        p.setPen(Qt::NoPen);
        if (c.glow.alpha() > 0) {
            const qreal sigma = t::trafficGlowSigma, outer = r + 3 * sigma;
            const QPointF gc(0, t::trafficGlowY);
            QRadialGradient g(gc, outer);
            for (int k = 0; k <= 16; ++k) {
                const qreal dist = outer * k / 16;
                g.setColorAt(k / 16.0, withAlpha(c.glow, 0.5 * std::erfc((dist - r) / (sigma * M_SQRT2))));
            }
            p.setBrush(g);
            p.drawEllipse(gc, outer, outer);
        }
        const float *stops = dark ? t::trafficGradientDark : t::trafficGradientLight;
        QLinearGradient body(0, -r, 0, r);
        body.setColorAt(0, c.top); body.setColorAt(stops[0], c.top); body.setColorAt(stops[1], c.mid);
        body.setColorAt(stops[2], c.bottom); body.setColorAt(1, c.bottom);
        p.setBrush(body);
        p.drawEllipse(QPointF(0, 0), r, r);
        p.setBrush(Qt::NoBrush);
        if (c.rim.alpha() > 0) {
            const qreal w = t::trafficRimWidth;
            p.setPen(QPen(QBrush(edgeGradient(c.rim, c.rim, true)), w));
            p.drawEllipse(QPointF(0, 0), r - w / 2, r - w / 2);
        }
        if (c.arcTop.alpha() > 0 || c.arcBottom.alpha() > 0) {
            const qreal w = t::trafficArcWidth;
            p.setPen(QPen(QBrush(edgeGradient(c.arcTop, c.arcBottom, false)), w));
            p.drawEllipse(QPointF(0, 0), r - w / 2, r - w / 2);
        }
        if (i == 0 && !m_hover && m_edited) {   // unsaved changes
            const QColor dot = lightColors(0, dark).glyph;
            p.setPen(Qt::NoPen);
            p.setBrush(lit ? dot : withAlpha(dot, 0.6));
            p.drawEllipse(QPointF(0, 0), t::trafficGlyphEditedDot / 2, t::trafficGlyphEditedDot / 2);
        }
        if (m_hover && c.glyph.isValid()) {
            if (i == 0) {
                const qreal g = t::trafficGlyphCrossHalf;
                p.setPen(QPen(c.glyph, t::trafficGlyphCrossStroke, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(-g, -g), QPointF(g, g));
                p.drawLine(QPointF(-g, g), QPointF(g, -g));
            } else if (i == 1) {
                const qreal g = t::trafficGlyphMinusHalf;
                p.setPen(QPen(c.glyph, t::trafficGlyphMinusStroke, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(-g, 0), QPointF(g, 0));
            } else {
                const qreal k = t::trafficGlyphZoomCorner, leg = t::trafficGlyphZoomLeg;
                p.setPen(Qt::NoPen);
                p.setBrush(c.glyph);
                p.drawPolygon(QPolygonF{QPointF(-k, -k), QPointF(-k + leg, -k), QPointF(-k, -k + leg)});
                p.drawPolygon(QPolygonF{QPointF(k, k), QPointF(k - leg, k), QPointF(k, k - leg)});
            }
        }
        p.restore();
    }
}

// ---------------------------------------------------------------- toolbar buttons
ToolbarButton::ToolbarButton(const QString &symbol, Style style, QWidget *parent)
    : QToolButton(parent), m_symbol(symbol), m_style(style)
{
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
    setAttribute(Qt::WA_Hover);
}

QSize ToolbarButton::sizeHint() const
{
    const int chevron = m_chevron ? 12 : 0;
    if (m_style == Markup)
        return QSize((m_width ? m_width : 32) + chevron, 30);
    return QSize((m_width ? m_width : int(t::preview_segmentWidth)) + chevron, int(t::preview_capsuleHeight));
}

void ToolbarButton::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(3, 3, -3, -3);
    QColor bg;
    if (isChecked()) bg = th.capsuleActive;
    else if (isDown()) bg = th.capsuleActive;
    else if (underMouse() && isEnabled()) bg = withAlpha(th.capsuleActive, 0.5);
    if (bg.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        const qreal rad = m_style == Segment ? r.height() / 2 : t::controlRadius;
        p.drawRoundedRect(r, rad, rad);
    }
    const int icon = m_glyph ? m_glyph : int(m_style == Segment ? t::preview_iconSize : t::preview_markupIconSize);
    const QColor glyph = isEnabled() ? th.glyph : th.tertiaryLabel;
    const qreal dpr = devicePixelRatioF();
    const int chevron = m_chevron ? 12 : 0;
    const qreal x = (width() - chevron - icon) / 2.0, y = (height() - icon) / 2.0;
    if (m_tint.isValid()) {
        // colour buttons: the symbol in the chosen colour over a faint outline so white stays visible
        p.drawPixmap(QPointF(x, y), symbolPixmap(m_symbol, th.tertiaryLabel, icon, dpr));
        p.drawPixmap(QPointF(x, y), symbolPixmap(m_symbol, isEnabled() ? m_tint : th.tertiaryLabel, icon, dpr));
    } else {
        p.drawPixmap(QPointF(x, y), symbolPixmap(m_symbol, glyph, icon, dpr));
    }
    if (m_chevron) {
        const int c = 9;
        p.drawPixmap(QPointF(width() - chevron - 2 + (chevron - c) / 2.0 , (height() - c) / 2.0),
                     symbolPixmap(u"chevron.down"_s, glyph, c, dpr));
    }
}

Capsule::Capsule(QWidget *parent, bool dividers) : QWidget(parent), m_dividers(dividers)
{
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
}

void Capsule::add(QWidget *button) { static_cast<QHBoxLayout *>(layout())->addWidget(button); }

void Capsule::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal hw = 0.5;
    const QRectF r = QRectF(rect()).adjusted(hw, hw, -hw, -hw);
    p.setPen(QPen(th.capsuleStroke, 2 * hw > 1 ? 1 : 2 * hw));
    p.setBrush(th.capsule);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    if (!m_dividers) return;
    p.setPen(QPen(th.capsuleDivider, 1));
    const auto *l = layout();
    for (int i = 1; i < l->count(); ++i) {
        const QWidget *w = l->itemAt(i)->widget();
        if (!w || !w->isVisible()) continue;
        const qreal x = w->geometry().left() + 0.5;
        p.drawLine(QPointF(x, height() * 0.3), QPointF(x, height() * 0.7));
    }
}

// ---------------------------------------------------------------- title
TitleBlock::TitleBlock(QWidget *parent) : QWidget(parent), m_anim(new QVariantAnimation(this))
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMouseTracking(true);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_proxy = v.toReal(); update(); });
    m_click.setSingleShot(true);
    connect(&m_click, &QTimer::timeout, this, [this] { Q_EMIT titleClicked(false); });
}

void TitleBlock::setFile(const QString &path, bool saved)
{
    if (path == m_file && saved == m_saved) return;
    m_file = path;
    m_saved = saved;
    m_icon = path.isEmpty() ? QIcon() : saved ? documentIcon(path) : dimmed(documentIcon(path));
    if (path.isEmpty()) hoverTitle(false);
    update();
}

QRectF TitleBlock::titleArea() const
{
    if (m_file.isEmpty()) return {};
    const QFontMetricsF ft(uiFont(t::preview_titleSize, QFont::Bold)), fs(uiFont(t::preview_subtitleSize, QFont::Normal));
    const qreal shift = m_proxy * (t::documentTitle_iconSize + t::documentTitle_iconGap);
    return {0, (height() - ft.height() - (m_subtitle.isEmpty() ? 0 : fs.height())) / 2, std::min(qreal(width()), shift + ft.horizontalAdvance(m_title)), ft.height()};
}

void TitleBlock::hoverTitle(bool on)
{
    if (on == m_hover) return;
    m_hover = on;
    m_anim->stop();
    m_anim->setStartValue(m_proxy);
    m_anim->setEndValue(on ? 1.0 : 0.0);
    m_anim->setDuration(on ? t::trafficHoverInMs : t::trafficHoverOutMs);
    m_anim->start();
}

void TitleBlock::setText(const QString &title, const QString &subtitle)
{
    m_title = title;
    m_subtitle = subtitle;
    update();
}

void TitleBlock::paintEvent(QPaintEvent *)
{
    if (m_title.isEmpty()) return;
    const Theme &th = theme();
    QPainter p(this);
    const QFont title = uiFont(t::preview_titleSize, QFont::Bold);
    const QFont sub = uiFont(t::preview_subtitleSize, QFont::Normal);
    const QFontMetricsF ft(title), fs(sub);
    const qreal block = ft.height() + (m_subtitle.isEmpty() ? 0 : fs.height());
    qreal y = (height() - block) / 2;
    p.setFont(title);
    p.setPen(isActiveWindow() ? th.title : th.secondaryLabel);
    const qreal shift = m_proxy * (t::documentTitle_iconSize + t::documentTitle_iconGap);
    if (m_proxy > 0) {
        const qreal px = t::documentTitle_iconSize;
        p.setOpacity(m_proxy);
        m_icon.paint(&p, QRectF(0, y + (ft.height() - px) / 2, px, px).toRect());
        p.setOpacity(1);
    }
    p.drawText(QRectF(shift, y, width() - shift, ft.height()), Qt::AlignLeft | Qt::AlignVCenter,
               ft.elidedText(m_title, Qt::ElideMiddle, width() - shift));
    if (m_subtitle.isEmpty()) return;
    y += ft.height();
    p.setFont(sub);
    p.setPen(th.secondaryLabel);
    p.drawText(QRectF(0, y, width(), fs.height()), Qt::AlignLeft | Qt::AlignVCenter, fs.elidedText(m_subtitle, Qt::ElideRight, width()));
}

void TitleBlock::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    m_click.stop();
    m_pressed = true;
    m_pressedAt = e->position().toPoint();
    m_onTitle = window()->isActiveWindow() && titleArea().contains(e->position());
    m_onIcon = m_onTitle && m_saved && m_proxy > 0 && e->position().x() < t::documentTitle_iconSize;
}

void TitleBlock::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_pressed) {
        hoverTitle(titleArea().contains(e->position()));
        return;
    }
    if ((e->position().toPoint() - m_pressedAt).manhattanLength() < QGuiApplication::styleHints()->startDragDistance()) return;
    m_pressed = false;
    if (m_onIcon) {
        dragDocument(this, m_file, [this, last = m_file](const QString &path) mutable { Q_EMIT fileMoved(std::exchange(last, path), path); });
        return;
    }
    if (window()->windowHandle()) window()->windowHandle()->startSystemMove();
}

void TitleBlock::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !std::exchange(m_pressed, false) || !m_onTitle) return;
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) Q_EMIT titleClicked(true);
    else if (!e->modifiers()) m_click.start(QGuiApplication::styleHints()->mouseDoubleClickInterval());
}

void TitleBlock::leaveEvent(QEvent *) { hoverTitle(false); }

void TitleBlock::mouseDoubleClickEvent(QMouseEvent *)
{
    m_click.stop();
    m_pressed = false;
    QWidget *w = window();
    w->isMaximized() ? w->showNormal() : w->showMaximized();
}

// ---------------------------------------------------------------- thumbnails
QSize ThumbnailDelegate::thumbnailSize()
{
    const int w = int(t::preview_sidebarWidth - 2 * t::preview_thumbInset - 2 * t::preview_thumbPad);
    return QSize(w, int(t::preview_thumbPitch - 2 * t::preview_thumbPad - t::preview_thumbLabelSize - 18));
}

QSize ThumbnailDelegate::cellSize() { return QSize(int(t::preview_sidebarWidth), int(t::preview_thumbPitch)); }

QSize ThumbnailDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const { return cellSize(); }

void ThumbnailDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Theme &th = theme();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRect cell = option.rect;
    const QPixmap pm = index.data(Qt::UserRole).value<QPixmap>();
    const QSizeF thumb = pm.isNull() ? QSizeF(thumbnailSize()) : QSizeF(pm.size()) / pm.devicePixelRatio();
    const QFont label = uiFont(t::preview_thumbLabelSize, QFont::Normal);
    const qreal labelH = QFontMetricsF(label).height();
    const qreal pad = t::preview_thumbPad;
    const QRectF box(cell.left() + t::preview_thumbInset, cell.top() + pad,
                     cell.width() - 2 * t::preview_thumbInset, pad + thumb.height() + 2 + labelH + pad);
    const bool selected = option.state & QStyle::State_Selected;
    if (selected) {
        p->setPen(Qt::NoPen);
        p->setBrush(th.thumbSelection);
        p->drawRoundedRect(box, t::preview_thumbRadius, t::preview_thumbRadius);
    }
    const QRectF img(box.center().x() - thumb.width() / 2, box.top() + pad, thumb.width(), thumb.height());
    p->setPen(Qt::NoPen);
    p->setBrush(th.thumbShadow);
    p->drawRoundedRect(img.adjusted(-0.5, 0, 0.5, 1.5), 2, 2);
    if (!pm.isNull()) p->drawPixmap(img.topLeft(), pm);
    p->setFont(label);
    p->setPen(selected ? th.thumbSelectionLabel : th.secondaryLabel);
    p->drawText(QRectF(box.left(), img.bottom() + 2, box.width(), labelH), Qt::AlignCenter, QString::number(index.row() + 1));
    p->restore();
}
