#include "shelfdecoration.h"

#include "shelf_tokens.h"
#include "uifont.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationButtonGroup>
#include <KDecoration3/DecorationSettings>
#include <KLocalizedString>
#include <KPluginFactory>
#include <QCursor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QMouseEvent>

#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QStyleHints>
#include <QtMath>

#include <algorithm>
#include <array>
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

static QColor withAlpha(QColor c, qreal factor)
{
    c.setAlphaF(std::clamp(c.alphaF() * factor, 0.0, 1.0));
    return c;
}

// A hairline is never thinner than one device pixel (a 0.5 pt line on a 1x screen would only half-cover a pixel).
static qreal hairline(QPainter *painter, qreal pt)
{
    const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
    return std::max(pt, 1.0 / std::max(dpr, 1.0));
}

// Hit area per light: a column one light spacing wide spanning the title band, so the three lights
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

bool Decoration::isEdited() const
{
    return window()->caption().endsWith(u"\u2014 Edited");   // how Shelf's apps mark it in the title; Wayland has no word for it
}

bool Decoration::init()
{
    m_lights = new KDecoration3::DecorationButtonGroup(this);
    for (auto type : {DecorationButtonType::Close, DecorationButtonType::Minimize, DecorationButtonType::Maximize}) {
        auto *b = new Button(type, this, m_lights);
        m_lights->addButton(b);
    }
    m_lights->setSpacing(0);

    m_titleClick.setSingleShot(true);
    connect(&m_titleClick, &QTimer::timeout, this, [this] { titleClicked(false); });

    connect(ShelfKit::UiFont::instance(), &ShelfKit::UiFont::changed, this, [this] { update(titleBar()); });

    auto *w = window();
    connect(w, &KDecoration3::DecoratedWindow::iconChanged, this, [this] { update(titleBar()); });
    connect(w, &KDecoration3::DecoratedWindow::activeChanged, this, [this] {
        updateShadow();
        update();
    });
    connect(w, &KDecoration3::DecoratedWindow::captionChanged, this, [this] { update(titleBar()); });
    connect(w, &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateLayout);
    connect(w, &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateShape);
    connect(w, &KDecoration3::DecoratedWindow::nextScaleChanged, this, &Decoration::updateShape);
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

QFont Decoration::titleFont() const
{
    QFont font;
    font.setFamilies(ShelfKit::UiFont::text(QString::fromLatin1(t::fontFamilyText)));   // Settings > Appearance > Font
    font.setPixelSize(int(t::titleTextSize));
    font.setWeight(QFont::Weight(t::titleTextWeight));
    font.setKerning(true);
    font.setLetterSpacing(QFont::AbsoluteSpacing, ShelfKit::UiFont::tracking(t::titleTextTracking));
    return font;
}

QString Decoration::title(qreal *left, qreal *available) const
{
    // KWin writes "(Not Responding)" behind a hung app's title; macOS leaves the title and turns the cursor
    QString caption = window()->caption();
    const QString hung = u' ' + ki18ndc("kwin", "Application is not responding, appended to window title", "(Not Responding)").toString();
    if (caption.endsWith(hung))
        caption.chop(hung.size());
    *left = t::titleTextX + m_proxy * (t::documentTitle_iconSize + t::documentTitle_iconGap);
    *available = titleBar().width() - *left - t::trafficFirstCenterX;
    return *available > 0 ? QFontMetricsF(titleFont()).elidedText(caption, Qt::ElideRight, *available) : QString();
}

// ---- document titles. An app can't see its frame, and the frame knows no file: the app gives its window the file's icon
// (a picture without a name, unlike the app icon KWin looks up itself) and listens for the clicks.
bool Decoration::isDocument() const { return window()->windowClass().contains(u"org.shelf.textedit") && !window()->icon().isNull() && window()->icon().name().isEmpty(); }

QRectF Decoration::titleArea() const
{
    qreal left = 0, available = 0;
    const QString text = title(&left, &available);
    return available > 0 ? QRectF(t::titleTextX, 0, left - t::titleTextX + QFontMetricsF(titleFont()).horizontalAdvance(text), t::titleBandPlain) : QRectF();
}

void Decoration::hoverTitle(bool on)
{
    if (on == m_titleHovered)
        return;
    m_titleHovered = on;
    tellIcon(on);
    if (!m_proxyAnim) {
        m_proxyAnim = new QVariantAnimation(this);
        m_proxyAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_proxyAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
            m_proxy = v.toReal();
            update(titleBar());
        });
    }
    m_proxyAnim->stop();
    m_proxyAnim->setStartValue(m_proxy);
    m_proxyAnim->setEndValue(on ? 1.0 : 0.0);
    m_proxyAnim->setDuration(on ? t::trafficHoverInMs : t::trafficHoverOutMs);
    m_proxyAnim->start();
}

void Decoration::hoverMoveEvent(QHoverEvent *event)
{
    KDecoration3::Decoration::hoverMoveEvent(event);
    m_overHandle.stop();
    m_origin = QPointF(QCursor::pos()) - event->position();
    hoverTitle(isDocument() && titleArea().contains(event->position()));
}

void Decoration::hoverLeaveEvent(QHoverEvent *event)
{
    KDecoration3::Decoration::hoverLeaveEvent(event);
    const qreal px = t::documentTitle_iconSize;
    const auto onIcon = [this, px] { return QRectF(t::titleTextX, t::titleTextCenterY - px / 2, px, px).adjusted(-1, -1, 1, 1).contains(QCursor::pos() - m_origin); };
    if (!m_titleHovered || !onIcon()) {
        hoverTitle(false);
        return;
    }
    m_overHandle.disconnect();
    connect(&m_overHandle, &QTimer::timeout, this, [this, onIcon] {
        if (onIcon())
            return;
        m_overHandle.stop();
        hoverTitle(false);
    });
    m_overHandle.start(100);
}

// The app lays its handle over the icon, for only the app can start a drag
void Decoration::tellIcon(bool shown)
{
    const qreal px = t::documentTitle_iconSize;
    QDBusMessage m = QDBusMessage::createSignal(QStringLiteral("/ShelfDecoration"), QStringLiteral("org.shelf.Decoration"), QStringLiteral("TitleIcon"));
    m << window()->windowClass() << window()->caption() << double(t::titleTextX) << double(t::titleTextCenterY - px / 2 - t::titleBandPlain) << window()->isActive() << shown;
    QDBusConnection::sessionBus().send(m);
}

void Decoration::mousePressEvent(QMouseEvent *event)
{
    KDecoration3::Decoration::mousePressEvent(event);
    m_titleClick.stop();
    // a click on a window behind only brings it to the front
    m_titlePressed = !event->isAccepted() && event->button() == Qt::LeftButton && window()->isActive() && isDocument() && titleArea().contains(event->position());
    m_pressedAt = event->position();
}

void Decoration::mouseReleaseEvent(QMouseEvent *event)
{
    KDecoration3::Decoration::mouseReleaseEvent(event);
    if (!std::exchange(m_titlePressed, false) || event->button() != Qt::LeftButton
        || (event->position() - m_pressedAt).manhattanLength() >= QGuiApplication::styleHints()->startDragDistance())
        return;
    if (event->modifiers() & (Qt::MetaModifier | Qt::ControlModifier))
        titleClicked(true);
    else if (!event->modifiers())
        m_titleClick.start(QGuiApplication::styleHints()->mouseDoubleClickInterval());
}

void Decoration::titleClicked(bool pathMenu)
{
    QDBusMessage m = QDBusMessage::createSignal(QStringLiteral("/ShelfDecoration"), QStringLiteral("org.shelf.Decoration"), QStringLiteral("TitleClicked"));
    m << window()->windowClass() << window()->caption() << double(t::titleTextX) << pathMenu;
    QDBusConnection::sessionBus().send(m);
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
    // The close cell also takes the strip between the window's left edge and the light, so the corner closes
    // (a click left of the red disc used to fall through to a title-bar move).
    for (auto *b : m_lights->buttons()) {
        const qreal lead = b->type() == DecorationButtonType::Close ? t::trafficFirstCenterX - kLightCell / 2 : 0;
        b->setGeometry(QRectF(0, 0, kLightCell + lead, t::titleBandPlain));
        // A light is shown greyed (not hidden) when the action is unavailable, matching macOS.
        auto *dw = window();
        const bool enabled = b->type() == DecorationButtonType::Close ? dw->isCloseable()
                           : b->type() == DecorationButtonType::Minimize ? dw->isMinimizeable()
                                                                         : dw->isMaximizeable();
        b->setEnabled(enabled);
    }
    m_lights->setPos(QPointF(0, 0));
    update();
}

void Decoration::updateShape()
{
    // One radius for every window (Golden Gate); KWin 6.8 clips client content to it natively.
    const qreal r = t::windowRadius;
    setBorderRadius(KDecoration3::BorderRadius(r, r, r, r));
    // KWin draws the outline outside the window body: the 0.5 pt dark hairline (black 0.22 light / 0.93 dark).
    // Never thinner than one device pixel: KWin snaps the outline to the pixel grid, and a 0.5 px ring at scale 1
    // vanishes on the right and bottom edges.
    const auto outline = isDark() ? t::windowOutline_dark : t::windowOutline_light;
    const qreal scale = std::max(window()->nextScale(), 1.0);
    const qreal thickness = std::max(qreal(t::windowOutlineOuter), 1.0 / scale);
    setBorderOutline(KDecoration3::BorderOutline(thickness, qc(outline), KDecoration3::BorderRadius(r, r, r, r)));
    setOpaque(false);
}

// Box sizes whose 3 successive passes approximate a Gaussian of standard deviation sigma
// (variance of a width-w box = (w^2 - 1) / 12; mixing two odd widths hits sigma exactly).
static std::array<int, 3> boxRadiiForSigma(float sigma)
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
static void blurAlpha(QImage &img, float sigma)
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
static int shadowCore(float radius, float offsetY, float sigma)
{
    return int(std::ceil(radius + 3 * sigma + std::abs(offsetY)));
}

QImage Decoration::renderShadow(float radius, float offsetY, float sigma, float alpha, QMarginsF *padding)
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

void Decoration::updateShadow()
{
    // Cached per (active, dark): dark mode has its own, heavier alpha.
    static QHash<int, std::shared_ptr<KDecoration3::DecorationShadow>> cache;
    const bool active = window()->isActive();
    const bool dark = isDark();
    const int key = (active ? 1 : 0) | (dark ? 2 : 0);
    auto &shadow = cache[key];
    if (!shadow) {
        const auto &s = active ? t::shadow_active : t::shadow_inactive;
        QMarginsF padding;
        const QImage img = renderShadow(t::windowRadius, s.y, s.sigma, dark ? s.alphaDark : s.alphaLight, &padding);
        shadow = std::make_shared<KDecoration3::DecorationShadow>();
        shadow->setPadding(padding);
        const int core = shadowCore(t::windowRadius, s.y, s.sigma);
        shadow->setInnerShadowRect(QRectF(padding.left() + core, padding.top() + core, 4, 4));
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
    const qreal r = t::windowRadius;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(qc(dark ? t::titlebar_dark : t::titlebar_light));
    // Top corners rounded here; KWin clips everything (incl. bottom corners) to borderRadius anyway.
    QPainterPath bandClip;
    bandClip.addRect(band);
    QPainterPath path;
    path.addRoundedRect(band.adjusted(0, 0, 0, r), r, r);
    painter->drawPath(path.intersected(bandClip));

    // Dark mode: 1 pt inner white highlight along the window edge (the part inside the title band).
    const QColor highlight = qc(dark ? t::windowHighlight_dark : t::windowHighlight_light);
    if (highlight.alpha() > 0) {
        const qreal hw = hairline(painter, t::windowOutlineInnerHighlight);
        painter->save();
        painter->setClipRect(band);
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(highlight, hw));
        painter->drawRoundedRect(band.adjusted(hw / 2, hw / 2, -hw / 2, r), r - hw / 2, r - hw / 2);
        painter->restore();
    }

    // Hard title-bar divider: a hairline at the bottom of the band, edge to edge.
    const qreal dw = hairline(painter, t::windowOutlineDivider);
    painter->fillRect(QRectF(band.left(), band.bottom() - dw, band.width(), dw), qc(dark ? t::separator_dark : t::separator_light));

    // Title: SF Pro Text Bold 13, left-aligned at titleTextX, cap height centred on the lights' line.
    painter->setFont(titleFont());
    painter->setPen(qc(active ? (dark ? t::titleText_active_dark : t::titleText_active_light)
                              : (dark ? t::titleText_inactive_dark : t::titleText_inactive_light)));
    const QFontMetricsF fm(painter->font());
    qreal left = 0, available = 0;
    const QString text = title(&left, &available);
    if (available > 0) {
        if (m_proxy > 0) {
            const qreal px = t::documentTitle_iconSize;
            painter->setOpacity(m_proxy);
            window()->icon().paint(painter, QRectF(t::titleTextX, t::titleTextCenterY - px / 2, px, px).toRect());
            painter->setOpacity(1);
        }
        painter->drawText(QPointF(left, t::titleTextCenterY + fm.capHeight() / 2), text);
    }
    painter->restore();

    m_lights->paint(painter, repaintArea);
}

// ------------------------------------------------------------------ Button
Button::Button(DecorationButtonType type, Decoration *decoration, QObject *parent)
    : KDecoration3::DecorationButton(type, decoration, parent)
{
    if (type == DecorationButtonType::Maximize) {
        // macOS green light (IDEA.md 5.3): click = full screen in its own Space (the Mission Control effect's
        // "Shelf Toggle Full Screen" makes the Space), Option-click = zoom; middle/right keep KWin's
        // vertical/horizontal maximize.
        disconnect(this, &KDecoration3::DecorationButton::clicked, decoration, &KDecoration3::Decoration::requestToggleMaximization);
        connect(this, &KDecoration3::DecorationButton::clicked, decoration, [this, decoration](Qt::MouseButton b) {
            if (m_menuHeld)   // the press opened the tile menu
                return;
            if (b != Qt::LeftButton || m_optionPress) {
                decoration->requestToggleMaximization(b);
                return;
            }
            QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"),
                                                            QStringLiteral("org.kde.kglobalaccel.Component"), QStringLiteral("invokeShortcut"));
            m << QStringLiteral("Shelf Toggle Full Screen");
            QDBusConnection::sessionBus().asyncCall(m);
        }, Qt::QueuedConnection);
        // resting on the light or holding it: the tile menu, below the light
        m_tileMenu = std::make_unique<TileMenuButton>(this, [this] {
            return QPointF(geometry().right() - kLightCell / 2, geometry().top() + t::trafficCenterY + t::trafficDiameter / 2);
        });
        connect(this, &KDecoration3::DecorationButton::hoveredChanged, this, [this](bool hovered) {
            if (isEnabled() || !hovered)
                m_tileMenu->hover(hovered);
        });
    }
    m_scaleAnim = new QVariantAnimation(this);
    m_scaleAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_scaleAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_scale = v.toReal();
        update();
    });
    connect(this, &KDecoration3::DecorationButton::hoveredChanged, decoration, [decoration](bool hovered) {
        decoration->setLightsHovered(hovered);
    });
    connect(this, &KDecoration3::DecorationButton::hoveredChanged, this, [this](bool hovered) {
        m_scaleAnim->stop();
        m_scaleAnim->setStartValue(m_scale);
        m_scaleAnim->setEndValue(hovered && isEnabled() ? qreal(t::trafficHoverScale) : 1.0);
        m_scaleAnim->setDuration(hovered ? t::trafficHoverInMs : t::trafficHoverOutMs);
        m_scaleAnim->start();
    });
}

void Button::mousePressEvent(QMouseEvent *event)
{
    m_optionPress = event->modifiers() & Qt::AltModifier;
    m_menuHeld = false;
    if (m_tileMenu && isEnabled() && event->button() == Qt::LeftButton)
        m_tileMenu->press();
    KDecoration3::DecorationButton::mousePressEvent(event);
}

void Button::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_tileMenu && event->button() == Qt::LeftButton)
        m_menuHeld = m_tileMenu->release();
    KDecoration3::DecorationButton::mouseReleaseEvent(event);
}

Button::Button(QObject *parent, const QVariantList &args)
    : Button(args.at(0).value<DecorationButtonType>(), args.at(1).value<Decoration *>(), parent)
{
    setGeometry(QRectF(0, 0, kLightCell, t::titleBandPlain));
}

namespace
{
struct LightColors {
    QColor top, mid, bottom, rim, arcTop, arcBottom, glow;
};

#define SHELF_LIGHT(name, m)                                                                                           \
    LightColors{qc(t::trafficGlass_##name##_top_##m), qc(t::trafficGlass_##name##_mid_##m),                         \
                qc(t::trafficGlass_##name##_bottom_##m), qc(t::trafficGlass_##name##_rim_##m),                      \
                qc(t::trafficGlass_##name##_arcTop_##m), qc(t::trafficGlass_##name##_arcBottom_##m),                \
                qc(t::trafficGlass_##name##_glow_##m)}

enum class LightKind { Close, Minimize, Zoom, Inactive, Disabled };

LightColors lightColors(LightKind k, bool dark)
{
    switch (k) {
    case LightKind::Close:
        return dark ? SHELF_LIGHT(close, dark) : SHELF_LIGHT(close, light);
    case LightKind::Minimize:
        return dark ? SHELF_LIGHT(minimize, dark) : SHELF_LIGHT(minimize, light);
    case LightKind::Zoom:
        return dark ? SHELF_LIGHT(zoom, dark) : SHELF_LIGHT(zoom, light);
    case LightKind::Inactive:
        return dark ? SHELF_LIGHT(inactive, dark) : SHELF_LIGHT(inactive, light);
    case LightKind::Disabled:
        return dark ? SHELF_LIGHT(disabled, dark) : SHELF_LIGHT(disabled, light);
    }
    return {};
}
#undef SHELF_LIGHT

// Conical gradient for an edge stroke whose alpha follows cos^2 (side rim) or sin^2 (top/bottom arcs) of the angle.
// QConicalGradient runs counter-clockwise on screen from 3 o'clock, so fraction 0.25 is the top of the disc.
QConicalGradient edgeGradient(const QColor &upper, const QColor &lower, bool sides)
{
    QConicalGradient g(QPointF(0, 0), 0);
    constexpr int steps = 48;
    for (int i = 0; i <= steps; ++i) {
        const qreal f = qreal(i) / steps;
        const qreal theta = f * 2 * M_PI;
        const qreal s = std::sin(theta), c = std::cos(theta);
        const qreal weight = sides ? c * c : s * s;
        g.setColorAt(f, withAlpha(s >= 0 ? upper : lower, weight));
    }
    return g;
}
} // namespace

void Button::paint(QPainter *painter, const QRectF &repaintArea)
{
    Q_UNUSED(repaintArea)
    auto *deco = qobject_cast<Decoration *>(decoration());
    if (!deco)
        return;
    const bool dark = deco->isDark();
    const bool active = deco->window()->isActive();
    const bool hovered = deco->lightsHovered();
    const bool showColour = (active || hovered) && isEnabled();

    const LightKind hue = type() == DecorationButtonType::Close ? LightKind::Close
                        : type() == DecorationButtonType::Minimize ? LightKind::Minimize
                                                                   : LightKind::Zoom;
    const LightKind kind = showColour ? hue : (active && !isEnabled()) ? LightKind::Disabled : LightKind::Inactive;
    LightColors c = lightColors(kind, dark);
    if (isPressed()) {
        for (QColor *col : {&c.top, &c.mid, &c.bottom})
            *col = col->darker(115);
    }

    const qreal d = t::trafficDiameter;
    const qreal r = d / 2;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    // the light sits in the centre of the last kLightCell of its cell (the close cell is wider on the left)
    painter->translate(geometry().right() - kLightCell / 2, geometry().top() + t::trafficCenterY);
    painter->scale(m_scale, m_scale);
    painter->setPen(Qt::NoPen);

    // Light mode: soft glow in the light's own hue, offset downward (a blurred disc).
    if (c.glow.alpha() > 0) {
        const qreal sigma = t::trafficGlowSigma;
        const qreal outer = r + 3 * sigma;
        const QPointF gc(0, t::trafficGlowY);
        QRadialGradient g(gc, outer);
        constexpr int steps = 16;
        for (int i = 0; i <= steps; ++i) {
            const qreal dist = outer * i / steps;
            const qreal a = 0.5 * std::erfc((dist - r) / (sigma * M_SQRT2));
            g.setColorAt(qreal(i) / steps, withAlpha(c.glow, a));
        }
        painter->setBrush(g);
        painter->drawEllipse(gc, outer, outer);
    }

    // Body: vertical gradient, top flat, ramp through mid into a lighter bottom.
    const float *stops = dark ? t::trafficGradientDark : t::trafficGradientLight;
    QLinearGradient body(0, -r, 0, r);
    body.setColorAt(0, c.top);
    body.setColorAt(stops[0], c.top);
    body.setColorAt(stops[1], c.mid);
    body.setColorAt(stops[2], c.bottom);
    body.setColorAt(1, c.bottom);
    painter->setBrush(body);
    painter->drawEllipse(QPointF(0, 0), r, r);

    painter->setBrush(Qt::NoBrush);
    // Light mode: dark saturated rim that only shows at the sides.
    if (c.rim.alpha() > 0) {
        const qreal w = t::trafficRimWidth;
        painter->setPen(QPen(QBrush(edgeGradient(c.rim, c.rim, true)), w));
        painter->drawEllipse(QPointF(0, 0), r - w / 2, r - w / 2);
    }
    // Dark mode: bright specular arcs at the top and bottom.
    if (c.arcTop.alpha() > 0 || c.arcBottom.alpha() > 0) {
        const qreal w = t::trafficArcWidth;
        painter->setPen(QPen(QBrush(edgeGradient(c.arcTop, c.arcBottom, false)), w));
        painter->drawEllipse(QPointF(0, 0), r - w / 2, r - w / 2);
    }

    if (hue == LightKind::Close && !hovered && isEnabled() && deco->isEdited()) {
        const QColor dot = qc(dark ? t::trafficGlass_close_glyph_dark : t::trafficGlass_close_glyph_light);
        painter->setPen(Qt::NoPen);
        painter->setBrush(active ? dot : withAlpha(dot, 0.6));
        painter->drawEllipse(QPointF(0, 0), t::trafficGlyphEditedDot / 2, t::trafficGlyphEditedDot / 2);
    }
    if (hovered && isEnabled()) {
        const QColor glyph = qc(hue == LightKind::Close ? (dark ? t::trafficGlass_close_glyph_dark : t::trafficGlass_close_glyph_light)
                                : hue == LightKind::Minimize ? (dark ? t::trafficGlass_minimize_glyph_dark : t::trafficGlass_minimize_glyph_light)
                                                             : (dark ? t::trafficGlass_zoom_glyph_dark : t::trafficGlass_zoom_glyph_light));
        switch (hue) {
        case LightKind::Close: {
            const qreal g = t::trafficGlyphCrossHalf;
            painter->setPen(QPen(glyph, t::trafficGlyphCrossStroke, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(QPointF(-g, -g), QPointF(g, g));
            painter->drawLine(QPointF(-g, g), QPointF(g, -g));
            break;
        }
        case LightKind::Minimize: {
            const qreal g = t::trafficGlyphMinusHalf;
            painter->setPen(QPen(glyph, t::trafficGlyphMinusStroke, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(QPointF(-g, 0), QPointF(g, 0));
            break;
        }
        default: {
            // Two filled right triangles with square corners at (-k, -k) and (k, k), legs along the axes.
            const qreal k = t::trafficGlyphZoomCorner, leg = t::trafficGlyphZoomLeg;
            painter->setPen(Qt::NoPen);
            painter->setBrush(glyph);
            painter->drawPolygon(QPolygonF{QPointF(-k, -k), QPointF(-k + leg, -k), QPointF(-k, -k + leg)});
            painter->drawPolygon(QPolygonF{QPointF(k, k), QPointF(k - leg, k), QPointF(k, k - leg)});
            break;
        }
        }
    }
    painter->restore();
}

} // namespace Shelf

#include "shelfdecoration.moc"
