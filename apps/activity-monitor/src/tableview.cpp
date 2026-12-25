#include "tableview.h"

#include "theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

namespace am {

namespace {
qreal hairline(const QPainter *p)
{
    return 1.0 / std::max<qreal>(1.0, p->device()->devicePixelRatioF());
}

bool isNumeric(const QAbstractItemModel *model, int section)
{
    return model && (model->headerData(section, Qt::Horizontal, Qt::TextAlignmentRole).value<Qt::Alignment>() & Qt::AlignRight);
}

// Columns start their text at the cell padding, except the first, which lines up with the window's name inset.
QRectF textRect(const QRectF &cell, bool first)
{
    const qreal left = first ? m::nameInset : m::cellPadding;
    return cell.adjusted(left, 0, -m::cellPadding, 0);
}
} // namespace

// ---------------------------------------------------------------- TableHeader
TableHeader::TableHeader(QWidget *parent)
    : QHeaderView(Qt::Horizontal, parent)
{
    setSectionsClickable(true);
    setHighlightSections(false);
    setSortIndicatorShown(true);
    setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    setMinimumSectionSize(qRound(m::columnPid / 2));
}

QSize TableHeader::sizeHint() const
{
    return QSize(QHeaderView::sizeHint().width(), qRound(m::headerHeight));
}

void TableHeader::paintEvent(QPaintEvent *e)
{
    {
        const Colors &c = Theme::instance()->colors();
        QPainter p(viewport());
        p.fillRect(viewport()->rect(), c.content);
        const qreal h = hairline(&p);
        p.fillRect(QRectF(0, height() - h, viewport()->width(), h), c.separator);
    }
    QHeaderView::paintEvent(e);
}

void TableHeader::paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const
{
    const Colors &c = Theme::instance()->colors();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const qreal h = hairline(painter);
    const bool first = visualIndex(logicalIndex) == 0;
    const bool sorted = sortIndicatorSection() == logicalIndex && isSortIndicatorShown();
    const bool numeric = isNumeric(model(), logicalIndex);

    // short separator at the section's right edge (not after the last section)
    if (visualIndex(logicalIndex) < count() - 1) {
        const qreal sepH = rect.height() * 0.4;
        painter->fillRect(QRectF(rect.right() + 1 - h, rect.center().y() - sepH / 2, h, sepH), c.columnSeparator);
    }

    QRectF text = textRect(rect, first);
    const qreal chevron = 8;
    if (sorted) {
        // chevron at the far right of the section; right-aligned titles move left to make room
        const QPointF ch(text.right() - chevron / 2, rect.center().y());
        const qreal dy = sortIndicatorOrder() == Qt::DescendingOrder ? 1.5 : -1.5;
        painter->setPen(QPen(c.secondaryLabel, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolyline(QPolygonF{ch + QPointF(-3, -dy), ch + QPointF(0, dy), ch + QPointF(3, -dy)});
        text.setRight(text.right() - chevron - m::cellPadding / 2);
    }
    painter->setFont(Theme::instance()->font(m::textSize, sorted ? QFont::DemiBold : QFont::Medium));
    painter->setPen(c.label);
    const QString title = model() ? model()->headerData(logicalIndex, Qt::Horizontal).toString() : QString();
    painter->drawText(text, (numeric ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                      painter->fontMetrics().elidedText(title, Qt::ElideRight, int(text.width())));
    painter->restore();
}

// ---------------------------------------------------------------- CellDelegate
void CellDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Colors &c = Theme::instance()->colors();
    const bool selected = option.state & QStyle::State_Selected;
    const bool active = option.state & QStyle::State_Active;
    painter->save();
    painter->setFont(Theme::instance()->font(m::textSize));
    painter->setPen(selected && active ? c.onAccent : c.label);
    const Qt::Alignment align = index.data(Qt::TextAlignmentRole).value<Qt::Alignment>();
    const QRectF text = textRect(option.rect, index.column() == 0);
    const QString s = index.data(Qt::DisplayRole).toString();
    painter->drawText(text, int(align ? align : Qt::AlignLeft | Qt::AlignVCenter),
                      painter->fontMetrics().elidedText(s, Qt::ElideRight, int(text.width())));
    painter->restore();
}

QSize CellDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    return QSize(QStyledItemDelegate::sizeHint(option, index).width(), qRound(m::rowHeight));
}

// ---------------------------------------------------------------- TableView
TableView::TableView(QWidget *parent)
    : QTreeView(parent)
{
    setHeader(new TableHeader(this));
    setAccessibleName(QStringLiteral("Processes"));
    setItemDelegate(new CellDelegate(this));
    setRootIsDecorated(false);
    setIndentation(0);
    setItemsExpandable(false);
    setUniformRowHeights(true);
    setAlternatingRowColors(true);
    setSortingEnabled(true);
    setAllColumnsShowFocus(true);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    header()->setStretchLastSection(true);
    applyTheme();
}

void TableView::applyTheme()
{
    setPalette(Theme::instance()->palette());
    viewport()->setPalette(palette());
    header()->setPalette(palette());
    setFont(Theme::instance()->font(m::textSize));
    // overlay-style scroller: thin rounded thumb, no arrows or groove (colours from the label tokens)
    const QColor thumb = Theme::instance()->colors().tertiaryLabel;
    verticalScrollBar()->setStyleSheet(QStringLiteral(
        "QScrollBar:vertical { background: transparent; width: 11px; margin: 0; }"
        "QScrollBar::handle:vertical { background: rgba(%1, %2, %3, %4); border-radius: 3px; min-height: 32px; margin: 2px 3px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
        .arg(thumb.red()).arg(thumb.green()).arg(thumb.blue()).arg(std::min(255, thumb.alpha() * 2)));
    viewport()->update();
}

void TableView::paintEvent(QPaintEvent *e)
{
    {
        QPainter p(viewport());
        p.fillRect(viewport()->rect(), Theme::instance()->colors().content);
    }
    QTreeView::paintEvent(e);
}

void TableView::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Colors &c = Theme::instance()->colors();
    const bool selected = selectionModel() && selectionModel()->isRowSelected(index.row(), index.parent());
    const bool active = isActiveWindow() && hasFocus();
    const QRectF row(0, option.rect.top(), viewport()->width(), option.rect.height());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (index.row() % 2 == 1)
        painter->fillRect(row, c.alternateRow);
    if (selected) {
        // Golden Gate selection: rounded, inset from the window edges
        const QRectF sel = row.adjusted(m::cellPadding / 2, 0, -m::cellPadding / 2, 0);
        painter->setPen(Qt::NoPen);
        painter->setBrush(active ? c.accent : c.segmentSelected);
        painter->drawRoundedRect(sel, m::panelRadius, m::panelRadius);
    }
    painter->restore();

    QStyleOptionViewItem opt = option;
    if (selected)
        opt.state |= QStyle::State_Selected;
    else
        opt.state &= ~QStyle::State_Selected;
    opt.state.setFlag(QStyle::State_Active, active);
    for (int col = 0; col < header()->count(); ++col) {
        if (header()->isSectionHidden(col))
            continue;
        const QModelIndex cell = model()->index(index.row(), col, index.parent());
        opt.rect = QRect(columnViewportPosition(col), option.rect.top(), columnWidth(col), option.rect.height());
        itemDelegate(cell)->paint(painter, opt, cell);
    }
}

} // namespace am
