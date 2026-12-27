#include "choicepopover.h"
#include "shelf_tokens.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>

#include <cmath>

using namespace Qt::StringLiterals;
namespace t = shelf::tokens;

static QColor qc(const t::Rgba &c) { return QColor(c.r, c.g, c.b, qRound(c.a * 255)); }

namespace {
// What a screen reader finds in it: a menu with its choices
class ChoiceAccess : public QAccessibleInterface
{
public:
    ChoiceAccess(ChoicePopover *w, int i) : m_w(w), m_i(i) {}
    bool isValid() const override { return m_w; }
    QObject *object() const override { return nullptr; }
    QWindow *window() const override { return m_w; }
    QAccessibleInterface *parent() const override { return m_w ? m_w->accessibleRoot() : nullptr; }
    QAccessibleInterface *child(int) const override { return nullptr; }
    QAccessibleInterface *childAt(int, int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text k) const override { return m_w && k == QAccessible::Name ? m_w->text(m_i) : QString(); }
    void setText(QAccessible::Text, const QString &) override {}
    QRect rect() const override { return m_w ? m_w->cell(m_i).toRect().translated(m_w->position()) : QRect(); }
    QAccessible::Role role() const override { return QAccessible::MenuItem; }
    QAccessible::State state() const override
    {
        QAccessible::State s;
        s.focusable = s.selectable = true;
        s.focused = s.selected = m_w && m_w->current() == m_i;
        return s;
    }

private:
    QPointer<ChoicePopover> m_w;
    int m_i;
};

class PopoverAccess : public QAccessibleObject
{
public:
    explicit PopoverAccess(ChoicePopover *w) : QAccessibleObject(w)
    {
        for (int i = 0; i < w->count(); ++i)
            m_ids << QAccessible::registerAccessibleInterface(new ChoiceAccess(w, i));
    }
    ~PopoverAccess() override
    {
        for (const QAccessible::Id id : std::as_const(m_ids))
            QAccessible::deleteAccessibleInterface(id);
    }
    QWindow *window() const override { return static_cast<QWindow *>(object()); }
    QAccessibleInterface *parent() const override { return QAccessible::queryAccessibleInterface(qApp); }
    QAccessibleInterface *child(int i) const override { return i >= 0 && i < m_ids.size() ? QAccessible::accessibleInterface(m_ids.at(i)) : nullptr; }
    int childCount() const override { return int(m_ids.size()); }
    int indexOfChild(const QAccessibleInterface *c) const override { return int(m_ids.indexOf(QAccessible::uniqueId(const_cast<QAccessibleInterface *>(c)))); }
    QString text(QAccessible::Text k) const override { return k == QAccessible::Name && object() ? window()->title() : QString(); }
    QRect rect() const override { return object() ? window()->geometry() : QRect(); }
    QAccessible::Role role() const override { return QAccessible::PopupMenu; }
    QAccessible::State state() const override { return {}; }

private:
    QList<QAccessible::Id> m_ids;
};
}

ChoicePopover::ChoicePopover(Shape shape, const QList<PopoverChoice> &choices, const QFont &font, bool dark, const QColor &accent)
    : m_shape(shape), m_choices(choices), m_font(font), m_small(font), m_dark(dark), m_accent(accent)
{
    m_font.setPixelSize(int(shape == Row ? t::typing_accentSize : t::typing_listText));
    m_font.setWeight(QFont::Normal);
    m_small.setPixelSize(int(t::typing_numberSize));
    m_small.setWeight(QFont::Normal);
    const QFontMetricsF f(m_font);
    m_width = shape == Row ? t::typing_accentCell : t::typing_listMinWidth;
    for (const PopoverChoice &c : m_choices)
        m_width = std::max(m_width, f.horizontalAdvance(c.text) + 2 * (shape == Row ? 6.0 : double(t::typing_listInset + t::typing_padding)));
    setFlags(Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    QSurfaceFormat s = format();
    s.setAlphaBufferSize(8);
    setFormat(s);
    setTitle(shape == Row ? tr("Accents") : tr("Spelling"));
    m_tail = wholeSize().width() / 2.0;
}

QSize ChoicePopover::wholeSize() const
{
    const qreal m = t::typing_shadowMargin, pad = t::typing_padding;
    if (m_shape == Row)
        return QSizeF(m_width * count() + 2 * (pad + m), t::typing_accentHeight + 2 * (pad + m) + t::typing_tail).toSize();
    qreal h = 0;
    for (const PopoverChoice &c : m_choices)
        h += t::typing_listRow + (c.separator ? t::typing_listSeparator : 0);
    return QSizeF(m_width + 2 * m, h + 2 * (pad + m)).toSize();
}

QRectF ChoicePopover::body() const
{
    const qreal m = t::typing_shadowMargin;
    return QRectF(QPointF(0, 0), wholeSize()).adjusted(m, m, -m, -m - (m_shape == Row ? t::typing_tail : 0));
}

QRectF ChoicePopover::cell(int i) const
{
    const QRectF b = body();
    const qreal pad = t::typing_padding;
    if (m_shape == Row)
        return QRectF(b.left() + pad + i * m_width, b.top() + pad, m_width, t::typing_accentHeight);
    qreal y = b.top() + pad;
    for (int n = 0; n <= i && n < count(); ++n) {
        if (m_choices.at(n).separator)
            y += t::typing_listSeparator;
        if (n < i)
            y += t::typing_listRow;
    }
    return QRectF(b.left() + pad, y, b.width() - 2 * pad, t::typing_listRow);
}

int ChoicePopover::at(const QPointF &p) const
{
    for (int i = 0; i < count(); ++i)
        if (cell(i).contains(p))
            return i;
    return -1;
}

void ChoicePopover::showAt(QWindow *over, const QRectF &letter)
{
    const QSize s = wholeSize();
    const qreal m = t::typing_shadowMargin;
    QPointF p = m_shape == Row ? QPointF(letter.center().x() - s.width() / 2.0, letter.top() - s.height() + m - t::typing_gap)
                               : QPointF(letter.left() - m - t::typing_listInset, letter.bottom() - m + t::typing_gap);
    // no further than the edge of the screen, with the tail still on the letter
    if (const QScreen *screen = over->screen(); screen && over->visibility() == QWindow::FullScreen)
        p.setX(std::clamp(p.x(), -m, std::max(-m, over->width() - s.width() + m)));
    m_tail = std::clamp(letter.center().x() - p.x(), body().left() + 14.0, body().right() - 14.0);
    setTransientParent(over);
    setScreen(over->screen());
    setGeometry(QRect(over->mapToGlobal(p.toPoint()), s));
    setMask(QRegion(body().toRect()));   // clicks on the shadow go to what is under it
    show();
}

void ChoicePopover::setCurrent(int i)
{
    if (i == m_current || i >= count())
        return;
    m_current = i;
    update();
    if (i >= 0 && QAccessible::isActive()) {
        QAccessibleAnnouncementEvent e(this, text(i));
        QAccessible::updateAccessibility(&e);
    }
}

void ChoicePopover::step(int by)
{
    if (count())
        setCurrent(m_current < 0 ? (by > 0 ? 0 : count() - 1) : (m_current + by + count()) % count());
}

void ChoicePopover::render(QPainter *p) const
{
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF b = body();
    const qreal r = m_shape == Row ? t::typing_radius : t::typing_listRadius;
    QPainterPath path;
    path.addRoundedRect(b, r, r);
    if (m_shape == Row) {
        const qreal h = t::typing_tail;
        QPainterPath tail;
        tail.moveTo(m_tail - h - 2, b.bottom() - 0.5);
        tail.cubicTo(m_tail - h / 2, b.bottom(), m_tail - h / 3, b.bottom() + h, m_tail, b.bottom() + h);
        tail.cubicTo(m_tail + h / 3, b.bottom() + h, m_tail + h / 2, b.bottom(), m_tail + h + 2, b.bottom() - 0.5);
        tail.closeSubpath();
        path = path.united(tail);
    }
    p->setPen(Qt::NoPen);
    const int rings = int(t::typing_shadowMargin) - 2;
    for (int i = rings; i > 0; --i) {   // a soft shadow without a blur pass
        QPainterPathStroker wide(QPen(Qt::black, 2 * i, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const qreal f = 1 - qreal(i) / rings;
        QColor c(Qt::black);
        c.setAlphaF(float(t::typing_shadowAlpha * f / rings * 2));
        p->setBrush(c);
        p->drawPath(wide.createStroke(path).united(path).translated(0, 1.5));
    }
    p->setCompositionMode(QPainter::CompositionMode_Source);
    p->setBrush(qc(m_dark ? t::typing_popover_dark : t::typing_popover_light));
    p->drawPath(path);
    p->setCompositionMode(QPainter::CompositionMode_SourceOver);
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(qc(m_dark ? t::typing_stroke_dark : t::typing_stroke_light), 1));
    p->drawPath(path);
    const QColor ink = qc(m_dark ? t::label_primary_dark : t::label_primary_light), soft = qc(m_dark ? t::label_secondary_dark : t::label_secondary_light);
    for (int i = 0; i < count(); ++i) {
        const QRectF c = cell(i);
        const PopoverChoice &w = m_choices.at(i);
        const bool on = i == m_current;
        if (w.separator) {
            p->setPen(Qt::NoPen);
            p->setBrush(qc(m_dark ? t::separator_dark : t::separator_light));
            p->drawRect(QRectF(c.left() + t::typing_listInset, c.top() - t::typing_listSeparator / 2, c.width() - 2 * t::typing_listInset, 1));
        }
        if (on) {
            p->setPen(Qt::NoPen);
            p->setBrush(m_accent);
            const qreal cr = std::max(2.0, r - t::typing_padding);
            p->drawRoundedRect(c, cr, cr);
        }
        p->setFont(m_font);
        p->setPen(on ? QColor(Qt::white) : ink);
        if (m_shape == List) {
            p->drawText(c.adjusted(t::typing_listInset, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, w.text);
            continue;
        }
        const qreal split = c.top() + c.height() * 0.62;
        p->drawText(QRectF(c.left(), c.top(), c.width(), split - c.top()), Qt::AlignCenter, w.text);
        p->setFont(m_small);
        p->setPen(on ? QColor(Qt::white) : soft);
        p->drawText(QRectF(c.left(), split, c.width(), c.bottom() - split), Qt::AlignHCenter | Qt::AlignTop, w.caption);
    }
}

void ChoicePopover::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(QRect(QPoint(0, 0), size()), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    render(&p);
}

bool ChoicePopover::event(QEvent *e)
{
    if (e->type() == QEvent::Leave && m_shape == List)
        setCurrent(-1);
    return QRasterWindow::event(e);
}

void ChoicePopover::mouseMoveEvent(QMouseEvent *e)
{
    if (const int i = at(e->position()); i >= 0 || m_shape == List)
        setCurrent(i);
}

void ChoicePopover::mousePressEvent(QMouseEvent *e) { mouseMoveEvent(e); }

void ChoicePopover::mouseReleaseEvent(QMouseEvent *e)
{
    if (const int i = at(e->position()); i >= 0 && e->button() == Qt::LeftButton)
        Q_EMIT picked(i);
}

QAccessibleInterface *ChoicePopover::accessibleRoot() const
{
    auto *me = const_cast<ChoicePopover *>(this);
    if (QAccessibleInterface *have = QAccessible::queryAccessibleInterface(me))
        return have;
    auto *made = new PopoverAccess(me);
    QAccessible::registerAccessibleInterface(made);
    return made;
}
