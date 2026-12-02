#include "tabbar.h"

#include "profile.h"
#include "shelf_tokens.h"

#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionTab>

namespace t = shelf::tokens;

GlyphButton::GlyphButton(Glyph glyph, QWidget *parent)
    : QAbstractButton(parent)
    , m_glyph(glyph)
{
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(glyph == Close ? tr("Close Tab") : tr("New Tab"));
}

QSize GlyphButton::sizeHint() const
{
    const int s = m_glyph == Close ? 16 : int(t::toolbarControlHeight);
    return QSize(s, m_glyph == Close ? s : int(t::toolbarControlHeight));
}

void GlyphButton::paintEvent(QPaintEvent *)
{
    Profile *p = Profile::instance();
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    const qreal box = 16;
    const QRectF r(QPointF((width() - box) / 2, (height() - box) / 2), QSizeF(box, box));
    if (underMouse()) {
        g.setPen(Qt::NoPen);
        g.setBrush(p->hover());
        g.drawRoundedRect(r, t::controlRadius / 2, t::controlRadius / 2);
    }
    QPen pen(p->secondaryLabel(), 1.2);
    pen.setCapStyle(Qt::RoundCap);
    g.setPen(pen);
    const QPointF c = r.center();
    if (m_glyph == Close) {
        const qreal d = 3.5;
        g.drawLine(c + QPointF(-d, -d), c + QPointF(d, d));
        g.drawLine(c + QPointF(-d, d), c + QPointF(d, -d));
    } else {
        const qreal d = 5;
        g.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
        g.drawLine(c + QPointF(0, -d), c + QPointF(0, d));
    }
}

TabBar::TabBar(QWidget *parent)
    : QTabBar(parent)
{
    setExpanding(true);
    setDrawBase(false);
    setDocumentMode(true);
    setMovable(true);
    setUsesScrollButtons(false);
    setElideMode(Qt::ElideMiddle);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setFixedHeight(int(t::toolbarControlHeight));
    applyProfile();
}

void TabBar::applyProfile()
{
    setFont(Profile::instance()->tabFont());
    update();
}

void TabBar::addCloseButton(int index)
{
    auto *b = new GlyphButton(GlyphButton::Close, this);
    b->hide();
    connect(b, &QAbstractButton::clicked, this, [this, b] {
        for (int i = 0; i < count(); ++i)
            if (tabButton(i, QTabBar::LeftSide) == b)
                Q_EMIT closeClicked(i);
    });
    setTabButton(index, QTabBar::LeftSide, b);
}

void TabBar::updateHover(int index)
{
    m_hover = index;
    for (int i = 0; i < count(); ++i)
        if (QWidget *b = tabButton(i, QTabBar::LeftSide))
            b->setVisible(i == index);
    update();
}

QSize TabBar::tabSizeHint(int) const
{
    // Same hint for every tab: with expanding on, the row is shared out equally (macOS tabs are equal width).
    return QSize(120, int(t::toolbarControlHeight));
}

QSize TabBar::minimumTabSizeHint(int index) const
{
    return QSize(60, tabSizeHint(index).height());
}

void TabBar::mouseMoveEvent(QMouseEvent *e)
{
    QTabBar::mouseMoveEvent(e);
    const int i = tabAt(e->position().toPoint());
    if (i != m_hover)
        updateHover(i);
}

void TabBar::leaveEvent(QEvent *e)
{
    QTabBar::leaveEvent(e);
    updateHover(-1);
}

void TabBar::tabLayoutChange()
{
    QTabBar::tabLayoutChange();
    updateHover(m_hover < count() ? m_hover : -1);
}

void TabBar::paintEvent(QPaintEvent *)
{
    Profile *p = Profile::instance();
    QPainter g(this);
    g.fillRect(rect(), p->inactiveTab());
    const int cur = currentIndex();
    for (int i = 0; i < count(); ++i) {
        const QRect r = tabRect(i);
        const bool sel = i == cur;
        if (sel)
            g.fillRect(r, p->background());
        else if (i == m_hover)
            g.fillRect(r, p->hover());
        g.setPen(sel ? p->label() : p->secondaryLabel());
        const QRect text = r.adjusted(28, 0, -28, 0);   // room for the close button on both sides keeps text centred
        g.drawText(text, Qt::AlignCenter, fontMetrics().elidedText(tabText(i), Qt::ElideMiddle, text.width()));
        if (i > 0)
            g.fillRect(QRect(r.left(), r.top(), 1, r.height()), p->separator());
        if (!sel)
            g.fillRect(QRect(r.left(), r.bottom(), r.width(), 1), p->separator());
    }
    // the top edge meets the title bar
    g.fillRect(QRect(0, 0, width(), 1), p->separator());
}
