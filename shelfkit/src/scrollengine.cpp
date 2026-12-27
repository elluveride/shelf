#include "scrollengine.h"

#include <QWheelEvent>
#include <QtQuick/private/qquickflickable_p.h>

#include <algorithm>

using ShelfScroll::Axis;
using ShelfScroll::Bounds;

class ScrollEngine::Frames : public QAbstractAnimation
{
public:
    Frames(Axis *h, Axis *v, QObject *parent) : QAbstractAnimation(parent), m_h(h), m_v(v) {}
    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int) override
    {
        const bool h = m_h->step(), v = m_v->step();
        if (!h && !v)
            stop();
    }

private:
    Axis *m_h, *m_v;
};

ScrollEngine::ScrollEngine(QObject *parent)
    : QObject(parent), m_h(new Axis(this)), m_v(new Axis(this)), m_frames(new Frames(m_h, m_v, this))
{
    connect(ShelfScroll::Prefs::instance(), &ShelfScroll::Prefs::changed, this, &ScrollEngine::alwaysChanged);
    const auto wake = [this] { if (m_frames->state() != QAbstractAnimation::Running) m_frames->start(); };
    m_h->wake = m_v->wake = wake;
}

ScrollEngine::~ScrollEngine() { m_frames->stop(); }

QQuickItem *ScrollEngine::flick() const { return m_flick; }

void ScrollEngine::setFlick(QQuickItem *item)
{
    auto *f = qobject_cast<QQuickFlickable *>(item);
    if (f == m_flick)
        return;
    if (m_flick) {
        m_flick->removeEventFilter(this);
        disconnect(m_flick, nullptr, m_h, nullptr);
        disconnect(m_flick, nullptr, m_v, nullptr);
    }
    m_frames->stop();
    m_flick = f;
    if (f) {
        // the place a list says it starts at can move while its rows are being made: always asked anew
        m_v->bounds = [this] {
            if (!m_flick) return Bounds{};
            const double min = m_flick->originY() - m_flick->topMargin();
            return Bounds{min, std::max(min, m_flick->originY() + m_flick->contentHeight() + m_flick->bottomMargin() - m_flick->height()), m_flick->height()};
        };
        m_h->bounds = [this] {
            if (!m_flick) return Bounds{};
            const double min = m_flick->originX() - m_flick->leftMargin();
            return Bounds{min, std::max(min, m_flick->originX() + m_flick->contentWidth() + m_flick->rightMargin() - m_flick->width()), m_flick->width()};
        };
        m_v->position = [this] { return m_flick ? m_flick->contentY() : 0; };
        m_h->position = [this] { return m_flick ? m_flick->contentX() : 0; };
        m_v->apply = [this](double y) { if (m_flick) m_flick->setContentY(y); };
        m_h->apply = [this](double x) { if (m_flick) m_flick->setContentX(x); };
        f->installEventFilter(this);
        f->setAcceptedButtons(Qt::NoButton);   // a Mac's mouse drags the bar, not the page (a finger on a touch screen still does)
        for (auto s : {&QQuickFlickable::contentYChanged, &QQuickFlickable::contentHeightChanged, &QQuickFlickable::originYChanged,
                       &QQuickFlickable::topMarginChanged, &QQuickFlickable::bottomMarginChanged})
            connect(f, s, m_v, &Axis::sync);
        for (auto s : {&QQuickFlickable::contentXChanged, &QQuickFlickable::contentWidthChanged, &QQuickFlickable::originXChanged,
                       &QQuickFlickable::leftMarginChanged, &QQuickFlickable::rightMarginChanged})
            connect(f, s, m_h, &Axis::sync);
        connect(f, &QQuickItem::heightChanged, m_v, &Axis::sync);
        connect(f, &QQuickItem::widthChanged, m_h, &Axis::sync);
        m_v->sync();
        m_h->sync();
    }
    Q_EMIT flickChanged();
}

bool ScrollEngine::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() != QEvent::Wheel || o != m_flick)
        return false;
    auto *w = static_cast<QWheelEvent *>(e);
    const bool on = m_flick->isInteractive();
    w->setAccepted(on && m_wheel.handle(w, m_h, m_v));
    return true;   // never Qt's own way of scrolling as well
}
