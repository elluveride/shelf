#include "swipearea.h"

#include "shelf_tokens.h"

#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace t = shelf::tokens;

SwipeArea::SwipeArea(QQuickItem *parent)
    : QQuickItem(parent)
{
    m_lost.setSingleShot(true);
    m_lost.setInterval(5000);
    connect(&m_lost, &QTimer::timeout, this, [this] { end(false); });
}

void SwipeArea::end(bool go)
{
    m_lost.stop();
    if (std::exchange(m_state, State::Not) == State::Turning)
        Q_EMIT ended(go);
}

void SwipeArea::itemChange(ItemChange change, const ItemChangeData &data)
{
    if (change == ItemVisibleHasChanged && !data.boolValue)
        end(false);
    QQuickItem::itemChange(change, data);
}

void SwipeArea::wheelEvent(QWheelEvent *e)
{
    e->ignore();
    if (e->phase() == Qt::NoScrollPhase || !e->hasPixelDelta() && e->phase() == Qt::ScrollUpdate)
        return;
    if (e->phase() == Qt::ScrollBegin) {
        end(false);
        m_state = e->modifiers() ? State::Not : State::Open;
        m_sum = {};
    }
    const QPointF d = e->pixelDelta();
    if (m_state == State::Open) {
        m_sum += d;
        if (std::hypot(m_sum.x(), m_sum.y()) >= t::swipe_slop) {
            m_way = m_sum.x() > 0 ? 1 : -1;
            const bool sideways = std::abs(m_sum.x()) > 2 * std::abs(m_sum.y());
            if (sideways && (m_way > 0 ? m_canGoBack : m_canGoForward)) {
                m_state = State::Turning;
                m_by = m_speed = 0;
                m_last = e->timestamp();
                Q_EMIT started(m_way);
            } else {
                m_state = State::Not;
            }
        }
    } else if (m_state == State::Turning && d.x() != 0) {
        m_by += d.x();
        if (const double ms = double(e->timestamp()) - double(m_last); ms > 0) {
            const double keep = std::exp(-ms / 30);   // the last 30 ms or so, as ShelfScroll::Axis
            m_speed = m_speed * keep + d.x() / ms * (1 - keep);
        }
        m_last = e->timestamp();
        Q_EMIT moved(m_way * std::clamp(m_way * m_by, 0.0, width()));
    }
    if (m_state == State::Turning) {
        m_lost.start();
        e->accept();
    }
    if (e->phase() == Qt::ScrollEnd) {
        const double speed = double(e->timestamp()) - double(m_last) > 80 ? 0 : m_way * m_speed;   // they rested before they let go
        end(speed > t::swipe_flick || (speed > -t::swipe_flick && m_way * m_by > width() * t::swipe_commit));
    }
}
