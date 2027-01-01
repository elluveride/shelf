#include "ruler.h"
#include "theme.h"
#include "uifont.h"

#include <QContextMenuEvent>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;
using namespace shelfui;

Ruler::Ruler(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(qCeil(t::textedit_rulerHeight));
    setAccessibleName(tr("Ruler"));
    setToolTip(tr("Indents and tab stops"));
}

bool Ruler::metric() { return QLocale().measurementSystem() == QLocale::MetricSystem; }

void Ruler::show(const Marks &m, qreal origin, qreal width)
{
    if (m_drag.kind != None || (m == m_marks && origin == m_origin && width == m_width)) return;
    m_marks = m;
    m_origin = origin;
    m_width = width;
    update();
}

QList<QTextOption::Tab> Ruler::tabs() const
{
    if (!m_marks.tabs.isEmpty()) return m_marks.tabs;
    QList<QTextOption::Tab> out;
    for (int i = 1; i <= 12; ++i) out << QTextOption::Tab(i * kStep, QTextOption::LeftTab);
    return out;
}

Ruler::Hit Ruler::at(const QPointF &p) const
{
    const qreal line = t::textedit_rulerLine, half = t::textedit_rulerMark / 2 + 1.5, x = p.x() - m_origin;
    if (p.y() > line + 2) return {};
    if (std::abs(x - m_marks.first) < half && p.y() < line - t::textedit_rulerMark * 0.7 - 1) return {First};
    if (std::abs(x - m_marks.left) < half) return {Left};
    if (m_width > 0 && std::abs(x - (m_width - m_marks.right)) < half) return {Right};
    const QList<QTextOption::Tab> all = tabs();
    for (int i = 0; i < all.size(); ++i)
        if (std::abs(x - all.at(i).position - 1.5) < half) return {TabStop, i};
    return {};
}

qreal Ruler::snapped(qreal x) const
{
    const qreal step = metric() ? 72 / 2.54 / 8 : 4.5;
    return std::round(x / step) * step;
}

void Ruler::commit(const Marks &m)
{
    m_marks = m;
    update();
    Q_EMIT changed(m);
}

void Ruler::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !isEnabled()) return;
    m_before = m_marks;
    m_off = false;
    m_drag = at(e->position());
    const qreal x = snapped(e->position().x() - m_origin);
    if (m_drag.kind == TabStop) {
        m_marks.tabs = tabs();         // from now on they are this paragraph's own
    } else if (m_drag.kind == None && e->position().y() < t::textedit_rulerLine && x > 0 && x < m_width) {
        m_marks.tabs = tabs();
        m_marks.tabs << QTextOption::Tab(x, QTextOption::LeftTab);
        m_drag = {TabStop, int(m_marks.tabs.size()) - 1};
    }
    update();
}

void Ruler::mouseMoveEvent(QMouseEvent *e)
{
    const qreal x = snapped(std::clamp(e->position().x() - m_origin, 0.0, std::max(0.0, m_width)));
    switch (m_drag.kind) {
    case None: return;
    case First: m_marks.first = std::min(x, m_width - m_marks.right - 18); break;
    case Left: {                       // the first line keeps its distance
        const qreal to = std::min(x, m_width - m_marks.right - 18);
        m_marks.first = std::max(0.0, m_marks.first + to - m_marks.left);
        m_marks.left = to;
        break;
    }
    case Right: m_marks.right = std::clamp(m_width - x, 0.0, std::max(0.0, m_width - m_marks.left - 18)); break;
    case TabStop:
        m_marks.tabs[m_drag.tab].position = x;
        m_off = e->position().y() > height() + 12 || e->position().y() < -12;
        break;
    }
    update();
}

void Ruler::mouseReleaseEvent(QMouseEvent *)
{
    if (m_drag.kind == None) return;
    Marks m = m_marks;
    if (m_drag.kind == TabStop) {
        if (m_off) m.tabs.removeAt(m_drag.tab);
        std::stable_sort(m.tabs.begin(), m.tabs.end(), [](const auto &a, const auto &b) { return a.position < b.position; });
    }
    m_drag = {};
    const bool moved = m.first != m_before.first || m.left != m_before.left || m.right != m_before.right
        || (m.tabs != m_before.tabs && !(m_before.tabs.isEmpty() && [&] { m_marks = m_before; return tabs() == m.tabs; }()));
    if (moved) commit(m);
    else { m_marks = m_before; update(); }
}

void Ruler::contextMenuEvent(QContextMenuEvent *e)
{
    const Hit hit = at(e->pos());
    if (hit.kind != TabStop || !isEnabled()) return;
    QMenu *menu = newMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto now = tabs().at(hit.tab).type;
    for (const auto &[name, type] : {std::pair{tr("Left Tab"), QTextOption::LeftTab}, {tr("Center Tab"), QTextOption::CenterTab}, {tr("Right Tab"), QTextOption::RightTab}, {tr("Decimal Tab"), QTextOption::DelimiterTab}}) {
        QAction *a = menu->addAction(name, this, [this, hit, type] {
            Marks m = m_marks;
            m.tabs = tabs();
            m.tabs[hit.tab].type = type;
            m.tabs[hit.tab].delimiter = QLocale().decimalPoint().at(0);
            commit(m);
        });
        a->setCheckable(true);
        a->setChecked(type == now);
    }
    menu->addSeparator();
    menu->addAction(tr("Remove Tab"), this, [this, hit] { Marks m = m_marks; m.tabs = tabs(); m.tabs.removeAt(hit.tab); commit(m); });
    menu->popup(e->globalPos());
}

void Ruler::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = theme().dark;
    p.fillRect(rect(), qc(dark ? t::textedit_page_dark : t::textedit_page_light));
    const QColor ink = qc(dark ? t::textedit_controlInk_dark : t::textedit_controlInk_light);
    QColor tick = ink, mark = ink;
    tick.setAlphaF(0.4 * ink.alphaF());
    mark.setAlphaF(0.7 * ink.alphaF());
    const qreal line = t::textedit_rulerLine, size = t::textedit_rulerMark;
    p.fillRect(QRectF(0, line, width(), 1), tick);
    p.fillRect(QRectF(0, height() - 1, width(), 1), qc(dark ? t::separator_dark : t::separator_light));
    QFont f = uiFont(t::textedit_rulerTextSize, QFont::Normal);
    p.setFont(f);
    const qreal unit = metric() ? 72 / 2.54 : 72;
    const int parts = metric() ? 4 : 8;
    for (int i = 0; m_origin + i * unit / parts < width(); ++i) {
        const qreal x = m_origin + i * unit / parts;
        const bool whole = i % parts == 0, half = i % (parts / 2) == 0;
        p.fillRect(QRectF(std::floor(x), line, 1, whole ? 11 : half ? 4 : 2), tick);
        if (!whole) continue;
        p.setPen(ink);
        p.drawText(QPointF(std::floor(x) + 3, line + 13), QString::number(i / parts));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(mark);
    const QList<QTextOption::Tab> all = tabs();
    for (int i = 0; i < all.size(); ++i) {
        if (m_off && m_drag.kind == TabStop && m_drag.tab == i) continue;
        const qreal x = m_origin + all.at(i).position, top = line - size - 0.5;
        switch (all.at(i).type) {
        case QTextOption::LeftTab: p.drawPolygon(QPolygonF{{x, top}, {x + size * 2 / 3, top + size / 2}, {x, top + size}}); break;
        case QTextOption::RightTab: p.drawPolygon(QPolygonF{{x, top}, {x - size * 2 / 3, top + size / 2}, {x, top + size}}); break;
        case QTextOption::CenterTab: p.drawPolygon(QPolygonF{{x, top}, {x + size / 2, top + size / 2}, {x, top + size}, {x - size / 2, top + size / 2}}); break;
        case QTextOption::DelimiterTab: p.drawEllipse(QPointF(x, top + size / 2), size / 2, size / 2); break;
        }
    }
    const auto down = [&](qreal x) { p.drawPolygon(QPolygonF{{x - size / 2, line - size * 0.7}, {x + size / 2, line - size * 0.7}, {x, line}}); };
    down(m_origin + m_marks.left);
    if (m_width > 0) down(m_origin + m_width - m_marks.right);
    p.drawRect(QRectF(m_origin + m_marks.first - size / 2 - 0.5, line - size - 1.5, size + 1, 1.75));
}
