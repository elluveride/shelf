#pragma once
// The green traffic light's tile menu (macOS 15+), the button's side: resting on the light or holding it opens the
// menu, a plain click still does what it always did. Shared by shelf-decoration, ShelfKit's TrafficLights and the
// Qt Widgets apps, so all of them behave the same. The compositor finds the window under the pointer and shelf-shell
// draws the menu (kwin/effects/glass/tilemenu.h); outside a Shelf session nobody answers and nothing happens.
// Header only: shelf-decoration and the widget apps don't link ShelfKit.
#include "shelf_tokens.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QPointF>
#include <QTimer>

#include <functional>
#include <utility>

class TileMenuButton
{
public:
    // anchor: bottom centre of the light in window (frame) coordinates, read when the menu opens
    TileMenuButton(QObject *owner, std::function<QPointF()> anchor)
        : m_timer(new QTimer(owner))
        , m_anchor(std::move(anchor))
    {
        m_timer->setSingleShot(true);
        QObject::connect(m_timer, &QTimer::timeout, owner, [this] {
            m_shown = true;
            m_held = m_pressed;
            const QPointF p = m_anchor();
            call(QStringLiteral("RequestTileMenu"), {p.x(), p.y()});
        });
    }
    void hover(bool in)
    {
        if (in == m_hovered)
            return;
        m_hovered = in;
        if (in) {
            m_timer->start(int(shelf::tokens::tileMenu_hoverMs));
        } else {
            m_timer->stop();
            leave(false);
        }
    }
    void press()
    {
        m_pressed = true;
        m_held = false;
        m_timer->start(int(shelf::tokens::tileMenu_holdMs));
    }
    // true: the press opened the menu, so letting go is not a click
    bool release()
    {
        m_pressed = false;
        m_timer->stop();
        if (std::exchange(m_held, false))
            return true;
        leave(true);
        return false;
    }

private:
    void leave(bool now)
    {
        if (std::exchange(m_shown, false))
            call(QStringLiteral("LeaveTileMenu"), {now});
    }
    static void call(const QString &method, const QVariantList &args)
    {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/ShelfGlass"),
                                                        QStringLiteral("org.shelf.Glass"), method);
        m.setArguments(args);
        m.setAutoStartService(false);
        QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
    }
    QTimer *m_timer;
    std::function<QPointF()> m_anchor;
    bool m_hovered = false, m_pressed = false, m_shown = false, m_held = false;
};
