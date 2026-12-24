#include "doctabs.h"
#include "theme.h"

#include <QMouseEvent>
#include <QPainter>

namespace shelfui {

TabGlyph::TabGlyph(Glyph glyph, QWidget *parent) : QAbstractButton(parent), m_glyph(glyph)
{
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(glyph == Close ? tr("Close Tab") : tr("New Tab"));
    setFixedSize(sizeHint());
}

QSize TabGlyph::sizeHint() const
{
    const int s = int(m_glyph == Close ? t::documentTabs_closeBox : t::documentTabs_height);
    return {s, s};
}

void TabGlyph::paintEvent(QPaintEvent *)
{
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    const qreal box = t::documentTabs_closeBox;
    const QRectF r(QPointF((width() - box) / 2, (height() - box) / 2), QSizeF(box, box));
    if (underMouse()) {
        g.setPen(Qt::NoPen);
        g.setBrush(theme().capsuleActive);
        g.drawRoundedRect(r, t::controlRadius / 2, t::controlRadius / 2);
    }
    g.setPen(QPen(theme().secondaryLabel, 1.2, Qt::SolidLine, Qt::RoundCap));
    const QPointF c = r.center();
    const qreal d = m_glyph == Close ? 3.5 : 5;
    if (m_glyph == Close) {
        g.drawLine(c + QPointF(-d, -d), c + QPointF(d, d));
        g.drawLine(c + QPointF(-d, d), c + QPointF(d, -d));
    } else {
        g.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
        g.drawLine(c + QPointF(0, -d), c + QPointF(0, d));
    }
}

DocTabs::DocTabs(QWidget *parent) : QTabBar(parent)
{
    setExpanding(true);
    setDrawBase(false);
    setDocumentMode(true);
    setMovable(true);
    setUsesScrollButtons(false);
    setElideMode(Qt::ElideMiddle);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setFixedHeight(int(t::documentTabs_height));
    applyTheme();
}

void DocTabs::applyTheme()
{
    setFont(uiFont(t::documentTabs_textSize, QFont::Normal));
    update();
}

int DocTabs::add(const QString &title)
{
    const int i = addTab(title);
    auto *b = new TabGlyph(TabGlyph::Close, this);
    b->hide();
    connect(b, &QAbstractButton::clicked, this, [this, b] {
        for (int k = 0; k < count(); ++k)
            if (tabButton(k, QTabBar::LeftSide) == b) { Q_EMIT closeClicked(k); return; }
    });
    setTabButton(i, QTabBar::LeftSide, b);
    b->setVisible(i == m_hover);
    return i;
}

void DocTabs::hover(int index)
{
    m_hover = index;
    for (int i = 0; i < count(); ++i)
        if (QWidget *b = tabButton(i, QTabBar::LeftSide)) b->setVisible(i == index);
    update();
}

QSize DocTabs::tabSizeHint(int) const { return {int(t::documentTabs_hint), int(t::documentTabs_height)}; }
QSize DocTabs::minimumTabSizeHint(int index) const { return {int(t::documentTabs_minWidth), tabSizeHint(index).height()}; }

void DocTabs::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::MiddleButton) {
        if (const int i = tabAt(e->position().toPoint()); i >= 0) Q_EMIT closeClicked(i);
        return;
    }
    QTabBar::mousePressEvent(e);
}

void DocTabs::mouseMoveEvent(QMouseEvent *e)
{
    QTabBar::mouseMoveEvent(e);
    if (const int i = tabAt(e->position().toPoint()); i != m_hover) hover(i);
}

void DocTabs::leaveEvent(QEvent *e)
{
    QTabBar::leaveEvent(e);
    hover(-1);
}

void DocTabs::tabLayoutChange()
{
    QTabBar::tabLayoutChange();
    hover(m_hover < count() ? m_hover : -1);
}

void DocTabs::paintEvent(QPaintEvent *)
{
    const Theme &th = theme();
    const QColor page = qc(th.dark ? t::textedit_page_dark : t::textedit_page_light);
    QPainter g(this);
    g.fillRect(rect(), th.sidebar);
    for (int i = 0; i < count(); ++i) {
        const QRect r = tabRect(i);
        const bool on = i == currentIndex();
        if (on) g.fillRect(r, page);
        else if (i == m_hover) g.fillRect(r, th.capsuleActive);
        g.setPen(on ? th.label : th.secondaryLabel);
        const int side = int(t::documentTabs_sidePadding);
        const QRect text = r.adjusted(side, 0, -side, 0);   // the same room on both sides keeps the title centred
        g.drawText(text, Qt::AlignCenter, fontMetrics().elidedText(tabText(i), Qt::ElideMiddle, text.width()));
        if (i > 0) g.fillRect(QRect(r.left(), r.top(), 1, r.height()), th.separator);
        if (!on) g.fillRect(QRect(r.left(), r.bottom(), r.width(), 1), th.separator);
    }
    g.fillRect(QRect(0, 0, width(), 1), th.separator);
}

} // namespace shelfui
