#include "tableview.h"
#include "overlayscroll.h"

#include "appicons.h"
#include "processmodel.h"
#include "theme.h"

#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

#include <algorithm>

namespace am {

namespace {
constexpr int kTop = int(m::tableTop);   // the room between the header and the first row; it scrolls away with the rows

qreal hairline(const QPainter *p)
{
    return 1.0 / std::max<qreal>(1.0, p->device()->devicePixelRatioF());
}

bool isNumeric(const QAbstractItemModel *model, int section)
{
    return model && (model->headerData(section, Qt::Horizontal, Qt::TextAlignmentRole).value<Qt::Alignment>() & Qt::AlignRight);
}

int indentOf(const QModelIndex &index) { return qRound(index.data(DepthRole).toInt() * m::treeIndent); }
} // namespace

// ---------------------------------------------------------------- TableHeader
TableHeader::TableHeader(QWidget *parent)
    : QHeaderView(Qt::Horizontal, parent)
{
    setSectionsClickable(true);
    setSectionsMovable(true);
    setFirstSectionMovable(false);   // the name stays at the left: the icons and the spare room are its
    setHighlightSections(false);
    setSortIndicatorShown(true);
    setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    setMinimumSectionSize(qRound(m::columnPid / 2));
    setContextMenuPolicy(Qt::CustomContextMenu);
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
        const qreal one = hairline(&p);
        p.fillRect(QRectF(0, m::headerLineY, viewport()->width(), std::floor(m::headerLineHeight / one) * one), c.headerLine);
    }
    QHeaderView::paintEvent(e);
}

void TableHeader::paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const
{
    const Colors &c = Theme::instance()->colors();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const bool first = visualIndex(logicalIndex) == 0;
    const bool sorted = sortIndicatorSection() == logicalIndex && isSortIndicatorShown();
    const bool numeric = isNumeric(model(), logicalIndex);
    const qreal middle = m::headerLineY / 2 + 0.5;

    // short separator at the section's right edge
    painter->fillRect(QRectF(rect.right(), middle - m::headerSeparatorHeight / 2, 1, m::headerSeparatorHeight), c.columnSeparator);

    QRectF text(rect.left() + (first ? m::headerNameInset : m::cellLeft), 0, 0, 2 * middle);
    text.setRight(rect.right() + 1 - (sorted ? m::headerSortedRight : m::headerTextRight));
    if (sorted) {
        const QPointF ch(rect.right() + 1 - m::headerChevronRight, middle + 0.5);
        const qreal dy = sortIndicatorOrder() == Qt::DescendingOrder ? 1.5 : -1.5;
        painter->setPen(QPen(c.chevron, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolyline(QPolygonF{ch + QPointF(-3, -dy), ch + QPointF(0, dy), ch + QPointF(3, -dy)});
    }
    painter->setFont(Theme::instance()->font(m::textSize, sorted ? QFont::DemiBold : QFont::Normal));
    painter->setPen(c.label);
    const QString title = model() ? model()->headerData(logicalIndex, Qt::Horizontal).toString() : QString();
    painter->drawText(text, (numeric ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                      painter->fontMetrics().elidedText(title, Qt::ElideRight, int(text.width()) + 1));
    painter->restore();
}

// ---------------------------------------------------------------- CellDelegate
void CellDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Colors &c = Theme::instance()->colors();
    const bool lit = (option.state & QStyle::State_Selected) && (option.state & QStyle::State_Active);
    const QColor ink = lit ? c.onAccent : c.label;
    QRectF text(option.rect);
    if (index.column() == 0) {
        const qreal indent = indentOf(index);
        const QPointF middle(option.rect.left() + m::iconX + indent + m::iconSize / 2, option.rect.center().y() + 0.5);
        if (const QVariant open = index.data(ExpandedRole); open.isValid()) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(lit ? c.onAccent : c.chevron, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF at = middle - QPointF(m::iconSize / 2 + 9, 0);
            painter->drawPolyline(open.toBool() ? QPolygonF{at + QPointF(-3, -1.5), at + QPointF(0, 1.5), at + QPointF(3, -1.5)}
                                                : QPolygonF{at + QPointF(-1.5, -3), at + QPointF(1.5, 0), at + QPointF(-1.5, 3)});
            painter->restore();
        }
        if (const auto kind = ProcessIcon(index.data(IconKindRole).toInt()); kind != ProcessIcon::None) {
            // the art fills 824 of an icon's 1024 (Apple's grid); brick() is drawn to the same grid
            const qreal dpr = painter->device()->devicePixelRatioF(), cell = m::iconSize * 1024 / 824;
            const int px = qRound(cell * dpr);
            const QPixmap icon = AppIcons::instance()->pixmap(kind, index.data(IconRole).toString(), index.data(AppIdRole).toString(), px);
            if (!icon.isNull()) {
                const QPointF at = (middle - QPointF(cell / 2, cell / 2)) * dpr;
                painter->drawPixmap(QRectF(qRound(at.x()) / dpr, qRound(at.y()) / dpr, px / dpr, px / dpr), icon, icon.rect());
            }
        }
        text.setLeft(text.left() + m::nameInset + indent);
    } else {
        text.setLeft(text.left() + m::cellLeft);
    }
    text.setRight(text.right() + 1 - m::cellRight);
    painter->setPen(ink);
    const QString s = index.data(Qt::DisplayRole).toString();
    if (s.isEmpty())
        return;
    // Most cells say what others say too, and all are drawn again with every step of scrolling: laid out once
    const QFont font = Theme::instance()->font(m::textSize);
    if (m_font != font) {
        m_font = font;
        m_texts.clear();
    }
    painter->setFont(m_font);
    QStaticText *laid = m_texts.object(s);
    if (!laid) {
        laid = new QStaticText(s);
        laid->setTextFormat(Qt::PlainText);
        laid->prepare({}, m_font);
        m_texts.insert(s, laid);
    }
    const bool right = index.data(Qt::TextAlignmentRole).value<Qt::Alignment>() & Qt::AlignRight;
    const QSizeF size = laid->size();
    if (size.width() > text.width() + 1)
        painter->drawText(text, (right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, painter->fontMetrics().elidedText(s, Qt::ElideRight, int(text.width()) + 1));
    else
        painter->drawStaticText(QPointF(right ? text.right() - size.width() : text.left(), text.top() + (text.height() - size.height()) / 2 + 0.5), *laid);
}

QSize CellDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return QSize(qRound(m::columnPid), qRound(m::rowHeight));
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
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    shelfui::installScroll(this, {}, shelfui::ScrollPlace::Over);
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(QHeaderView::Interactive);
    connect(header(), &QHeaderView::sectionResized, this, &TableView::sectionResized);
    connect(AppIcons::instance(), &AppIcons::ready, viewport(), qOverload<>(&QWidget::update));
    connect(ShelfScroll::Prefs::instance(), &ShelfScroll::Prefs::changed, this, [this] {
        fitColumns();
        viewport()->update();
    });
    applyTheme();
}

void TableView::applyTheme()
{
    setPalette(Theme::instance()->palette());
    viewport()->setPalette(palette());
    header()->setPalette(palette());
    setFont(Theme::instance()->font(m::textSize));
    viewport()->update();
}

// ---- columns
void TableView::fitColumns()
{
    if (m_fitting || header()->count() == 0)
        return;
    m_fitting = true;
    int others = 0;
    for (int i = 1; i < header()->count(); ++i)
        if (!header()->isSectionHidden(i))
            others += header()->sectionSize(i);
    // where scroll bars are always there, rows end before them: the last column too
    const int spare = ShelfScroll::Prefs::instance()->always() ? qRound(m::insetRowRight) : 2;
    header()->resizeSection(0, std::max(int(m::columnNameMin), header()->viewport()->width() - others - spare));
    m_fitting = false;
}

void TableView::sectionResized(int logical, int before, int now)
{
    if (m_fitting)
        return;
    if (logical == 0) {   // what the name gains or loses is its neighbour's
        for (int v = 1; v < header()->count(); ++v) {
            const int next = header()->logicalIndex(v);
            if (header()->isSectionHidden(next))
                continue;
            m_fitting = true;
            header()->resizeSection(next, std::max(header()->minimumSectionSize(), header()->sectionSize(next) + before - now));
            m_fitting = false;
            break;
        }
    }
    fitColumns();
}

void TableView::setColumnShown(int logical, bool on)
{
    header()->setSectionHidden(logical, !on);
    fitColumns();
}

void TableView::resizeEvent(QResizeEvent *e)
{
    QTreeView::resizeEvent(e);
    fitColumns();
}

// ---- rows, kTop further down than QTreeView has them
void TableView::updateGeometries()
{
    QScrollBar *bar = verticalScrollBar();
    {
        // QTreeView's range is kTop too short: standing at the end, every refresh would push the rows there and back
        const int value = bar->value(), last = bar->maximum();
        const QSignalBlocker quiet(bar);
        QTreeView::updateGeometries();
        bar->setRange(0, last);
        bar->setValue(value);
    }
    bar->setRange(0, std::max(0, (model() ? model()->rowCount() : 0) * qRound(m::rowHeight) + kTop - viewport()->height()));
}

void TableView::scrollTo(const QModelIndex &index, ScrollHint hint)
{
    if (!index.isValid())
        return;
    const QRect row = visualRect(index.siblingAtColumn(0));
    QScrollBar *bar = verticalScrollBar();
    const int above = row.top() - (index.row() == 0 ? kTop : 0), below = row.bottom() + 1 - viewport()->height();
    if (hint == PositionAtCenter)
        bar->setValue(bar->value() + row.center().y() - viewport()->height() / 2);
    else if (above < 0 || hint == PositionAtTop)
        bar->setValue(bar->value() + above);
    else if (below > 0 || hint == PositionAtBottom)
        bar->setValue(bar->value() + below);
}

QModelIndex TableView::indexAt(const QPoint &p) const
{
    const int y = p.y() - kTop + verticalOffset();
    if (!model() || y < 0)
        return {};
    const int row = y / qRound(m::rowHeight), column = header()->logicalIndexAt(p.x());
    return row < model()->rowCount() && column >= 0 ? model()->index(row, column) : QModelIndex();
}

QRect TableView::visualRect(const QModelIndex &index) const
{
    if (!index.isValid() || header()->isSectionHidden(index.column()))
        return {};
    const int h = qRound(m::rowHeight);
    return QRect(columnViewportPosition(index.column()), index.row() * h + kTop - verticalOffset(), columnWidth(index.column()), h);
}

QRectF TableView::rowRect(int top) const
{
    const QRectF row(0, top, viewport()->width(), m::rowHeight);
    return ShelfScroll::Prefs::instance()->always() ? row.adjusted(m::insetRowLeft, 0, -m::insetRowRight, 0) : row;
}

void TableView::paintEvent(QPaintEvent *e)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(viewport());
    p.fillRect(e->rect(), c.content);
    const int h = qRound(m::rowHeight), rows = model() ? model()->rowCount() : 0;
    QStyleOptionViewItem option;
    initViewItemOption(&option);
    const int first = std::max(0, (e->rect().top() - kTop + verticalOffset()) / h);
    for (int row = first;; ++row) {
        const int top = row * h + kTop - verticalOffset();
        if (top > e->rect().bottom())
            break;
        option.rect = QRect(0, top, viewport()->width(), h);
        if (row < rows) {
            drawRow(&p, option, model()->index(row, 0));
        } else if (row % 2 == 1) {   // the stripes go on where there is nothing
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(c.alternateRow);
            const qreal r = ShelfScroll::Prefs::instance()->always() ? m::insetRowRadius : 0;
            p.drawRoundedRect(rowRect(top), r, r);
        }
    }
}

void TableView::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Colors &c = Theme::instance()->colors();
    const bool selected = selectionModel() && selectionModel()->isRowSelected(index.row(), index.parent());
    const bool active = isActiveWindow();
    if (selected || index.row() % 2 == 1) {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(!selected ? c.alternateRow : active ? c.rowSelected : c.rowSelectedInactive);
        const qreal r = ShelfScroll::Prefs::instance()->always() ? m::insetRowRadius : 0;
        painter->drawRoundedRect(rowRect(option.rect.top()), r, r);
    }
    QStyleOptionViewItem opt = option;
    opt.state.setFlag(QStyle::State_Selected, selected);
    opt.state.setFlag(QStyle::State_Active, active);
    for (int col = 0; col < header()->count(); ++col) {
        if (header()->isSectionHidden(col))
            continue;
        const QModelIndex cell = index.sibling(index.row(), col);
        opt.rect = QRect(columnViewportPosition(col), option.rect.top(), columnWidth(col), option.rect.height());
        itemDelegate()->paint(painter, opt, cell);
    }
}

// ---- All Processes, Hierarchically: the small arrow, and Left and Right
bool TableView::hitsTriangle(const QPoint &at, const QModelIndex &index) const
{
    if (!index.isValid() || index.column() != 0 || !index.data(ExpandedRole).isValid())
        return false;
    const qreal x = at.x() - columnViewportPosition(0) - indentOf(index) - m::iconX;
    return x > -18 && x < 0;
}

void TableView::mousePressEvent(QMouseEvent *e)
{
    const QModelIndex i = indexAt(e->position().toPoint());
    if (e->button() == Qt::LeftButton && hitsTriangle(e->position().toPoint(), i)) {
        Q_EMIT expandToggled(i, !i.data(ExpandedRole).toBool());
        return;
    }
    QTreeView::mousePressEvent(e);
}

void TableView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (hitsTriangle(e->position().toPoint(), indexAt(e->position().toPoint())))
        return mousePressEvent(e);
    QTreeView::mouseDoubleClickEvent(e);
}

void TableView::keyPressEvent(QKeyEvent *e)
{
    const QModelIndex i = currentIndex().siblingAtColumn(0);
    const QVariant open = i.data(ExpandedRole);
    if (open.isValid() && ((e->key() == Qt::Key_Left && open.toBool()) || (e->key() == Qt::Key_Right && !open.toBool()))) {
        Q_EMIT expandToggled(i, e->key() == Qt::Key_Right);
        return;
    }
    QTreeView::keyPressEvent(e);
}

} // namespace am
