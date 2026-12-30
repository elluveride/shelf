#include "splitview.h"

#include "profile.h"
#include "terminalview.h"

#include <QApplication>
#include <QPainter>
#include <QVBoxLayout>

namespace {

// A hairline to look at, wide enough to take hold of
class Handle : public QSplitterHandle
{
public:
    using QSplitterHandle::QSplitterHandle;
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);   // as see-through as the panes, not twice
        p.fillRect(rect(), palette().color(QPalette::Window));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        const QRect r = rect();
        p.fillRect(orientation() == Qt::Horizontal ? QRect(r.center().x(), 0, 1, r.height()) : QRect(0, r.center().y(), r.width(), 1),
                   Profile::instance()->separator());
    }
};

class Splitter : public QSplitter
{
public:
    Splitter(Qt::Orientation o, QWidget *parent = nullptr) : QSplitter(o, parent)
    {
        setChildrenCollapsible(false);
        setHandleWidth(5);
    }
protected:
    QSplitterHandle *createHandle() override { return new Handle(orientation(), this); }
};

void collect(QWidget *w, QList<TerminalView *> *out)
{
    if (auto *v = qobject_cast<TerminalView *>(w))
        out->append(v);
    else if (auto *s = qobject_cast<QSplitter *>(w))
        for (int i = 0; i < s->count(); ++i)
            collect(s->widget(i), out);
}

} // namespace

SplitView::SplitView(TerminalView *first, QWidget *parent)
    : QWidget(parent)
    , m_root(new Splitter(Qt::Horizontal, this))
    , m_current(first)
{
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(m_root);
    m_root->addWidget(first);
    setFocusPolicy(Qt::StrongFocus);
    // a click into a terminal, or Tab: that one is it from now on
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        for (QWidget *w = now; w; w = w->parentWidget())
            if (auto *v = qobject_cast<TerminalView *>(w)) {
                if (v != m_current && isAncestorOf(v)) {
                    m_current = v;
                    Q_EMIT currentChanged();
                }
                return;
            }
    });
}

void SplitView::focusInEvent(QFocusEvent *)
{
    if (m_current)
        m_current->setFocus();
}

QList<TerminalView *> SplitView::views() const
{
    QList<TerminalView *> out;
    collect(m_root, &out);
    return out;
}

void SplitView::setCurrent(TerminalView *view)
{
    if (!view)
        return;
    const bool other = view != m_current;
    m_current = view;
    view->setFocus();
    if (other)
        Q_EMIT currentChanged();
}

void SplitView::split(TerminalView *added, Qt::Orientation direction)
{
    auto *in = qobject_cast<QSplitter *>(m_current ? m_current->parentWidget() : nullptr);
    if (!in)
        in = m_root;
    const int at = m_current ? in->indexOf(m_current) : in->count() - 1;
    if (in->count() == 1)
        in->setOrientation(direction);
    QList<int> sizes = in->sizes();
    if (in->orientation() == direction) {
        const int room = sizes.value(at) - in->handleWidth();
        in->insertWidget(at + 1, added);
        sizes[at] = room / 2;
        sizes.insert(at + 1, room - room / 2);
        in->setSizes(sizes);
    } else {
        auto *inner = new Splitter(direction);
        TerminalView *old = m_current;
        in->replaceWidget(at, inner);
        inner->addWidget(old);
        inner->addWidget(added);
        old->show();
        inner->show();
        in->setSizes(sizes);
        inner->setSizes({1000, 1000});
    }
    added->show();
    setCurrent(added);
}

void SplitView::take(TerminalView *view)
{
    const QList<TerminalView *> all = views();
    const int i = all.indexOf(view);
    if (i < 0 || all.size() < 2)
        return;
    TerminalView *next = all.at(i ? i - 1 : 1);
    auto *in = qobject_cast<QSplitter *>(view->parentWidget());
    view->hide();
    view->setParent(nullptr);
    // a splitter with a single thing in it is none: that thing moves up
    while (in && in != m_root && in->count() == 1) {
        auto *up = qobject_cast<QSplitter *>(in->parentWidget());
        QWidget *only = in->widget(0);
        const QList<int> sizes = up->sizes();
        up->replaceWidget(up->indexOf(in), only);
        only->show();
        up->setSizes(sizes);
        in->setParent(nullptr);
        in->deleteLater();
        in = up;
    }
    const bool was = m_current == view || !m_current;
    if (was)
        setCurrent(next);
}

void SplitView::step(int by)
{
    const QList<TerminalView *> all = views();
    const int i = all.indexOf(m_current);
    if (all.size() > 1)
        setCurrent(all.at((i + by + all.size()) % all.size()));
}
