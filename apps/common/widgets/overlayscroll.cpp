#include "overlayscroll.h"
#include "shelf_tokens.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QVariantAnimation>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;
using ShelfScroll::Axis;
using ShelfScroll::Bounds;
namespace t = shelf::tokens;

namespace shelfui
{

static QColor colour(const t::Rgba &c) { return QColor(c.r, c.g, c.b, qRound(c.a * 255)); }
static constexpr int kThick = int(t::scroller_thicknessWide + 2 * t::scroller_inset);

// ---------------------------------------------------------------- one bar
ScrollStrip::ScrollStrip(Axis *axis, Qt::Orientation o, std::function<bool()> dark, QWidget *parent)
    : QWidget(parent), m_axis(axis), m_o(o), m_fade(new QVariantAnimation(this)), m_widen(new QVariantAnimation(this)), m_dark(std::move(dark))
{
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
    setMouseTracking(true);
    setAccessibleName(o == Qt::Vertical ? tr("Vertical scroll bar") : tr("Horizontal scroll bar"));
    m_fade->setDuration(int(t::scroller_fadeMs));
    m_widen->setDuration(int(t::scroller_widenMs));
    m_fade->setEasingCurve(QEasingCurve::InOutSine);
    m_widen->setEasingCurve(QEasingCurve::OutSine);
    m_fade->setStartValue(0.0);
    m_fade->setEndValue(1.0);
    m_widen->setStartValue(double(t::scroller_thickness));
    m_widen->setEndValue(double(t::scroller_thicknessWide));
    m_fade->setCurrentTime(0);
    m_widen->setCurrentTime(0);
    connect(m_fade, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(m_widen, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(axis, &Axis::changed, this, &ScrollStrip::look);
    connect(axis, &Axis::moved, this, qOverload<>(&QWidget::update));
    look();
}

void ScrollStrip::look()
{
    const auto run = [](QVariantAnimation *a, bool on) {
        a->setDirection(on ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        if (a->state() != QAbstractAnimation::Running) a->start();
    };
    if (m_axis->shown() != m_shown) {
        m_shown = m_axis->shown();
        run(m_fade, m_shown);
        setAttribute(Qt::WA_TransparentForMouseEvents, !m_shown);   // a bar that isn't there takes no clicks
    }
    if (m_axis->wide() != m_wide)
        run(m_widen, m_wide = m_axis->wide());
    update();
}

void ScrollStrip::resizeEvent(QResizeEvent *) { m_axis->setTrack((m_o == Qt::Vertical ? height() : width()) - 2 * t::scroller_inset); }

void ScrollStrip::paintEvent(QPaintEvent *)
{
    const double seen = m_fade->currentValue().toDouble(), thick = m_widen->currentValue().toDouble();
    if (seen <= 0 || !m_axis->scrollable())
        return;
    const bool dark = m_dark();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(seen);
    if (m_wide || (!m_trackless && ShelfScroll::Prefs::instance()->always()))
        p.fillRect(rect(), colour(dark ? t::scroller_track_dark : t::scroller_track_light));
    const double at = t::scroller_inset + m_axis->start(), len = m_axis->length();
    const QRectF k = m_o == Qt::Vertical ? QRectF(width() - t::scroller_inset - thick, at, thick, len) : QRectF(at, height() - t::scroller_inset - thick, len, thick);
    p.setPen(Qt::NoPen);
    p.setBrush(m_wide ? colour(dark ? t::scroller_knobHover_dark : t::scroller_knobHover_light) : colour(dark ? t::scroller_knob_dark : t::scroller_knob_light));
    p.drawRoundedRect(k, thick / 2, thick / 2);
}

double ScrollStrip::along(const QPointF &p) const { return (m_o == Qt::Vertical ? p.y() : p.x()) - t::scroller_inset; }
void ScrollStrip::enterEvent(QEnterEvent *) { m_axis->hover(true); }
void ScrollStrip::leaveEvent(QEvent *) { m_axis->hover(false); }
void ScrollStrip::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) m_axis->press(along(e->position()), e->modifiers() & Qt::AltModifier);
    e->accept();
}
void ScrollStrip::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton) m_axis->drag(along(e->position()));
    e->accept();
}
void ScrollStrip::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) m_axis->release();
    e->accept();
}

namespace
{

// The area's own scroll bar: keeps the numbers, and the room when the bars are always there. A ScrollStrip draws it.
class Slot : public QScrollBar
{
public:
    Slot(Qt::Orientation o, QWidget *parent) : QScrollBar(o, parent) {}
    QSize sizeHint() const override { return orientation() == Qt::Vertical ? QSize(kThick, 3 * kThick) : QSize(3 * kThick, kThick); }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override {}
};

// Past an end there is nothing a scroll area could show: a picture of it is moved instead, for the moment it takes
class Stretched : public QWidget
{
public:
    explicit Stretched(QAbstractScrollArea *a) : QWidget(a), m_area(a)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }
    void by(QPointF off)
    {
        if (off.isNull()) {
            hide();
            m_shot = {};
            return;
        }
        if (m_shot.isNull() || size() != m_area->viewport()->size()) {
            hide();
            setGeometry(m_area->viewport()->geometry());
            m_shot = QPixmap(size() * devicePixelRatio());
            m_shot.setDevicePixelRatio(devicePixelRatio());
            QWidget *w = m_area->window();
            m_shot.fill(Qt::transparent);
            w->render(&m_shot, QPoint(), QRegion(QRect(m_area->viewport()->mapTo(w, QPoint()), size())), QWidget::DrawWindowBackground | QWidget::DrawChildren);
            show();
            stackUnder(m_area->findChild<ScrollStrip *>());
        }
        m_off = off;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        // what comes into sight: the outermost line, drawn out
        const int w = width(), h = height();
        const qreal d = m_shot.devicePixelRatio();
        const int y = qRound(-m_off.y()), x = qRound(-m_off.x());
        p.drawPixmap(x, y, m_shot);
        if (y > 0) p.drawPixmap(QRectF(0, 0, w, y), m_shot, QRectF(0, 0, w * d, 1));
        if (y < 0) p.drawPixmap(QRectF(0, h + y, w, -y), m_shot, QRectF(0, h * d - 1, w * d, 1));
        if (x > 0) p.drawPixmap(QRectF(0, 0, x, h), m_shot, QRectF(0, 0, 1, h * d));
        if (x < 0) p.drawPixmap(QRectF(w + x, 0, -x, h), m_shot, QRectF(w * d - 1, 0, 1, h * d));
    }

private:
    QAbstractScrollArea *m_area;
    QPixmap m_shot;
    QPointF m_off;
};

class AreaScroll : public QObject
{
public:
    AreaScroll(QAbstractScrollArea *a, std::function<bool()> dark, ScrollPlace where) : QObject(a), m_area(a), m_v(new Axis(this)), m_h(new Axis(this)), m_over(where == ScrollPlace::Over)
    {
        m_policyV = a->verticalScrollBarPolicy();
        m_policyH = a->horizontalScrollBarPolicy();
        if (auto *items = qobject_cast<QAbstractItemView *>(a)) {
            items->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
            items->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        }
        a->setVerticalScrollBar(new Slot(Qt::Vertical, a));
        a->setHorizontalScrollBar(new Slot(Qt::Horizontal, a));
        wire(m_v, a->verticalScrollBar(), &m_pastV);
        wire(m_h, a->horizontalScrollBar(), &m_pastH);
        if (!dark) dark = [a] { return a->palette().color(QPalette::Text).lightness() > 128; };
        m_stripV = new ScrollStrip(m_v, Qt::Vertical, dark, a);
        m_stripH = new ScrollStrip(m_h, Qt::Horizontal, dark, a);
        m_stripV->setTrackless(m_over);
        m_stripH->setTrackless(m_over);
        m_stretched = new Stretched(a);
        m_frame.setTimerType(Qt::PreciseTimer);
        connect(&m_frame, &QTimer::timeout, this, [this] {
            const bool v = m_v->step(), h = m_h->step();
            if (!v && !h) m_frame.stop();
        });
        a->viewport()->installEventFilter(this);
        connect(ShelfScroll::Prefs::instance(), &ShelfScroll::Prefs::changed, this, &AreaScroll::lay);
        lay();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_area->viewport() && e->type() == QEvent::Wheel) {
            auto *w = static_cast<QWheelEvent *>(e);
            if (w->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
                return false;   // the app zooms with it
            w->setAccepted(m_wheel.handle(w, m_policyH == Qt::ScrollBarAlwaysOff ? nullptr : m_h, m_v));
            return true;
        }
        if (o == m_area->viewport() && (e->type() == QEvent::Resize || e->type() == QEvent::Move || e->type() == QEvent::Show))
            place();
        return false;
    }

private:
    void wire(Axis *axis, QScrollBar *bar, double *past)
    {
        // QPlainTextEdit counts lines, everything else pixels
        const auto unit = [this, bar] {
            const double view = bar->orientation() == Qt::Vertical ? m_area->viewport()->height() : m_area->viewport()->width();
            return qobject_cast<QAbstractItemView *>(m_area) || bar->pageStep() <= 0 || bar->pageStep() * 3 > view ? 1.0 : view / bar->pageStep();
        };
        axis->bounds = [this, bar, unit] {
            const double u = unit();
            return Bounds{bar->minimum() * u, bar->maximum() * u, double(bar->orientation() == Qt::Vertical ? m_area->viewport()->height() : m_area->viewport()->width())};
        };
        axis->position = [this, axis, bar, past, unit] {
            const double at = bar->value() * unit() + *past;
            // the bar only knows whole steps: as long as nobody else moved it, the content is where it was put
            const double put = axis == m_v ? m_putV : m_putH;
            return std::abs(at - put) <= unit() * 0.51 ? put : at;
        };
        axis->apply = [this, axis, bar, past, unit](double pos) {
            const double u = unit(), in = std::clamp(pos, bar->minimum() * u, bar->maximum() * u);
            (axis == m_v ? m_putV : m_putH) = pos;
            *past = pos - in;
            bar->setValue(qRound(in / u));
            m_stretched->by({m_pastH, m_pastV});
        };
        axis->wake = [this] {
            const qreal hz = m_area->screen() ? m_area->screen()->refreshRate() : 60;
            m_frame.start(std::max(1, int(1000 / std::max<qreal>(hz, 30))));
        };
        connect(bar, &QScrollBar::valueChanged, axis, &Axis::sync);
        connect(bar, &QScrollBar::rangeChanged, axis, &Axis::sync);
    }
    bool beside() const { return !m_over && ShelfScroll::Prefs::instance()->always(); }
    void lay()   // over the content, or beside it
    {
        const bool always = beside();
        m_area->setVerticalScrollBarPolicy(always ? m_policyV : Qt::ScrollBarAlwaysOff);
        m_area->setHorizontalScrollBarPolicy(always ? m_policyH : Qt::ScrollBarAlwaysOff);
        for (auto [strip, bar] : {std::pair{m_stripV, m_area->verticalScrollBar()}, std::pair{m_stripH, m_area->horizontalScrollBar()}}) {
            strip->setParent(always ? static_cast<QWidget *>(bar) : m_area);
            strip->show();
        }
        QMetaObject::invokeMethod(this, &AreaScroll::place, Qt::QueuedConnection);
        place();
    }
    void place()
    {
        const QRect v = m_area->viewport()->geometry();
        if (beside()) {
            m_stripV->setGeometry(m_area->verticalScrollBar()->rect());
            m_stripH->setGeometry(m_area->horizontalScrollBar()->rect());
        } else {
            m_stripV->setGeometry(v.right() + 1 - kThick, v.top(), kThick, v.height());
            m_stripH->setGeometry(v.left(), v.bottom() + 1 - kThick, v.width(), kThick);
            m_stripV->raise();
            m_stripH->raise();
        }
        m_stripH->setVisible(m_policyH != Qt::ScrollBarAlwaysOff);
        m_v->sync();
        m_h->sync();
    }
    QAbstractScrollArea *m_area;
    Axis *m_v, *m_h;
    ScrollStrip *m_stripV, *m_stripH;
    Stretched *m_stretched;
    ShelfScroll::Wheel m_wheel;
    QTimer m_frame;
    const bool m_over;
    Qt::ScrollBarPolicy m_policyV, m_policyH;
    double m_pastV = 0, m_pastH = 0, m_putV = 0, m_putH = 0;
};

class Dressed : public QObject
{
public:
    Dressed(QScrollBar *bar, std::function<bool()> dark) : QObject(bar), m_bar(bar), m_axis(new Axis(this))
    {
        m_axis->bounds = [bar] { return Bounds{double(bar->minimum()), double(bar->maximum()), double(std::max(1, bar->pageStep()))}; };
        m_axis->position = [bar] { return double(bar->value()); };
        m_axis->apply = [bar](double v) { bar->setValue(qRound(v)); };
        m_axis->wake = [this] { m_frame.start(8); };
        connect(&m_frame, &QTimer::timeout, this, [this] { if (!m_axis->step()) m_frame.stop(); });
        connect(bar, &QScrollBar::valueChanged, m_axis, &Axis::sync);
        connect(bar, &QScrollBar::rangeChanged, m_axis, &Axis::sync);
        strip = new ScrollStrip(m_axis, bar->orientation(), std::move(dark), bar);
        strip->setGeometry(bar->rect());
        strip->show();
        bar->installEventFilter(this);
        m_axis->sync();
    }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::Resize) strip->setGeometry(m_bar->rect());
        return false;
    }

private:
    QScrollBar *m_bar;
    Axis *m_axis;
    ScrollStrip *strip;
    QTimer m_frame;
};

} // namespace

void installScroll(QAbstractScrollArea *area, std::function<bool()> dark, ScrollPlace place) { new AreaScroll(area, std::move(dark), place); }
void dressScrollBar(QScrollBar *bar, std::function<bool()> dark) { new Dressed(bar, std::move(dark)); }

} // namespace shelfui
