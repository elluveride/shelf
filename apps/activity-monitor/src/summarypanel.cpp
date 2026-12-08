#include "summarypanel.h"

#include "theme.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace am {

namespace {
qreal hairline(QPainter &p)
{
    return 1.0 / std::max<qreal>(1.0, p.device()->devicePixelRatioF());
}
} // namespace

SummaryPanel::SummaryPanel(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(sizeHint().height());
}

QSize SummaryPanel::sizeHint() const
{
    return QSize(qRound(m::panelWidth), qRound(m::panelTop + m::panelHeight + m::panelBottom));
}

void SummaryPanel::setStats(int section, const QList<Stat> &rows)
{
    Section &s = m_sections[section];
    s.graph = false;
    s.stats = rows;
    update();
}

void SummaryPanel::setGraph(int section, const QString &title, const QList<GraphSeries> &series, bool stacked, double fixedMax,
                            const QString &emptyText)
{
    Section &s = m_sections[section];
    s.graph = true;
    s.title = title;
    s.series = series;
    s.stacked = stacked;
    s.fixedMax = fixedMax;
    s.emptyText = emptyText;
    update();
}

void SummaryPanel::setMessage(const QString &message)
{
    m_message = message;
    update();
}

QString SummaryPanel::statValue(int section, const QString &label) const
{
    for (const Stat &s : m_sections[section].stats)
        if (s.label == label)
            return s.value;
    return {};
}

QRectF SummaryPanel::boxRect() const
{
    const qreal w = std::min<qreal>(m::panelWidth, width() - 2 * m::panelInset);
    return QRectF((width() - w) / 2, m::panelTop, w, m::panelHeight);
}

QRectF SummaryPanel::sectionRect(int i) const
{
    const QRectF box = boxRect();
    const qreal side = std::min<qreal>(m::panelSideColumn, box.width() / 3);
    if (i == 0)
        return QRectF(box.left(), box.top(), side, box.height());
    if (i == 2)
        return QRectF(box.right() - side, box.top(), side, box.height());
    return QRectF(box.left() + side, box.top(), box.width() - 2 * side, box.height());
}

void SummaryPanel::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal h = hairline(p);
    // the table's bottom edge
    p.fillRect(QRectF(0, 0, width(), h), c.separator);

    const QRectF box = boxRect().adjusted(h / 2, h / 2, -h / 2, -h / 2);
    p.setPen(QPen(c.panelStroke, h));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(box, m::panelRadius, m::panelRadius);
    if (!m_message.isEmpty()) {
        p.setFont(Theme::instance()->font(m::textSize));
        p.setPen(c.secondaryLabel);
        p.drawText(box.adjusted(m::panelInset, 0, -m::panelInset, 0), Qt::AlignCenter | Qt::TextWordWrap, m_message);
        return;
    }
    p.setPen(QPen(c.panelStroke, h));
    for (int i : {0, 2}) {
        const qreal x = i == 0 ? sectionRect(0).right() : sectionRect(2).left();
        p.drawLine(QPointF(x, box.top()), QPointF(x, box.bottom()));
    }
    for (int i = 0; i < 3; ++i) {
        const Section &s = m_sections[i];
        if (s.graph)
            paintGraph(p, sectionRect(i), s);
        else
            paintStats(p, sectionRect(i), s);
    }
}

void SummaryPanel::paintStats(QPainter &p, const QRectF &r, const Section &s) const
{
    const Colors &c = Theme::instance()->colors();
    const qreal h = hairline(p);
    p.setFont(Theme::instance()->font(m::textSize));
    const qreal left = r.left() + m::panelInset, right = r.right() - m::panelInset;
    qreal top = r.top();
    for (int i = 0; i < s.stats.size(); ++i) {
        const qreal rowH = i == 0 ? m::panelFirstRow : m::panelRowHeight;
        const QRectF row(left, top, right - left, rowH);
        // first row is taller: its text sits on the same baseline offset as the rows below
        const QRectF text = i == 0 ? row.adjusted(0, rowH - m::panelRowHeight, 0, 0) : row;
        p.setPen(c.label);
        p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, s.stats[i].label);
        p.setPen(s.stats[i].color.isValid() ? s.stats[i].color : c.label);
        p.drawText(text, Qt::AlignRight | Qt::AlignVCenter, s.stats[i].value);
        top += rowH;
        if (i + 1 < s.stats.size())
            p.fillRect(QRectF(left, top - h, right - left, h), c.panelStroke);
    }
}

void SummaryPanel::paintGraph(QPainter &p, const QRectF &r, const Section &s) const
{
    const Colors &c = Theme::instance()->colors();
    const qreal h = hairline(p);
    const qreal left = r.left() + m::graphInset, right = r.right() - m::graphInset;
    p.setFont(Theme::instance()->font(m::graphTitleSize, QFont::Bold));
    p.setPen(c.secondaryLabel);
    p.drawText(QRectF(left, r.top(), right - left, m::panelFirstRow - 2), Qt::AlignCenter, s.title);
    p.fillRect(QRectF(left, r.top() + m::panelFirstRow - h, right - left, h), c.panelStroke);

    const QRectF plot(left, r.top() + m::panelFirstRow + 2, right - left, r.height() - m::panelFirstRow - 4);
    size_t samples = 0;
    int capacity = 2;
    for (const GraphSeries &g : s.series)
        if (g.history) {
            samples = std::max(samples, g.history->values().size());
            capacity = std::max(capacity, g.history->capacity());
        }
    if (samples == 0) {
        p.setFont(Theme::instance()->font(m::textSize));
        p.setPen(c.tertiaryLabel);
        p.drawText(plot, Qt::AlignCenter | Qt::TextWordWrap, s.emptyText.isEmpty() ? QStringLiteral("Collecting data\u2026") : s.emptyText);
        return;
    }
    // value at sample k of series i (series align at the newest sample; stacked series add up)
    auto value = [&s, samples](int i, size_t k) {
        double v = 0;
        for (int j = s.stacked ? 0 : i; j <= i; ++j) {
            const auto &vals = s.series[j].history->values();
            const size_t missing = samples - vals.size();
            if (k >= missing)
                v += vals[k - missing];
        }
        return v;
    };
    double top = s.fixedMax;
    if (top <= 0) {
        top = 1;
        for (int i = 0; i < s.series.size(); ++i)
            for (size_t k = 0; k < samples; ++k)
                top = std::max(top, value(i, k) * 1.15);
    }
    const qreal dx = plot.width() / (capacity - 1);
    auto point = [&](size_t k, double v) {
        // newest sample at the right edge
        const qreal x = plot.right() - qreal(samples - 1 - k) * dx;
        return QPointF(x, plot.bottom() - std::clamp(v / top, 0.0, 1.0) * plot.height());
    };
    p.save();
    p.setClipRect(plot.adjusted(-1, -1, 1, 1));
    // draw the top-most stacked series first so the lower ones paint over its base
    for (int i = int(s.series.size()) - 1; i >= 0; --i) {
        QPainterPath line;
        for (size_t k = 0; k < samples; ++k) {
            const QPointF pt = point(k, value(i, k));
            k == 0 ? line.moveTo(pt) : line.lineTo(pt);
        }
        QPainterPath area = line;
        area.lineTo(point(samples - 1, 0));
        area.lineTo(point(0, 0));
        area.closeSubpath();
        QColor fill = s.series[i].color;
        fill.setAlphaF(m::graphFillOpacity);
        p.setPen(Qt::NoPen);
        p.setBrush(s.stacked ? flatten(fill, c.content) : fill);
        p.drawPath(area);
        p.setPen(QPen(s.series[i].color, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
    }
    p.restore();
}

} // namespace am
