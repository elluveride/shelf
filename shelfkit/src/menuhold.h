#pragma once
#include "shelfkit_export.h"

#include <QPointF>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

// Press, drag, release in a menu inside a window: the button that opened it is still down, and until it is let go every move
// goes to what it went down on. While `active`, those moves come here instead (so they don't start a drag there either).
class SHELFKIT_EXPORT MenuHold : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *item MEMBER m_item)      // anything in the window
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    using QObject::QObject;
    bool active() const { return m_active; }
    void setActive(bool on);

Q_SIGNALS:
    void activeChanged();
    void moved(QPointF scene);
    void released(QPointF scene);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void letGo();
    QPointer<QQuickItem> m_item;
    QPointer<QQuickWindow> m_window;
    bool m_active = false;
};
