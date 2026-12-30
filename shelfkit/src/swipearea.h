#pragma once
#include "shelfkit_export.h"

#include <QQmlEngine>
#include <QQuickItem>
#include <QTimer>

// Two fingers sideways on a touchpad, as "swipe between pages" on a Mac: right = back, left = forward (the page goes with the
// fingers, whichever way scrolling is set). Lies around the pages, so it only gets what nothing inside scrolls with: a strip or a
// wide list under the pointer keeps its own sideways scrolling, and what began as up or down never turns the page. A wheel, also
// one that tilts, does nothing here. SwipePages.qml draws it.
class SHELFKIT_EXPORT SwipeArea : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool canGoBack MEMBER m_canGoBack NOTIFY canGoChanged)
    Q_PROPERTY(bool canGoForward MEMBER m_canGoForward NOTIFY canGoChanged)

public:
    explicit SwipeArea(QQuickItem *parent = nullptr);

Q_SIGNALS:
    void canGoChanged();
    void started(int way);      // 1 = back, -1 = forward
    void moved(qreal by);       // px since the start, never past it the other way
    void ended(bool go);

protected:
    void wheelEvent(QWheelEvent *e) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    enum class State { Open, Turning, Not };
    void end(bool go);
    State m_state = State::Not;
    bool m_canGoBack = false, m_canGoForward = false;
    int m_way = 0;
    QPointF m_sum;
    qreal m_by = 0, m_speed = 0;
    quint64 m_last = 0;
    QTimer m_lost;   // the end of a gesture can get lost (the pointer's window went away)
};
