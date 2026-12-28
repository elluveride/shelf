#include "pagelist.h"
#include "chrome.h"
#include "theme.h"

#include <QDrag>
#include <QDropEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QTimer>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace shelfui;

static const QString kMime = u"application/x-shelf-preview-pages"_s;

PageList::PageList(QWidget *parent) : QListWidget(parent)
{
    setViewMode(QListView::IconMode);
    setFlow(QListView::TopToBottom);
    setWrapping(false);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setIconSize(ThumbnailDelegate::thumbnailSize());
    setGridSize(ThumbnailDelegate::cellSize());
    setTextElideMode(Qt::ElideNone);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setItemDelegate(new ThumbnailDelegate(this));
    setStyleSheet(u"QListWidget { background: transparent; border: none; }"_s);
    viewport()->setAutoFillBackground(false);
    setDropIndicatorShown(false);
    setArrangeable(false);
}

void PageList::setArrangeable(bool on)
{
    setSelectionMode(on ? ExtendedSelection : SingleSelection);
    setDragEnabled(on);
    setAcceptDrops(on);
    viewport()->setAcceptDrops(on);
    setAutoScroll(true);
}

QList<int> PageList::selectedRows() const
{
    QList<int> rows;
    for (const QModelIndex &i : selectionModel()->selectedIndexes()) rows.append(i.row());
    std::sort(rows.begin(), rows.end());
    return rows;
}

int PageList::insertionRow(const QPoint &pos) const
{
    for (int i = 0; i < count(); ++i)
        if (pos.y() < visualItemRect(item(i)).center().y()) return i;
    return count();
}

void PageList::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && dragEnabled()) {
        Q_EMIT removeRequested(selectedRows());
        return;
    }
    QListWidget::keyPressEvent(e);
}

void PageList::startDrag(Qt::DropActions)
{
    m_dragged = selectedRows();
    if (m_dragged.isEmpty()) return;
    auto *data = new QMimeData;
    data->setData(kMime, {});
    auto *drag = new QDrag(this);
    drag->setMimeData(data);
    const QPixmap pm = item(m_dragged.first())->data(Qt::UserRole).value<QPixmap>();
    if (!pm.isNull()) {
        QPixmap ghost(pm.size());
        ghost.setDevicePixelRatio(pm.devicePixelRatio());
        ghost.fill(Qt::transparent);
        QPainter p(&ghost);
        p.setOpacity(0.7);
        p.drawPixmap(0, 0, pm);
        p.end();
        drag->setPixmap(ghost);
        drag->setHotSpot((QSizeF(pm.size()) / pm.devicePixelRatio() / 2).toSize().isEmpty() ? QPoint() : QPoint(int(pm.width() / pm.devicePixelRatio() / 2), 20));
    }
    drag->exec(Qt::MoveAction);
    m_dragged.clear();
    m_drop = -1;
    viewport()->update();
}

bool PageList::ownPages(const QDropEvent *e) const { return e->source() == this && e->mimeData()->hasFormat(kMime); }

static QStringList filesIn(const QMimeData *data)
{
    QStringList files;
    for (const QUrl &u : data->urls())
        if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile()) files << u.toLocalFile();
    return files;
}

// Its own pages move; files from Finder become pages
void PageList::dragEnterEvent(QDragEnterEvent *e)
{
    if (ownPages(e)) { e->acceptProposedAction(); return; }
    if (filesIn(e->mimeData()).isEmpty()) { e->ignore(); return; }
    e->setDropAction(Qt::CopyAction);
    e->accept();
}

void PageList::dragMoveEvent(QDragMoveEvent *e)
{
    const bool own = ownPages(e);
    if (!own && !e->mimeData()->hasUrls()) { e->ignore(); return; }
    QListWidget::dragMoveEvent(e);   // scrolls at the edges
    m_drop = insertionRow(e->position().toPoint());
    e->setDropAction(own ? Qt::MoveAction : Qt::CopyAction);
    e->accept();
    viewport()->update();
}

void PageList::dragLeaveEvent(QDragLeaveEvent *e)
{
    m_drop = -1;
    viewport()->update();
    QListWidget::dragLeaveEvent(e);
}

void PageList::dropEvent(QDropEvent *e)
{
    const int before = insertionRow(e->position().toPoint());
    m_drop = -1;
    stopAutoScroll();
    setState(NoState);
    viewport()->update();
    if (!ownPages(e)) {
        const QStringList files = filesIn(e->mimeData());
        if (files.isEmpty()) { e->ignore(); return; }
        e->setDropAction(Qt::CopyAction);
        e->accept();
        // after the drop is over: a question may follow, and Finder waits for the answer to its drag
        QTimer::singleShot(0, this, [this, files, before] { Q_EMIT filesDropped(files, before); });
        return;
    }
    if (m_dragged.isEmpty()) { e->ignore(); return; }
    e->setDropAction(Qt::MoveAction);
    e->accept();
    Q_EMIT moveRequested(m_dragged, before);
}

void PageList::paintEvent(QPaintEvent *e)
{
    QListWidget::paintEvent(e);
    if (m_drop < 0 || !count()) return;
    const QRect r = visualItemRect(item(std::min(m_drop, count() - 1)));
    const int y = m_drop < count() ? r.top() : r.bottom();
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(theme().accent);
    p.drawRoundedRect(QRectF(t::preview_thumbInset, std::max(0, y - 1), viewport()->width() - 2 * t::preview_thumbInset, 3), 1.5, 1.5);
}
