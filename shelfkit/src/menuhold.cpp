#include "menuhold.h"

#include <QGuiApplication>
#include <QMouseEvent>

void MenuHold::setActive(bool on)
{
    if (on == m_active)
        return;
    m_active = on;
    letGo();
    if (on && m_item && m_item->window() && QGuiApplication::mouseButtons() != Qt::NoButton) {
        m_window = m_item->window();
        m_window->installEventFilter(this);
    }
    Q_EMIT activeChanged();
}

void MenuHold::letGo()
{
    if (m_window)
        m_window->removeEventFilter(this);
    m_window.clear();
}

bool MenuHold::eventFilter(QObject *, QEvent *e)
{
    if (e->type() == QEvent::MouseMove) {
        Q_EMIT moved(static_cast<QMouseEvent *>(e)->scenePosition());
        return true;
    }
    if (e->type() == QEvent::MouseButtonRelease) {
        letGo();
        Q_EMIT released(static_cast<QMouseEvent *>(e)->scenePosition());
    }
    return false;   // what was pressed has to hear that it was let go
}
