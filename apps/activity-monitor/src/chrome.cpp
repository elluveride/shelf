#include "chrome.h"

#include "theme.h"

#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWindow>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace am {

namespace t = shelf::tokens;

namespace {

QColor withAlpha(QColor c, qreal factor)
{
    c.setAlphaF(std::clamp(c.alphaF() * factor, 0.0, 1.0));
    return c;
}

// ---------------------------------------------------------------- traffic light colours (as shelf-decoration)
struct LightColors {
    QColor top, mid, bottom, rim, arcTop, arcBottom, glow;
};

#define AM_LIGHT(name, mode)                                                                                           \
    LightColors{qc(t::trafficGlass_##name##_top_##mode), qc(t::trafficGlass_##name##_mid_##mode),                    \
                qc(t::trafficGlass_##name##_bottom_##mode), qc(t::trafficGlass_##name##_rim_##mode),                 \
                qc(t::trafficGlass_##name##_arcTop_##mode), qc(t::trafficGlass_##name##_arcBottom_##mode),           \
                qc(t::trafficGlass_##name##_glow_##mode)}

enum class LightKind { Close, Minimize, Zoom, Inactive };

LightColors lightColors(LightKind k, bool dark)
{
    switch (k) {
    case LightKind::Close: return dark ? AM_LIGHT(close, dark) : AM_LIGHT(close, light);
    case LightKind::Minimize: return dark ? AM_LIGHT(minimize, dark) : AM_LIGHT(minimize, light);
    case LightKind::Zoom: return dark ? AM_LIGHT(zoom, dark) : AM_LIGHT(zoom, light);
    case LightKind::Inactive: return dark ? AM_LIGHT(inactive, dark) : AM_LIGHT(inactive, light);
    }
    return {};
}
#undef AM_LIGHT

QColor glyphColor(LightKind k, bool dark)
{
    switch (k) {
    case LightKind::Close: return qc(dark ? t::trafficGlass_close_glyph_dark : t::trafficGlass_close_glyph_light);
    case LightKind::Minimize: return qc(dark ? t::trafficGlass_minimize_glyph_dark : t::trafficGlass_minimize_glyph_light);
    default: return qc(dark ? t::trafficGlass_zoom_glyph_dark : t::trafficGlass_zoom_glyph_light);
    }
}

// Edge stroke whose alpha follows cos^2 (side rim) or sin^2 (top/bottom arcs) of the angle around the disc.
QConicalGradient edgeGradient(const QColor &upper, const QColor &lower, bool sides)
{
    QConicalGradient g(QPointF(0, 0), 0);
    constexpr int steps = 48;
    for (int i = 0; i <= steps; ++i) {
        const qreal f = qreal(i) / steps;
        const qreal theta = f * 2 * M_PI;
        const qreal s = std::sin(theta), c = std::cos(theta);
        g.setColorAt(f, withAlpha(s >= 0 ? upper : lower, sides ? c * c : s * s));
    }
    return g;
}

void paintLight(QPainter &p, LightKind hue, bool colour, bool glyph, bool pressed, bool dark)
{
    LightColors c = lightColors(colour ? hue : LightKind::Inactive, dark);
    if (pressed)
        for (QColor *col : {&c.top, &c.mid, &c.bottom})
            *col = col->darker(115);
    const qreal r = t::trafficDiameter / 2;
    p.setPen(Qt::NoPen);
    if (c.glow.alpha() > 0) {   // light mode: soft glow in the light's own hue, offset downward
        const qreal sigma = t::trafficGlowSigma, outer = r + 3 * sigma;
        const QPointF gc(0, t::trafficGlowY);
        QRadialGradient g(gc, outer);
        for (int i = 0; i <= 16; ++i) {
            const qreal dist = outer * i / 16;
            g.setColorAt(i / 16.0, withAlpha(c.glow, 0.5 * std::erfc((dist - r) / (sigma * M_SQRT2))));
        }
        p.setBrush(g);
        p.drawEllipse(gc, outer, outer);
    }
    const float *stops = dark ? t::trafficGradientDark : t::trafficGradientLight;
    QLinearGradient body(0, -r, 0, r);
    body.setColorAt(0, c.top);
    body.setColorAt(stops[0], c.top);
    body.setColorAt(stops[1], c.mid);
    body.setColorAt(stops[2], c.bottom);
    body.setColorAt(1, c.bottom);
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
    if (!glyph)
        return;
    const QColor ink = glyphColor(hue, dark);
    if (hue == LightKind::Close) {
        const qreal g = t::trafficGlyphCrossHalf;
        p.setPen(QPen(ink, t::trafficGlyphCrossStroke, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(-g, -g), QPointF(g, g));
        p.drawLine(QPointF(-g, g), QPointF(g, -g));
    } else if (hue == LightKind::Minimize) {
        const qreal g = t::trafficGlyphMinusHalf;
        p.setPen(QPen(ink, t::trafficGlyphMinusStroke, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(-g, 0), QPointF(g, 0));
    } else {
        const qreal k = t::trafficGlyphZoomCorner, leg = t::trafficGlyphZoomLeg;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawPolygon(QPolygonF{QPointF(-k, -k), QPointF(-k + leg, -k), QPointF(-k, -k + leg)});
        p.drawPolygon(QPolygonF{QPointF(k, k), QPointF(k - leg, k), QPointF(k, k - leg)});
    }
}

} // namespace

// In front: a pale body whose edge is darker at the round ends than along the top and bottom, as glass is. Behind: flat grey.
void paintCapsule(QPainter &p, const QRectF &r, bool front)
{
    const Colors &c = Theme::instance()->colors();
    const qreal h = 1.0 / std::max<qreal>(1.0, p.device()->devicePixelRatioF());   // hairline
    const QRectF box = r.adjusted(h / 2, h / 2, -h / 2, -h / 2);
    const qreal round = box.height() / 2;
    QLinearGradient edge(box.topLeft(), box.topRight());
    const qreal bend = std::min(0.5, round * 0.55 / std::max<qreal>(1, box.width()));
    edge.setColorAt(0, c.capsuleEdge);
    edge.setColorAt(bend, c.capsuleStroke);
    edge.setColorAt(1 - bend, c.capsuleStroke);
    edge.setColorAt(1, c.capsuleEdge);
    p.setPen(front ? QPen(QBrush(edge), h) : QPen(Qt::NoPen));
    p.setBrush(front ? c.capsule : c.capsuleInactive);
    p.drawRoundedRect(front ? box : r, round, round);
}

// ---------------------------------------------------------------- TrafficLights
TrafficLights::TrafficLights(QWidget *parent)
    : QWidget(parent)
    , m_tileMenu(this, [this] { return QPointF(mapTo(window(), centre(2).toPoint())) + QPointF(0, t::trafficDiameter / 2); })
{
    setAttribute(Qt::WA_Hover);
    setMouseTracking(true);
    setFixedSize(sizeHint());
}

QSize TrafficLights::sizeHint() const
{
    // lights sit in the toolbar band: centred vertically, first centre as far in as it is down
    const qreal c = t::titleBandToolbar / 2;
    return QSize(int(std::ceil(c + 2 * t::trafficSpacing + t::trafficSpacing / 2)), int(t::titleBandToolbar));
}

QPointF TrafficLights::centre(int light) const
{
    const qreal c = t::titleBandToolbar / 2;
    return QPointF(c + light * t::trafficSpacing, c);
}

int TrafficLights::lightAt(const QPointF &pos) const
{
    // tiled cells; the close cell runs to the window's left edge and all cells to the top (the corner closes, macOS)
    if (pos.y() > centre(0).y() + t::trafficSpacing / 2)
        return -1;
    for (int i = 0; i < 3; ++i) {
        const qreal left = i == 0 ? -1 : centre(i).x() - t::trafficSpacing / 2;
        if (pos.x() >= left && pos.x() < centre(i).x() + t::trafficSpacing / 2)
            return i;
    }
    return -1;
}

void TrafficLights::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Theme::instance()->dark();
    const bool active = window()->isActiveWindow();
    const LightKind hues[3] = {LightKind::Close, LightKind::Minimize, LightKind::Zoom};
    const int hovered = m_hover && m_pressed < 0 ? lightAt(mapFromGlobal(QCursor::pos())) : -1;
    for (int i = 0; i < 3; ++i) {
        p.save();
        p.translate(centre(i));
        if (i == hovered)
            p.scale(t::trafficHoverScale, t::trafficHoverScale);
        paintLight(p, hues[i], active || m_hover, m_hover, m_pressed == i, dark);
        p.restore();
    }
}

void TrafficLights::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}

void TrafficLights::mouseMoveEvent(QMouseEvent *e)
{
    m_tileMenu.hover(lightAt(e->position()) == 2);
    update();
}

void TrafficLights::leaveEvent(QEvent *)
{
    m_hover = false;
    m_tileMenu.hover(false);
    update();
}

void TrafficLights::mousePressEvent(QMouseEvent *e)
{
    m_pressed = lightAt(e->position());
    if (m_pressed == 2)
        m_tileMenu.press();
    update();
}

void TrafficLights::mouseReleaseEvent(QMouseEvent *e)
{
    const int light = lightAt(e->position());
    const int pressed = std::exchange(m_pressed, -1);
    update();
    if (pressed == 2 && m_tileMenu.release())   // the press opened the tile menu
        return;
    if (light < 0 || light != pressed)
        return;
    QWidget *w = window();
    if (light == 0)
        w->close();
    else if (light == 1)
        w->showMinimized();
    else
        w->isMaximized() ? w->showNormal() : w->showMaximized();
}

// ---------------------------------------------------------------- GlyphButton
GlyphButton::GlyphButton(Glyph glyph, const QString &tip, QWidget *parent)
    : QAbstractButton(parent)
    , m_glyph(glyph)
{
    setToolTip(tip);
    setAccessibleName(tip);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
}

QSize GlyphButton::sizeHint() const
{
    const qreal w = m_glyph == More ? m::menuButtonWidth : m::actionGroupWidth / 2;
    return QSize(qRound(w), qRound(m::capsuleHeight));
}

void GlyphButton::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal d = m::glyphSize, stroke = m::glyphStroke;
    const bool front = window()->isActiveWindow();
    QColor ink = !isEnabled() ? c.glyphDisabled : front ? c.glyph : c.textInactive;
    if (isDown())
        ink = c.secondaryLabel;
    // stop and info stand a little closer to each other than the middles of their halves
    const qreal off = (m::actionGroupWidth / 2 - m::actionGlyphSpread) / 2;
    const QPointF centre(m_glyph == More ? m::menuGlyphX : width() / 2.0 + (m_glyph == Stop ? off : -off), height() / 2.0);
    p.setPen(QPen(ink, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const qreal r = d / 2 - stroke / 2;
    if (m_glyph == Stop) {   // an octagon, standing on a side
        const qreal k = r * std::tan(M_PI / 8);
        p.drawPolygon(QPolygonF{centre + QPointF(-k, -r), centre + QPointF(k, -r), centre + QPointF(r, -k), centre + QPointF(r, k),
                                centre + QPointF(k, r), centre + QPointF(-k, r), centre + QPointF(-r, k), centre + QPointF(-r, -k)});
    } else {
        p.drawEllipse(centre, r, r);
    }
    switch (m_glyph) {
    case Stop: {
        const qreal k = d * 0.17;
        p.drawLine(centre + QPointF(-k, -k), centre + QPointF(k, k));
        p.drawLine(centre + QPointF(-k, k), centre + QPointF(k, -k));
        break;
    }
    case Info: {   // the letter has feet
        p.drawPolyline(QPolygonF{centre + QPointF(-1.6, -1), centre + QPointF(0.3, -1), centre + QPointF(0.3, 3.9)});
        p.drawLine(centre + QPointF(-1.9, 3.9), centre + QPointF(2.3, 3.9));
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(centre + QPointF(0, -d * 0.23), stroke * 0.75, stroke * 0.75);
        break;
    }
    case More: {
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        for (int i = -1; i <= 1; ++i)
            p.drawEllipse(centre + QPointF(i * d * 0.22, 0), d * 0.072, d * 0.072);
        const QPointF ch(m::menuChevronX, centre.y() + 0.3);
        p.setPen(QPen(ink, stroke * 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(QPolygonF{ch + QPointF(-3, -1.4), ch + QPointF(0, 1.5), ch + QPointF(3, -1.4)});
        break;
    }
    }
}

// ---------------------------------------------------------------- CapsuleGroup
CapsuleGroup::CapsuleGroup(QWidget *parent)
    : QWidget(parent)
{
}

void CapsuleGroup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    paintCapsule(p, rect(), window()->isActiveWindow());
}

// ---------------------------------------------------------------- SegmentedControl
SegmentedControl::SegmentedControl(const QStringList &labels, QWidget *parent)
    : QWidget(parent)
    , m_labels(labels)
{
    setFocusPolicy(Qt::TabFocus);
    setAccessibleName(QStringLiteral("View"));
}

QSize SegmentedControl::sizeHint() const
{
    return QSize(qRound(m::segmentWidth), qRound(m::capsuleHeight));
}

void SegmentedControl::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_labels.size() || index == m_current)
        return;
    m_current = index;
    update();
    Q_EMIT currentChanged(index);
}

QRectF SegmentedControl::segmentRect(int index) const
{
    // the selected pill hugs the capsule's ends with an even inset; label centres are evenly spaced between
    const qreal inset = (height() - m::segmentPillHeight) / 2;
    const qreal share = (width() - 2 * inset) / std::max<qsizetype>(1, m_labels.size());
    const qreal pill = m_even ? share : std::min<qreal>(m::segmentPillWidth, share);
    const qreal first = inset + pill / 2;
    const qreal step = m_labels.size() > 1 ? (width() - 2 * first) / (m_labels.size() - 1) : 0;
    return QRectF(inset + index * step, inset, pill, m::segmentPillHeight);
}

void SegmentedControl::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    const bool front = window()->isActiveWindow();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    paintCapsule(p, rect(), front);
    const QRectF pill = segmentRect(m_current);
    p.setPen(hasFocus() ? QPen(c.accent, 2) : QPen(Qt::NoPen));   // Tab came here
    p.setBrush(front ? c.segmentSelected : c.segmentInactive);
    p.drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
    QFont font = Theme::instance()->font(m::segmentTextSize, QFont::Medium);
    font.setLetterSpacing(QFont::AbsoluteSpacing, m::segmentTracking);
    p.setFont(font);
    p.setPen(front ? c.glyph : c.textInactive);
    const QFontMetricsF fm(font);
    for (int i = 0; i < m_labels.size(); ++i) {
        const QRectF r = segmentRect(i);
        p.drawText(QPointF(r.center().x() - fm.horizontalAdvance(m_labels[i]) / 2, r.center().y() + fm.capHeight() / 2 + 0.5), m_labels[i]);
    }
}

void SegmentedControl::mousePressEvent(QMouseEvent *e)
{
    int best = 0;
    qreal bestDist = 1e9;
    for (int i = 0; i < m_labels.size(); ++i) {
        const qreal d = std::abs(segmentRect(i).center().x() - e->position().x());
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    setCurrentIndex(best);
}

void SegmentedControl::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Left)
        setCurrentIndex(m_current - 1);
    else if (e->key() == Qt::Key_Right)
        setCurrentIndex(m_current + 1);
    else
        QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- SearchField
SearchField::SearchField(QWidget *parent)
    : QLineEdit(parent)
{
    setFrame(false);
    setPlaceholderText(QStringLiteral("Search"));
    setAccessibleName(QStringLiteral("Search"));
    setClearButtonEnabled(true);
    setAttribute(Qt::WA_MacShowFocusRect, false);
    setTextMargins(qRound(m::searchTextX) - 2, 0, 6, 0);   // QLineEdit keeps 2 px of its own
    applyTheme();
}

void SearchField::applyTheme()
{
    QPalette pal = Theme::instance()->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::PlaceholderText, flatten(Theme::instance()->colors().searchText, Theme::instance()->colors().toolbar));
    setPalette(pal);
    setFont(Theme::instance()->font(m::segmentTextSize));
}

void SearchField::paintEvent(QPaintEvent *e)
{
    {
        const Colors &c = Theme::instance()->colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        paintCapsule(p, rect(), window()->isActiveWindow());
        // magnifying glass
        const qreal size = m::searchGlyphSize, r = size * 0.4;
        const QPointF lens(m::searchGlyphX + r, height() / 2.0 - size / 2 + r);
        p.setPen(QPen(c.searchText, m::glyphStroke, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        const qreal ring = r - m::glyphStroke / 2;
        p.drawEllipse(lens, ring, ring);
        p.drawLine(lens + QPointF(ring, ring) * M_SQRT1_2, QPointF(m::searchGlyphX, height() / 2.0 - size / 2) + QPointF(size, size) * 0.955);
    }
    QLineEdit::paintEvent(e);
}

// ---------------------------------------------------------------- PillButton
PillButton::PillButton(const QString &text, bool isDefault, QWidget *parent)
    : QAbstractButton(parent)
    , m_default(isDefault)
{
    setText(text);
    setFocusPolicy(Qt::StrongFocus);
    setFont(Theme::instance()->font(m::segmentTextSize, isDefault ? QFont::DemiBold : QFont::Normal));
}

QSize PillButton::sizeHint() const
{
    return QSize(fontMetrics().horizontalAdvance(text()) + 32, qRound(m::segmentPillHeight));
}

void PillButton::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool lit = m_default && isActiveWindow();   // the default button of a window behind others is an ordinary one
    QColor fill = lit ? c.accent : c.segmentSelected;
    if (isDown())
        fill = fill.darker(115);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setPen(lit ? c.onAccent : c.label);
    p.drawText(rect(), Qt::AlignCenter, text());
}

} // namespace am
