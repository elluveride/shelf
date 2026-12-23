#include "areawatch.h"
#include "glass.h"

#include "core/region.h"
#include "effect/effecthandler.h"
#include "wayland/subcompositor.h"
#include "wayland/surface.h"
#include "wayland_server.h"
#include "window.h"
#include "workspace.h"

namespace KWin
{

AreaWatch::AreaWatch(GlassDBus *dbus, QObject *parent)
    : QObject(parent)
    , m_dbus(dbus)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(200);
    connect(&m_soon, &QTimer::timeout, this, &AreaWatch::check);
    const auto *ws = workspace();
    connect(ws, &Workspace::stackingOrderChanged, this, &AreaWatch::later);
    connect(ws, &Workspace::currentDesktopChanged, this, &AreaWatch::later);
    connect(ws, &Workspace::windowMinimizedChanged, this, &AreaWatch::later);
    connect(ws, &Workspace::windowRemoved, this, &AreaWatch::later);
    connect(ws, &Workspace::showingDesktopChanged, this, &AreaWatch::later);
    connect(ws, &Workspace::dpmsStateChanged, this, &AreaWatch::later);
    connect(ws, &Workspace::windowAdded, this, &AreaWatch::track);
    connect(waylandServer(), &WaylandServer::lockStateChanged, this, &AreaWatch::later);
    connect(effects, &EffectsHandler::activeFullScreenEffectChanged, this, &AreaWatch::later);
    for (Window *w : ws->windows())
        track(w);
}

void AreaWatch::track(Window *w)
{
    connect(w, &Window::frameGeometryChanged, this, &AreaWatch::later);
    connect(w, &Window::hiddenChanged, this, &AreaWatch::later);
    connect(w, &Window::hiddenByShowDesktopChanged, this, &AreaWatch::later);
    connect(w, &Window::opacityChanged, this, &AreaWatch::later);
    later();
}

void AreaWatch::later()
{
    if (!m_areas.isEmpty() && !m_soon.isActive())
        m_soon.start();
}

void AreaWatch::watch(const QString &id, const RectF &area)
{
    if (area.isEmpty()) {
        m_areas.remove(id);
        return;
    }
    const bool seen = visible(area);
    m_areas.insert(id, {area, seen});
    Q_EMIT m_dbus->AreaSeen(id, seen);
}

void AreaWatch::clear() { m_areas.clear(); }

void AreaWatch::check()
{
    for (auto it = m_areas.begin(); it != m_areas.end(); ++it) {
        if (const bool seen = visible(it->rect); seen != it->seen) {
            it->seen = seen;
            Q_EMIT m_dbus->AreaSeen(it.key(), seen);
        }
    }
}

// what the surface and its subsurfaces (a browser's page) certainly hide, in global coordinates
static void addOpaque(Region &hidden, const SurfaceInterface *s, const QPointF &at)
{
    for (const RectF &r : s->opaque().rects())
        hidden += r.translated(at).roundedIn();
    for (const auto &list : {s->below(), s->above()})
        for (const SubSurfaceInterface *sub : list)
            if (sub->surface() && sub->surface()->isMapped())
                addOpaque(hidden, sub->surface(), at + sub->position());
}

bool AreaWatch::visible(const RectF &area)
{
    if (workspace()->dpmsState() != Workspace::DpmsState::On || waylandServer()->isScreenLocked())
        return false;
    if (effects->activeFullScreenEffect())   // Mission Control moves the windows aside
        return true;
    Region hidden;
    for (const Window *w : workspace()->stackingOrder()) {
        if (w->isDeleted() || !w->isShown() || !w->isOnCurrentDesktop() || !w->isOnCurrentActivity() || w->opacity() < 1 || !w->surface()
            || w->inherits("KWin::LayerShellV1Window") || !w->frameGeometry().intersects(area))
            continue;
        addOpaque(hidden, w->surface(), w->bufferGeometry().topLeft());
    }
    return !hidden.contains(area.roundedOut());
}
}
