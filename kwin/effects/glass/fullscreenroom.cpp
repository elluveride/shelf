#include "fullscreenroom.h"

#include "shelf_tokens.h"

#include "core/output.h"
#include "input.h"
#include "main.h"
#include "pointer_input.h"
#include "wayland/surface.h"
#include "wayland_server.h"
#include "window.h"
#include "workspace.h"
#include "x11window.h"

#include <KConfigGroup>
#include <KDesktopFile>

#include <QStandardPaths>

namespace KWin
{
using FullScreenRule::Answer;

FullScreenRoom::FullScreenRoom(QObject *parent)
    : QObject(parent)
    , X11EventFilter(XCB_CONFIGURE_REQUEST)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(int(shelf::tokens::fullScreenBar_settleMs));
    connect(&m_settle, &QTimer::timeout, this, &FullScreenRoom::settle);
    m_held.setSingleShot(true);
    m_held.setInterval(int(shelf::tokens::fullScreenBar_heldMs));
    connect(&m_held, &QTimer::timeout, this, [this] {
        const auto *pointer = input()->pointer();
        Window *w = workspace()->activeWindow();
        // with a button down it is a drag (Blender's number fields), not a game
        if (m_on && w && takes(w) && w->isFullScreen() && pointer->isConstrained() && !pointer->areButtonsPressed())
            giveWhole(w);
    });
    m_gone.setSingleShot(true);
    m_gone.setInterval(int(shelf::tokens::fullScreenBar_shellGoneMs));
    connect(&m_gone, &QTimer::timeout, this, [this] { setOn(false); });

    // windowCreated comes before the first size is sent, so an app that starts in full screen gets the right one at once
    connect(waylandServer(), &WaylandServer::windowCreated, this, &FullScreenRoom::adopt);
    connect(workspace(), &Workspace::windowAdded, this, &FullScreenRoom::adopt);
    for (Window *w : workspace()->windows())
        adopt(w);
}

void FullScreenRoom::adopt(Window *w)
{
    if (w->property("_shelfRoom").toBool() || w->inherits("KWin::LayerShellV1Window") || w->isPopupWindow() || w->isUnmanaged())
        return;
    w->setProperty("_shelfRoom", true);
    const bool x11 = w->inherits("KWin::X11Window");
    if (x11)
        connect(w, &Window::frameGeometryChanged, this, [this, w] { filled(w); });
    else
        connect(w, &Window::frameGeometryAboutToChange, this, [this, w] { filled(w); });
    connect(w, &Window::frameGeometryChanged, this, [this, w] {
        if (m_on && w->isFullScreen()) {
            m_settle.start();
            Q_EMIT changed();
        }
    });
    connect(w, &Window::fullScreenChanged, this, [this, w, x11] {
        if (!w->isRequestedFullScreen())
            m_stays.remove(w);
        else if (x11)   // it had this size already
            filled(w);
        m_settle.start();
        Q_EMIT changed();
    });
    connect(w, &Window::closed, this, [this, w] { m_stays.remove(w); });
    connect(w, &QObject::destroyed, this, [this, w] { m_stays.remove(w); });
    if (x11)   // KWin has handled an X11 window's first request already
        filled(w);
}

bool FullScreenRoom::takes(const Window *w) const
{
    return !w->isDeleted() && w->isNormalWindow() && !w->skipSwitcher() && w->moveResizeOutput();
}

bool FullScreenRoom::isGame(const Window *w)
{
    if (w->surface() && w->surface()->contentType() == ContentType::Game)
        return true;
    const QString app = w->desktopFileName().isEmpty() ? w->resourceClass() : w->desktopFileName();
    if (app.startsWith(u"steam_app_") || app == u"gamescope")
        return true;
    static QHash<QString, bool> known;
    auto it = known.constFind(app);
    if (it == known.constEnd()) {
        const QString file = app.isEmpty() || app.contains(u'/') ? QString()
            : QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"applications/" + app + u".desktop");
        it = known.insert(app, !file.isEmpty() && KDesktopFile(file).desktopGroup().readXdgListEntry("Categories").contains(u"Game"));
    }
    return *it;
}

QRectF FullScreenRoom::outputOf(const Window *w)
{
    return workspace()->clientArea(FullScreenArea, w, w->moveResizeOutput());
}

QRectF FullScreenRoom::roomOn(const LogicalOutput *o)
{
    return FullScreenRule::room(o->geometryF(), shelf::tokens::menuBarHeight, o->scale());
}

void FullScreenRoom::filled(Window *w)
{
    if (!m_on || !w->isRequestedFullScreen() || !takes(w))
        return;
    auto &stay = m_stays[w];
    if (!stay.whole && isGame(w))
        stay.whole = true;
    const QRectF under = roomOn(w->moveResizeOutput());
    switch (stay.filled(w->moveResizeGeometry(), outputOf(w), under, w->minSize())) {
    case Answer::Fit:
        w->moveResize(under);
        break;
    case Answer::Whole:
    case Answer::Leave:
        break;
    }
}

bool FullScreenRoom::event(xcb_generic_event_t *e)
{
    const auto *ask = reinterpret_cast<xcb_configure_request_event_t *>(e);
    if (!m_on || !(ask->value_mask & XCB_CONFIG_WINDOW_HEIGHT))
        return false;
    Window *w = workspace()->findClient(ask->window);
    if (const auto it = m_stays.constFind(w); w && it != m_stays.constEnd() && !it->whole && w->isFullScreen()
        && ask->height / kwinApp()->xwaylandScale() >= it->room.height() + 1)
        giveWhole(w);
    return false;
}

void FullScreenRoom::settle()
{
    if (!m_on)
        return;
    for (Window *w : workspace()->windows()) {
        const auto it = m_stays.find(w);
        if (it == m_stays.end() || !w->isFullScreen() || !takes(w))
            continue;
        // An X11 game with a resolution of its own: Xwayland stretches it over the whole display whatever the window's size is
        const QSizeF content = w->inherits("KWin::X11Window") && w->surface() ? w->surface()->size() : QSizeF();
        if ((!it->whole && isGame(w)) || it->settled(w->frameGeometry(), content) == Answer::Whole)
            giveWhole(w);
    }
}

void FullScreenRoom::giveWhole(Window *w)
{
    m_stays[w].whole = true;
    w->moveResize(outputOf(w));
}

bool FullScreenRoom::stays(const LogicalOutput *o) const
{
    if (!m_on)
        return false;
    const double top = roomOn(o).top();
    for (const Window *w : workspace()->windows())
        if (w->isFullScreen() && takes(w) && w->isShown() && w->isOnCurrentDesktop() && w->output() == o && w->frameGeometry().top() > top - 1)
            return true;
    return false;
}

void FullScreenRoom::shellGone()
{
    if (m_on)
        m_gone.start();
}

void FullScreenRoom::setOn(bool on)
{
    m_gone.stop();
    if (on == m_on)
        return;
    m_on = on;
    const auto was = std::exchange(m_stays, {});
    for (Window *w : workspace()->windows()) {
        if (!w->isRequestedFullScreen() || !takes(w))
            continue;
        if (on)
            filled(w);
        else if (const auto it = was.constFind(w); it != was.constEnd() && FullScreenRule::same(w->moveResizeGeometry(), it->room))
            w->moveResize(outputOf(w));
    }
    Q_EMIT changed();
}
}
