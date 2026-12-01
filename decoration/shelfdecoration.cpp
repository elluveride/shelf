#include "shelfdecoration.h"

#include "shelf_tokens.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationButtonGroup>
#include <KDecoration3/DecorationSettings>
#include <KPluginFactory>

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <cmath>

K_PLUGIN_FACTORY_WITH_JSON(ShelfDecorationFactory, "shelfdecoration.json",
                           registerPlugin<Shelf::Decoration>(); registerPlugin<Shelf::Button>();)

namespace Shelf
{
namespace t = shelf::tokens;
using KDecoration3::DecorationButtonType;

static QColor qc(const t::Rgba &c)
{
    return QColor::fromRgbF(c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a);
}

// Hit area per light: a 20 px wide column (the light spacing) spanning the title band, so the three lights
// tile without gaps and hovering anywhere over the group shows all glyphs, as on macOS.
static constexpr float kLightCell = t::trafficSpacing;

// ------------------------------------------------------------------ Decoration
Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
{
}

Decoration::~Decoration() = default;

bool Decoration::isDark() const
{
    // Follow the window's colour scheme (Shelf session switches ShelfLight/ShelfDark with Dark Mode).
    return window()->palette().window().color().lightnessF() < 0.5;
}

bool Decoration::init()
{
    m_lights = new KDecoration3::DecorationButtonGroup(this);
    for (auto type : {DecorationButtonType::Close, DecorationButtonType::Minimize, DecorationButtonType::Maximize}) {
        auto *b = new Button(type, this, m_lights);
        m_lights->addButton(b);
    }
    m_lights->setSpacing(0);

    auto *w = window();
    connect(w, &KDecoration3::DecoratedWindow::activeChanged, this, [this] {
        updateShadow();
        update();
    });
    connect(w, &KDecoration3::DecoratedWindow::captionChanged, this, [this] { update(titleBar()); });
    connect(w, &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateLayout);
    connect(w, &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateShape);
    connect(w, &KDecoration3::DecoratedWindow::paletteChanged, this, [this] {
        updateShape();
        updateShadow();
        update();
    });
    connect(w, &KDecoration3::DecoratedWindow::closeableChanged, this, &Decoration::updateLayout);
    connect(w, &KDecoration3::DecoratedWindow::minimizeableChanged, this, &Decoration::updateLayout);
    connect(w, &KDecoration3::DecoratedWindow::maximizeableChanged, this, &Decoration::updateLayout);

    setBorders(QMarginsF(0, t::titleBandPlain, 0, 0));
    setResizeOnlyBorders(QMarginsF(5, 5, 5, 5)); // invisible grab area outside the window, like macOS
    updateLayout();
    updateShape();
    updateShadow();
    return true;
}

void Decoration::setLightsHovered(bool hovered)
{
    if (m_lightsHovered == hovered)
        return;
    m_lightsHovered = hovered;
    for (auto *b : m_lights->buttons())
        b->update();
}

void Decoration::updateLayout()
{
    const qreal w = window()->width();
    setTitleBar(QRectF(0, 0, w, t::titleBandPlain));
    // First centre at trafficFirstCenterX; cells are kLightCell wide and centred on each light.
    for (auto *b : m_lights->buttons()) {
        b->setGeometry(QRectF(0, 0, kLightCell, t::titleBandPlain));
        // A light is shown greyed (not hidden) when the action is unavailable, matching macOS.
        auto *dw = window();
        const bool enabled = b->type() == DecorationButtonType::Close ? dw->isCloseable()
                           : b->type() == DecorationButtonType::Minimize ? dw->isMinimizeable()
                                                                         : dw->isMaximizeable();
        b->setEnabled(enabled);
    }
    m_lights->setPos(QPointF(t::trafficFirstCenterX - kLightCell / 2, 0));
    update();
}

void Decoration::updateShape()
{
    // One radius for every window (Golden Gate); KWin 6.8 clips client content to it natively.
    const qreal r = t::windowRadius;
    setBorderRadius(KDecoration3::BorderRadius(r, r, r, r));
    const auto sep = isDark() ? t::separator_dark : t::separator_light;
    setBorderOutline(KDecoration3::BorderOutline(t::shadow_active.outline, qc(sep), KDecoration3::BorderRadius(r, r, r, r)));
    setOpaque(false);
}

// Gaussian-ish blur via three box passes on the alpha channel (sigma ~ blur/2, matching CSS box-shadow).
static void blurAlpha(QImage &img, int radius)
{
    if (radius < 1)
        return;
    const int w = img.width(), h = img.height();
    std::vector<float> a(size_t(w) * h), tmp(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[size_t(y) * w + x] = qAlpha(line[x]);
    }
    const int r = std::max(1, int(std::lround(radius / 3.0)));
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
            line[x] = qRgba(0, 0, 0, std::clamp(int(a[size_t(y) * w + x]), 0, 255)); // premultiplied black
    }
}

QImage Decoration::renderShadow(float radius, float offsetY, float blur, float alpha, QMarginsF *padding)
{
    // 9-patch source: an inner box big enough for the corners, plus padding where the shadow spreads.
    const int pad = int(std::ceil(blur + std::abs(offsetY)));
    const int inner = int(2 * radius + 4);
    QImage img(inner + 2 * pad, inner + 2 * pad, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor::fromRgbF(0, 0, 0, alpha));
        p.drawRoundedRect(QRectF(pad, pad + offsetY, inner, inner), radius, radius);
    }
    blurAlpha(img, int(blur / 2));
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

void Decoration::updateShadow()
{
    static QHash<int, std::shared_ptr<KDecoration3::DecorationShadow>> cache;
    const bool active = window()->isActive();
    const int key = active ? 1 : 0;
    auto &shadow = cache[key];
    if (!shadow) {
        const auto &s = active ? t::shadow_active : t::shadow_inactive;
        QMarginsF padding;
        const QImage img = renderShadow(t::windowRadius, s.y, s.blur, s.alpha, &padding);
        shadow = std::make_shared<KDecoration3::DecorationShadow>();
        shadow->setPadding(padding);
        shadow->setInnerShadowRect(QRectF(padding.left() + t::windowRadius, padding.top() + t::windowRadius, 4, 4));
        shadow->setShadow(img);
    }
    setShadow(shadow);
}

void Decoration::paint(QPainter *painter, const QRectF &repaintArea)
{
    Q_UNUSED(repaintArea)
    const bool dark = isDark();
    const bool active = window()->isActive();
    const QRectF band = titleBar();

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(qc(dark ? t::window_background_dark : t::window_background_light));
    // Top corners rounded here; KWin clips everything (incl. bottom corners) to borderRadius anyway.
    QPainterPath path;
    path.addRoundedRect(band.adjusted(0, 0, 0, t::windowRadius), t::windowRadius, t::windowRadius);
    painter->drawPath(path.intersected([&] { QPainterPath p; p.addRect(band); return p; }()));

    // Title: 13 px semibold, centred on the window (not the free space), elided around the lights.
    QFont font = settings()->font();
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    painter->setFont(font);
    painter->setPen(qc(active ? (dark ? t::label_primary_dark : t::label_primary_light)
                              : (dark ? t::label_tertiary_dark : t::label_tertiary_light)));
    const qreal reserved = t::trafficFirstCenterX + 2 * t::trafficSpacing + kLightCell;
    const QRectF textRect = band.adjusted(reserved, 0, -reserved, 0);
    const QString title = painter->fontMetrics().elidedText(window()->caption(), Qt::ElideRight, int(textRect.width()));
    painter->drawText(textRect, Qt::AlignCenter, title);
    painter->restore();

    m_lights->paint(painter, repaintArea);
}

// ------------------------------------------------------------------ Button
Button::Button(DecorationButtonType type, Decoration *decoration, QObject *parent)
    : KDecoration3::DecorationButton(type, decoration, parent)
{
    connect(this, &KDecoration3::DecorationButton::hoveredChanged, decoration, [decoration](bool hovered) {
        decoration->setLightsHovered(hovered);
    });
}

Button::Button(QObject *parent, const QVariantList &args)
    : Button(args.at(0).value<DecorationButtonType>(), args.at(1).value<Decoration *>(), parent)
{
    setGeometry(QRectF(0, 0, kLightCell, t::titleBandPlain));
}

void Button::paint(QPainter *painter, const QRectF &repaintArea)
{
    Q_UNUSED(repaintArea)
    auto *deco = qobject_cast<Decoration *>(decoration());
    if (!deco)
        return;
    const bool dark = deco->isDark();
    const bool active = deco->window()->isActive();
    const bool showColour = (active || deco->lightsHovered()) && isEnabled();

    t::Rgba fill = dark ? t::traffic_inactive_dark : t::traffic_inactive_light;
    if (showColour) {
        fill = type() == DecorationButtonType::Close ? t::traffic_close_light
             : type() == DecorationButtonType::Minimize ? t::traffic_minimize_light
                                                        : t::traffic_zoom_light;
    }
    QColor c = qc(fill);
    if (isPressed())
        c = c.darker(125);

    const QPointF centre = geometry().center();
    const qreal d = t::trafficDiameter;
    const QRectF dot(centre.x() - d / 2, centre.y() - d / 2, d, d);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(QColor::fromRgbF(0, 0, 0, 0.12), 0.5));
    painter->setBrush(c);
    painter->drawEllipse(dot);

    if (deco->lightsHovered() && isEnabled()) {
        // Glyphs: × close, − minimize, two opposing triangles for zoom/fullscreen.
        painter->setPen(QPen(QColor::fromRgbF(0, 0, 0, 0.55), 1.1, Qt::SolidLine, Qt::RoundCap));
        const qreal g = d * 0.27;
        const QPointF o = centre;
        switch (type()) {
        case DecorationButtonType::Close:
            painter->drawLine(o + QPointF(-g, -g), o + QPointF(g, g));
            painter->drawLine(o + QPointF(-g, g), o + QPointF(g, -g));
            break;
        case DecorationButtonType::Minimize:
            painter->drawLine(o + QPointF(-g - 0.5, 0), o + QPointF(g + 0.5, 0));
            break;
        default: {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor::fromRgbF(0, 0, 0, 0.55));
            const qreal s = d * 0.36;
            QPolygonF tl{o + QPointF(-s, -s), o + QPointF(s * 0.35, -s), o + QPointF(-s, s * 0.35)};
            QPolygonF br{o + QPointF(s, s), o + QPointF(-s * 0.35, s), o + QPointF(s, -s * 0.35)};
            painter->drawPolygon(tl);
            painter->drawPolygon(br);
            break;
        }
        }
    }
    painter->restore();
}

} // namespace Shelf

#include "shelfdecoration.moc"
