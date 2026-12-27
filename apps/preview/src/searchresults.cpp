#include "searchresults.h"
#include "alert.h"
#include "chrome.h"
#include "overlayscroll.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTextLayout>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace shelfui;

namespace {
enum Role { PageRole = Qt::UserRole, CountRole, BeforeRole, MatchRole, AfterRole };

class ResultDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {int(t::preview_sidebarWidth), int(t::preview_resultHeight)}; }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const Theme &th = theme();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(option.rect).adjusted(t::preview_resultInset, 1, -t::preview_resultInset, -1);
        const bool on = option.state & QStyle::State_Selected;
        if (on) {
            p->setPen(Qt::NoPen);
            p->setBrush(th.capsuleActive);
            p->drawRoundedRect(box, t::preview_thumbRadius, t::preview_thumbRadius);
        }
        const QRectF in = box.adjusted(10, 6, -10, -6);
        p->setFont(uiFont(t::preview_resultTextSize, QFont::DemiBold));
        p->setPen(th.label);
        const qreal line = QFontMetricsF(p->font()).height();
        p->drawText(QRectF(in.left(), in.top(), in.width(), line), Qt::AlignLeft, ResultList::tr("Page %1").arg(index.data(PageRole).toInt() + 1));
        p->setFont(uiFont(t::preview_resultTextSize, QFont::Normal));
        p->setPen(th.secondaryLabel);
        const int n = index.data(CountRole).toInt();
        p->drawText(QRectF(in.left(), in.top(), in.width(), line), Qt::AlignRight, n == 1 ? ResultList::tr("1 match") : ResultList::tr("%1 matches").arg(n));
        // the words around it, the match in bold, two lines
        const QString before = index.data(BeforeRole).toString(), match = index.data(MatchRole).toString();
        QTextLayout text(before + match + index.data(AfterRole).toString(), p->font());
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        bold.setForeground(th.label);
        text.setFormats({{int(before.size()), int(match.size()), bold}});
        text.beginLayout();
        qreal y = line + 1;
        for (int i = 0; i < 2; ++i) {
            QTextLine l = text.createLine();
            if (!l.isValid()) break;
            l.setLineWidth(in.width());
            l.setPosition({0, y});
            y += l.height();
        }
        text.endLayout();
        text.draw(p, in.topLeft());
        p->restore();
    }
};

class SegmentButton : public CapsuleButton   // "Search Rank" / "Page Order": only the one in use has a face
{
public:
    explicit SegmentButton(const QString &text) : CapsuleButton(text, false)
    {
        setCheckable(true);
        setAutoExclusive(true);
        setFocusPolicy(Qt::NoFocus);
        setFont(uiFont(t::preview_resultTextSize, QFont::DemiBold));
        setFixedHeight(int(t::preview_resultButton));
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (isChecked() || isDown()) {
            p.setPen(Qt::NoPen);
            p.setBrush(theme().capsuleActive);
            p.drawRoundedRect(rect(), t::controlRadius, t::controlRadius);
        }
        p.setFont(font());
        p.setPen(isChecked() ? theme().label : theme().secondaryLabel);
        p.drawText(rect(), Qt::AlignCenter, text());
    }
};

class ArrowButton : public QAbstractButton
{
public:
    explicit ArrowButton(bool next, const QString &tip) : m_next(next)
    {
        setFocusPolicy(Qt::NoFocus);
        setToolTip(tip);
        setAccessibleName(tip);
        setFixedSize(int(t::preview_resultButton) + 2, int(t::preview_resultButton));
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(isDown() ? theme().capsuleActive.darker(115) : theme().capsuleActive);
        p.drawRoundedRect(rect(), t::controlRadius, t::controlRadius);
        p.setPen(QPen(isEnabled() ? theme().label : theme().tertiaryLabel, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF c = QRectF(rect()).center();
        const qreal d = m_next ? 1 : -1;
        p.drawPolyline(QPolygonF{c + QPointF(-2 * d, -4), c + QPointF(2 * d, 0), c + QPointF(-2 * d, 4)});
    }
private:
    bool m_next;
};
} // namespace

ResultList::ResultList(QWidget *parent) : QListWidget(parent)
{
    setObjectName(u"searchResults"_s);
    setItemDelegate(new ResultDelegate(this));
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    installScroll(this, [] { return theme().dark; });
    setVerticalScrollMode(ScrollPerPixel);
    setUniformItemSizes(true);
    setStyleSheet(u"QListWidget { background: transparent; border: none; }"_s);
    viewport()->setAutoFillBackground(false);
    connect(this, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *now) { if (now) Q_EMIT pageChosen(now->data(PageRole).toInt()); });
}

void ResultList::clearHits()
{
    const QSignalBlocker quiet(this);
    clear();
}

static bool comesFirst(const QListWidgetItem *a, const QListWidgetItem *b, bool byRank)
{
    const int na = a->data(CountRole).toInt(), nb = b->data(CountRole).toInt();
    if (byRank && na != nb) return na > nb;
    return a->data(PageRole).toInt() < b->data(PageRole).toInt();
}

void ResultList::add(const PdfWorker::Hit &h, int page, bool byRank)
{
    auto *item = new QListWidgetItem;
    item->setData(PageRole, page);
    item->setData(CountRole, h.count);
    item->setData(BeforeRole, h.before);
    item->setData(MatchRole, h.match);
    item->setData(AfterRole, h.after);
    item->setData(Qt::AccessibleTextRole, tr("Page %1, %2 matches").arg(page + 1).arg(h.count));
    int lo = 0, hi = count();
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (comesFirst(item, this->item(mid), byRank)) hi = mid;
        else lo = mid + 1;
    }
    const QSignalBlocker quiet(this);
    insertItem(lo, item);
}

void ResultList::sort(bool byRank)
{
    const QSignalBlocker quiet(this);
    const int page = currentItem() ? currentItem()->data(PageRole).toInt() : -1;
    QList<QListWidgetItem *> all;
    while (count()) all.append(takeItem(count() - 1));
    std::sort(all.begin(), all.end(), [byRank](auto *a, auto *b) { return comesFirst(a, b, byRank); });
    for (QListWidgetItem *i : std::as_const(all)) addItem(i);
    selectPage(page);
}

void ResultList::selectPage(int page)
{
    const QSignalBlocker quiet(this);
    for (int i = 0; i < count(); ++i)
        if (item(i)->data(PageRole).toInt() == page) { setCurrentRow(i); return; }
    setCurrentItem(nullptr);
    clearSelection();
}

int ResultList::pageAfter(int page, int step) const
{
    if (!count()) return -1;
    for (int i = 0; i < count(); ++i)
        if (item(i)->data(PageRole).toInt() == page) return item((i + step + count()) % count())->data(PageRole).toInt();
    return item(step > 0 ? 0 : count() - 1)->data(PageRole).toInt();
}

ResultBar::ResultBar(QWidget *parent) : QWidget(parent)
{
    setObjectName(u"searchBar"_s);
    setAttribute(Qt::WA_NoSystemBackground);
    setFixedHeight(int(t::preview_resultBar));
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(9, 0, 9, 6);
    l->setSpacing(8);
    const auto label = [] {
        auto *x = new QLabel;
        x->setFont(uiFont(t::preview_resultTextSize, QFont::Normal));
        return x;
    };
    m_sort = label();
    m_sort->setText(tr("Sort By:"));
    l->addWidget(m_sort);
    m_rank = new SegmentButton(tr("Search Rank"));
    m_order = new SegmentButton(tr("Page Order"));
    m_rank->setObjectName(u"sortRank"_s);
    m_order->setObjectName(u"sortOrder"_s);
    m_rank->setChecked(true);
    l->addWidget(m_rank);
    l->addWidget(m_order);
    connect(m_rank, &QAbstractButton::toggled, this, &ResultBar::sortChanged);
    l->addStretch(1);
    m_found = label();
    m_found->setObjectName(u"searchFound"_s);
    l->addWidget(m_found);
    auto *pair = new QHBoxLayout;
    pair->setSpacing(1);
    m_previous = new ArrowButton(false, tr("Previous Result"));
    m_next = new ArrowButton(true, tr("Next Result"));
    m_previous->setObjectName(u"searchPrevious"_s);
    m_next->setObjectName(u"searchNext"_s);
    connect(m_previous, &QAbstractButton::clicked, this, [this] { Q_EMIT step(-1); });
    connect(m_next, &QAbstractButton::clicked, this, [this] { Q_EMIT step(1); });
    pair->addWidget(m_previous);
    pair->addWidget(m_next);
    l->addLayout(pair);
    auto *done = new CapsuleButton(tr("Done"), false);
    done->setObjectName(u"searchDone"_s);
    done->setFocusPolicy(Qt::NoFocus);
    done->setFont(uiFont(t::preview_resultTextSize, QFont::DemiBold));
    done->setFixedHeight(int(t::preview_resultButton));
    connect(done, &QAbstractButton::clicked, this, &ResultBar::done);
    l->addWidget(done);
    applyTheme();
}

bool ResultBar::byRank() const { return m_rank->isChecked(); }

void ResultBar::setFound(int pages, bool running)
{
    m_found->setText(running && !pages ? tr("Searching\u2026") : !pages ? tr("Not found") : pages == 1 ? tr("Found on 1 page") : tr("Found on %1 pages").arg(pages));
    m_previous->setEnabled(pages > 1);
    m_next->setEnabled(pages > 1);
}

void ResultBar::applyTheme()
{
    for (QLabel *x : {m_sort, m_found}) {
        QPalette p = x->palette();
        p.setColor(QPalette::WindowText, theme().secondaryLabel);
        x->setPalette(p);
    }
    update();
}
