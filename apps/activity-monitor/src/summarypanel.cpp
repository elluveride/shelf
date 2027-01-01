#include "summarypanel.h"

#include "theme.h"
#include "widgetmenu.h"

#include <QHelpEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>

#include <algorithm>

namespace am {

SummaryPanel::SummaryPanel(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(sizeHint().height());
    setAccessibleName(QStringLiteral("Summary"));
}

QSize SummaryPanel::sizeHint() const
{
    return QSize(qRound(m::panelWidth), qRound(m::panelTop + m::panelHeight + m::panelBottom));
}

void SummaryPanel::setStats(int section, const QList<Stat> &rows, Rows look)
{
    Section &s = m_sections[section];
    s.graph = false;
    s.stats = rows;
    s.look = look;
    describe();
    update();
}

void SummaryPanel::setGraph(int section, const QString &title, const QList<GraphSeries> &series, GraphShape shape, double fixedMax,
                            const QString &emptyText)
{
    Section &s = m_sections[section];
    s.graph = true;
    s.title = title;
    s.series = series;
    s.shape = shape;
    s.fixedMax = fixedMax;
    s.emptyText = emptyText;
    update();
}

void SummaryPanel::setChoices(int section, const QStringList &choices, int current)
{
    m_sections[section].choices = choices;
    m_sections[section].current = current;
    setFocusPolicy(Qt::TabFocus);
    describe();
}

void SummaryPanel::setMessage(const QString &title, const QString &message)
{
    m_messageTitle = title;
    m_message = message;
    describe();
    update();
}

QString SummaryPanel::statValue(int section, const QString &label) const
{
    for (const Stat &s : m_sections[section].stats)
        if (s.label == label)
            return s.value;
    return {};
}

// For screen readers: the numbers the box shows
void SummaryPanel::describe()
{
    QStringList said;
    if (!m_message.isEmpty())
        said << m_messageTitle + QStringLiteral(": ") + m_message;
    else
        for (const Section &s : m_sections)
            for (const Stat &row : s.stats)
                if (!s.graph)
                    said << row.label + u' ' + row.value;
    setAccessibleDescription(said.join(QStringLiteral(", ")));
}

// ---------------------------------------------------------------- places
QRectF SummaryPanel::boxRect() const
{
    const qreal w = std::min<qreal>(m::panelWidth, width() - 2 * m::panelInset);
    return QRectF(std::floor((width() - w) / 2), m::panelTop, w, m::panelHeight);
}

QRectF SummaryPanel::sectionRect(int i) const
{
    const QRectF box = boxRect();
    const qreal side = std::floor(std::min<qreal>(m::panelSideColumn, box.width() * 0.36));
    if (i == 0)
        return QRectF(box.left(), box.top(), side, box.height());
    if (i == 2)
        return QRectF(box.right() - side, box.top(), side, box.height());
    return QRectF(box.left() + side, box.top(), box.width() - 2 * side, box.height());
}

QRectF SummaryPanel::titleRect(const QRectF &section) const { return QRectF(section.left(), section.top(), section.width(), m::panelTitleLine); }

int SummaryPanel::choosable() const
{
    for (int i = 0; i < 3; ++i)
        if (m_sections[i].graph && !m_sections[i].choices.isEmpty())
            return i;
    return -1;
}

// ---------------------------------------------------------------- the title's pop-up menu
void SummaryPanel::openChoices(int section)
{
    const Section &s = m_sections[section];
    QMenu *menu = newMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (int i = 0; i < s.choices.size(); ++i) {
        QAction *a = menu->addAction(s.choices[i], this, [this, section, i] { Q_EMIT chosen(section, i); });
        a->setCheckable(true);
        a->setChecked(i == s.current);
    }
    menu->popup(mapToGlobal(titleRect(sectionRect(section)).center().toPoint() - QPoint(40, 12)));
}

void SummaryPanel::mousePressEvent(QMouseEvent *e)
{
    const int i = choosable();
    if (e->button() == Qt::LeftButton && i >= 0 && titleRect(sectionRect(i)).contains(e->position()))
        return openChoices(i);
    e->ignore();
}

void SummaryPanel::keyPressEvent(QKeyEvent *e)
{
    const int i = choosable();
    if (i >= 0 && (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Down))
        return openChoices(i);
    QWidget::keyPressEvent(e);
}

bool SummaryPanel::event(QEvent *e)
{
    if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
        update();
    return QWidget::event(e);
}

// ---------------------------------------------------------------- drawing
void SummaryPanel::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, width(), 1), c.panelStroke);   // the table's bottom edge

    const QRectF box = boxRect(), edge = box.adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(c.panelStroke, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(edge, m::panelRadius, m::panelRadius);
    if (!m_message.isEmpty()) {
        Section s;
        s.title = m_messageTitle;
        paintTitle(p, box, s);
        p.setFont(Theme::instance()->font(m::textSize));
        p.setPen(c.secondaryLabel);
        p.drawText(box.adjusted(m::panelInset, m::panelTitleLine, -m::panelInset, 0), Qt::AlignCenter | Qt::TextWordWrap, m_message);
        return;
    }
    const qreal left = sectionRect(1).left(), right = sectionRect(1).right() - 1;
    p.fillRect(QRectF(left, box.top() + 1, 1, box.height() - 2), c.panelStroke);
    if (m_notch) {   // the divider bends towards the second row
        const qreal y = box.top() + m::panelFirstRow + m::panelRowHeight / 2, n = m::panelNotch, x = right + 0.5;
        p.setPen(QPen(c.panelStroke, 1));
        p.drawPolyline(QPolygonF{{x, box.top() + 1}, {x, y - n}, {x - n, y}, {x, y + n}, {x, box.bottom() - 1}});
    } else {
        p.fillRect(QRectF(right, box.top() + 1, 1, box.height() - 2), c.panelStroke);
    }
    for (int i = 0; i < 3; ++i) {
        const Section &s = m_sections[i];
        if (s.graph)
            paintGraph(p, sectionRect(i), s);
        else
            paintStats(p, sectionRect(i), s, i == 2 ? -m::panelRightShift : 0);
    }
}

void SummaryPanel::paintStats(QPainter &p, const QRectF &r, const Section &s, qreal shift) const
{
    const Colors &c = Theme::instance()->colors();
    const QFont font = Theme::instance()->font(m::textSize);
    p.setFont(font);
    const bool loose = s.look == Rows::Loose;
    const qreal left = r.left() + m::panelInset + shift, right = r.right() - m::panelTextRight + shift, pitch = loose ? m::panelLooseRow : m::panelRowHeight;
    const qreal top = loose ? r.center().y() - s.stats.size() * pitch / 2 : r.top() + m::panelFirstRow - m::panelRowHeight + 1;
    for (int i = 0; i < s.stats.size(); ++i) {
        const QRectF text(left, top + i * pitch, right - left, pitch);
        p.setPen(c.label);
        p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, s.stats[i].label);
        p.setPen(s.stats[i].color.isValid() ? s.stats[i].color : c.label);
        p.drawText(text, Qt::AlignRight | Qt::AlignVCenter, s.stats[i].value);
        if (!loose && (i + 1 < s.stats.size() || s.look == Rows::LinedToTheEnd))
            p.fillRect(QRectF(r.left() + m::panelLineInset, r.top() + m::panelFirstRow + i * pitch, r.width() - 2 * m::panelLineInset, 1), c.panelStroke);
    }
}

void SummaryPanel::paintTitle(QPainter &p, const QRectF &r, const Section &s) const
{
    const Colors &c = Theme::instance()->colors();
    QFont font = Theme::instance()->font(m::graphTitleSize, QFont::Bold);
    font.setLetterSpacing(QFont::AbsoluteSpacing, m::graphTitleTracking);
    p.setFont(font);
    const QFontMetricsF fm(font);
    const bool menu = !s.choices.isEmpty();
    const qreal w = fm.horizontalAdvance(s.title);
    p.setPen(menu ? c.label : c.panelTitle);
    p.drawText(QPointF(r.center().x() - w / 2, r.top() + m::panelTitleBaseline), s.title);
    if (menu) {   // the two small arrows of a pop-up menu
        const QPointF at(r.center().x() + 38, r.top() + m::panelTitleBaseline - 3);
        p.setPen(QPen(c.label, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{at + QPointF(-2, -1.8), at + QPointF(0, -3.8), at + QPointF(2, -1.8)});
        p.drawPolyline(QPolygonF{at + QPointF(-2, 1.8), at + QPointF(0, 3.8), at + QPointF(2, 1.8)});
        if (hasFocus()) {
            p.setPen(QPen(c.accent, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(titleRect(r).adjusted(m::graphInset, 3, -m::graphInset, -2), m::panelRadius, m::panelRadius);
        }
    }
    p.fillRect(QRectF(r.left() + m::graphInset, r.top() + m::panelTitleLine, r.width() - 2 * m::graphInset, 1), c.panelStroke);
}

void SummaryPanel::paintGraph(QPainter &p, const QRectF &r, const Section &s) const
{
    const Colors &c = Theme::instance()->colors();
    paintTitle(p, r, s);
    const QRectF plot(r.left() + m::graphEdge, r.top() + m::panelTitleLine + 3, r.width() - 2 * m::graphEdge, r.height() - m::panelTitleLine - 3 - m::graphEdge);
    const bool empty = std::ranges::none_of(s.series, [](const GraphSeries &g) { return g.history && !g.history->values().empty(); });
    if (empty) {
        p.setFont(Theme::instance()->font(m::textSize));
        p.setPen(c.tertiaryLabel);
        p.drawText(plot.adjusted(m::graphInset, 0, -m::graphInset, 0), Qt::AlignCenter | Qt::TextWordWrap, s.emptyText.isEmpty() ? QStringLiteral("Collecting data\u2026") : s.emptyText);
        return;
    }
    paintAreas(p, plot, s.series, s.shape, s.fixedMax, m::graphStep);
}

void paintAreas(QPainter &p, const QRectF &plot, const QList<GraphSeries> &series, GraphShape shape, double fixedMax, qreal step, qreal width)
{
    const Colors &c = Theme::instance()->colors();
    size_t samples = 0;
    for (const GraphSeries &g : series)
        if (g.history)
            samples = std::max(samples, g.history->values().size());
    if (samples == 0)
        return;
    const size_t fit = size_t(std::floor(plot.width() / step)) + 1;
    const size_t from = samples > fit ? samples - fit : 0;
    // value at sample k of series i (series align at the newest sample; stacked series add up)
    const auto value = [&](int i, size_t k) {
        double v = 0;
        for (int j = shape == GraphShape::Stacked ? 0 : i; j <= i; ++j) {
            const auto &vals = series[j].history->values();
            const size_t missing = samples - vals.size();
            if (k >= missing)
                v += vals[k - missing];
        }
        return v;
    };
    double top = fixedMax;
    if (top <= 0) {
        top = 1;
        for (int i = 0; i < series.size(); ++i)
            for (size_t k = from; k < samples; ++k)
                top = std::max(top, value(i, k) * 1.15);
    }
    const bool mirrored = shape == GraphShape::Mirrored;
    const qreal base = mirrored ? std::round(plot.center().y()) + 0.5 : plot.bottom() - width / 2;
    const qreal room = mirrored ? plot.height() / 2 - 1 : plot.height() - width;
    const auto at = [&](int i, size_t k, double v) {
        const qreal down = mirrored && i == 1 ? -1 : 1;
        return QPointF(plot.right() - qreal(samples - 1 - k) * step, base - down * std::clamp(v / top, 0.0, 1.0) * room);
    };
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipRect(plot.adjusted(-1, -1, 1, 1));
    // the top-most stacked series first, so the lower ones paint over its base
    for (int i = int(series.size()) - 1; i >= 0; --i) {
        const GraphSeries &g = series[i];
        if (!g.history || g.history->values().empty())
            continue;
        QPolygonF line;
        if (samples < fit)   // before the first sample there was nothing
            line << at(i, from, 0) - QPointF(step, 0);
        for (size_t k = from; k < samples; ++k)
            line << at(i, k, value(i, k));
        QPolygonF area = line;
        area << at(i, samples - 1, 0) << QPointF(line.first().x(), base);
        const auto draw = [&](const QColor &colour) {
            QColor fill = colour;
            fill.setAlphaF(float(shape == GraphShape::Single ? m::graphSolidOpacity : m::graphFillOpacity));
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawPolygon(area);
            p.setPen(QPen(colour, width, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
            p.setBrush(Qt::NoBrush);
            if (shape == GraphShape::Stacked)
                p.drawPolygon(area);
            else
                p.drawPolyline(line);
        };
        if (!g.levels) {
            draw(g.color);
            continue;
        }
        // pieces of one colour each: clipped to the samples that have it
        const auto &levels = g.levels->values();
        for (size_t k = from; k < samples;) {
            const int level = int(levels[k - (samples - levels.size())]);
            size_t end = k + 1;
            while (end < samples && int(levels[end - (samples - levels.size())]) == level)
                ++end;
            const qreal x0 = k == from ? plot.left() : at(i, k, 0).x() - step, x1 = at(i, end - 1, 0).x();
            p.save();
            p.setClipRect(QRectF(x0, plot.top() - 1, x1 - x0 + (end == samples ? 1 : 0), plot.height() + 2), Qt::IntersectClip);
            draw(g.colors.value(level, g.color));
            p.restore();
            k = end;
        }
    }
    if (mirrored)
        p.fillRect(QRectF(plot.left(), base - 0.5, plot.width(), 1), c.panelStroke);
    p.restore();
}

} // namespace am
