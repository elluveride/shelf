// SPDX-License-Identifier: GPL-2.0-or-later
#include "genie.h"

#include <core/output.h>
#include <effect/effecthandler.h>
#include <scene/scene.h>

#include <KConfigGroup>

using namespace std::chrono_literals;
namespace G = shelf::genie;

namespace KWin
{

// Two outputs repaint the same flight on their own clocks: time only ever moves forward.
void ShelfGenieEffect::Animation::advance(std::chrono::nanoseconds presentation)
{
    if (last && presentation <= *last)
        return;
    if (last && duration.count() > 0)
        progress = std::clamp(progress + direction * double((presentation - *last).count()) / double(duration.count()), 0.0, 1.0);
    last = presentation;
}

ShelfGenieEffect::ShelfGenieEffect()
{
    reconfigure(ReconfigureAll);
    connect(effects, &EffectsHandler::windowAdded, this, &ShelfGenieEffect::windowAdded);
    connect(effects, &EffectsHandler::windowClosed, this, &ShelfGenieEffect::windowClosed);
    connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *w) {
        m_animations.remove(w);
    });
    // Shift-click minimise = slow motion; the click that minimises moves/presses the pointer, so the last pointer
    // event carries the modifiers.
    connect(effects, &EffectsHandler::mouseChanged, this,
            [this](const QPointF &, const QPointF &, Qt::MouseButtons, Qt::MouseButtons, Qt::KeyboardModifiers mods,
                   Qt::KeyboardModifiers) {
                m_modifiers = mods;
            });
    const auto windows = effects->stackingOrder();
    for (EffectWindow *w : windows)
        windowAdded(w);
    setVertexSnappingMode(RenderGeometry::VertexSnappingMode::None);
}

bool ShelfGenieEffect::supported()
{
    return OffscreenEffect::supported() && effects->animationsSupported() && !qEnvironmentVariableIsSet("SHELF_SAFE_MODE");   // startshelf --safe
}

void ShelfGenieEffect::reconfigure(ReconfigureFlags)
{
    const KConfigGroup cfg(effects->config(), QStringLiteral("Effect-shelf-genie"));
    m_mode = cfg.readEntry("Mode", QStringLiteral("genie")) == QLatin1String("scale") ? Mode::Scale : Mode::Genie;
    m_duration = animationTime(std::chrono::milliseconds(cfg.readEntry("Duration", 500)));
    m_scaleDuration = animationTime(std::chrono::milliseconds(cfg.readEntry("ScaleDuration", 300)));
    m_slowMotion = std::max(1.0, cfg.readEntry("SlowMotionFactor", 10.0));
    m_slotFraction = std::clamp(cfg.readEntry("SlotFraction", 0.79), 0.05, 1.0);
    m_columns = std::clamp(cfg.readEntry("Columns", 8), 1, 64);
    m_subRows = std::clamp(cfg.readEntry("SubRows", 4), 1, 32);
}

void ShelfGenieEffect::windowAdded(EffectWindow *w)
{
    connect(w, &EffectWindow::minimizedChanged, this, [this, w]() {
        start(w, w->isMinimized());
    });
}

void ShelfGenieEffect::start(EffectWindow *w, bool minimize)
{
    // shelf-glass minimises windows "instantly" (Mission Control, reveal) by claiming the full-screen role around
    // the state change, like KWin's own minimise effects expect.
    // A window on another Space isn't painted, so its flight would never advance or end.
    if (effects->activeFullScreenEffect() || w->isDeleted() || !w->isOnCurrentDesktop() || !w->isOnCurrentActivity()) {
        stop(w);
        return;
    }
    if (auto it = m_animations.find(w); it != m_animations.end()) {
        // Turn around where it is, back along the same funnel. (Before its first frame that is the very start, so a
        // minimise undone at once shows nothing instead of jumping into the Dock and coming back out.)
        // It goes on from the picture that is on the screen: the change of state itself keeps KWin busy for some frames, and
        // counting that time (in either direction) made the window jump. The clock starts anew with the next frame.
        it->last.reset();
        it->direction = minimize ? 1 : -1;
    } else {
        Animation &a = m_animations[w];
        target(w, a.slot, a.edge);
        a.visibleRef = EffectWindowVisibleRef(w, EffectWindow::PAINT_DISABLED_BY_MINIMIZE);
        a.direction = minimize ? 1 : -1;
        a.progress = minimize ? 0 : 1;
        const auto base = m_mode == Mode::Scale ? m_scaleDuration : m_duration;
        const bool slow = m_modifiers & Qt::ShiftModifier;
        a.duration = std::chrono::milliseconds(slow ? qint64(base.count() * m_slowMotion) : base.count());
        a.lastPainted = std::chrono::steady_clock::now();
        a.bounds = w->expandedGeometry().united(RectF(a.slot.x, a.slot.y, a.slot.width, a.slot.height)).adjusted(-2, -2, 2, 2);
        redirect(w);
    }
    // KWin's scale effect must not play its close zoom on top if the window is closed on the way into the Dock.
    w->setData(WindowClosedGrabRole, minimize ? QVariant::fromValue(static_cast<void *>(this)) : QVariant());
    effects->addRepaint(m_animations[w].bounds);
}

// Closed mid-flight: on the way into the Dock it finishes the trip (its last contents stay); on the way out the
// flight ends and the normal close animation takes over.
void ShelfGenieEffect::windowClosed(EffectWindow *w)
{
    const auto it = m_animations.find(w);
    if (it == m_animations.end())
        return;
    if (it->direction > 0)
        it->deletedRef = EffectWindowDeletedRef(w);
    else
        stop(w);
}

void ShelfGenieEffect::stop(EffectWindow *w)
{
    const auto it = m_animations.find(w);
    if (it == m_animations.end())
        return;
    // Out of the hash first: dropping the last reference to a closed window deletes it (-> windowDeleted).
    const Animation a = *it;
    m_animations.erase(it);
    unredirect(w);
    if (!w->isDeleted())
        w->setData(WindowClosedGrabRole, QVariant());
    effects->addRepaint(a.bounds);
}

void ShelfGenieEffect::prePaintScreen(ScreenPrePaintData &data)
{
    // Only on screens the flight touches: the mask makes KWin (and shelf-glass's backdrop cache) redo the whole screen.
    const RectF screen = data.screen ? RectF(data.screen->geometry()) : RectF();
    for (const Animation &a : std::as_const(m_animations)) {
        if (screen.isEmpty() || a.bounds.intersects(screen)) {
            data.mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS;
            break;
        }
    }
    effects->prePaintScreen(data);
}

void ShelfGenieEffect::prePaintWindow(RenderView *view, EffectWindow *w, WindowPrePaintData &data)
{
    auto it = m_animations.find(w);
    if (it != m_animations.end()) {
        it->advance(view->nextPresentationTimestamp());
        it->lastPainted = std::chrono::steady_clock::now();
        data.setTransformed();
    }
    effects->prePaintWindow(view, w, data);
}

void ShelfGenieEffect::postPaintScreen()
{
    const auto now = std::chrono::steady_clock::now();
    QList<EffectWindow *> ended;
    for (auto it = m_animations.cbegin(); it != m_animations.cend(); ++it) {
        // also ends a flight nobody paints any more (its Space was left, its screen went away): it would hold the
        // effect active, repainting forever
        if (it->done() || !it.key()->isOnCurrentDesktop() || now - it->lastPainted > 1s)
            ended.append(it.key());
        else
            effects->addRepaint(it->bounds);
    }
    for (EffectWindow *w : std::as_const(ended))
        stop(w);
    effects->postPaintScreen();
}

bool ShelfGenieEffect::isActive() const
{
    return !m_animations.isEmpty();
}

void ShelfGenieEffect::target(EffectWindow *w, G::Rect &slot, G::Edge &edge) const
{
    const RectF ig = w->iconGeometry();
    // Dev hook (tools/dev genie comparison): force the tile, e.g. the one in the macOS reference recording.
    static const QList<double> forced = [] {
        QList<double> v;
        for (const QString &p : qEnvironmentVariable("SHELF_GENIE_ICON").split(u',', Qt::SkipEmptyParts))
            v << p.toDouble();
        return v.size() == 4 ? v : QList<double>{};
    }();
    QPointF c;
    if (ig.isValid() && ig.width() > 0 && ig.height() > 0) {
        slot = {ig.x(), ig.y(), ig.width(), ig.height()};
        c = ig.center();
    } else {
        const RectF s = effects->clientArea(ScreenArea, w);
        slot = {s.x() + s.width() / 2 - 24, s.y() + s.height() - 52, 48, 48};
        c = QPointF(slot.x + 24, slot.y + 24);
    }
    // The tile sits on the Dock's screen edge: point the funnel at the nearest one.
    const RectF s = effects->clientArea(ScreenArea, c.toPoint());
    const double dl = c.x() - s.x(), dr = s.x() + s.width() - c.x();
    const double dt = c.y() - s.y(), db = s.y() + s.height() - c.y();
    edge = G::Edge::Bottom;
    double best = db;
    if (dl < best) { best = dl; edge = G::Edge::Left; }
    if (dr < best) { best = dr; edge = G::Edge::Right; }
    if (dt < best) { edge = G::Edge::Top; }
    if (m_mode == Mode::Scale)
        return;   // shrinks into the tile itself

    // The slot isn't the whole tile: it is as wide as the icon art and runs from the tile's inner side to the screen
    // edge (35 x 55 pt, ending exactly at the bottom of the screen, in Salaja's recording), so the window disappears
    // behind the Dock instead of stopping in the middle of it.
    const double right = s.x() + s.width(), bottom = s.y() + s.height();
    if (edge == G::Edge::Bottom || edge == G::Edge::Top) {
        slot.x += slot.width * (1 - m_slotFraction) / 2;
        slot.width *= m_slotFraction;
        const double inner = edge == G::Edge::Top ? slot.y + slot.height : slot.y;
        slot.y = edge == G::Edge::Top ? s.y() : inner;
        slot.height = std::max(1.0, edge == G::Edge::Top ? inner - s.y() : bottom - inner);
    } else {
        slot.y += slot.height * (1 - m_slotFraction) / 2;
        slot.height *= m_slotFraction;
        const double inner = edge == G::Edge::Left ? slot.x + slot.width : slot.x;
        slot.x = edge == G::Edge::Left ? s.x() : inner;
        slot.width = std::max(1.0, edge == G::Edge::Left ? inner - s.x() : right - inner);
    }
    if (!forced.isEmpty())
        slot = {forced[0], forced[1], forced[2], forced[3]};
}

void ShelfGenieEffect::apply(EffectWindow *w, int, WindowPaintData &, WindowQuadList &quads)
{
    const auto it = m_animations.constFind(w);
    if (it == m_animations.constEnd())
        return;
    if (m_mode == Mode::Scale)
        applyScale(w, *it, quads);
    else
        applyGenie(w, *it, quads);
}

namespace
{
// Texture coordinates are normalised over the expanded geometry (shadow included); vertex positions are relative
// to the frame's top-left. The mesh warps the frame only: the shadow is left out, like the Dock's warp.
struct Mapping {
    RectF frame, expanded;
    WindowVertex vertex(double sx, double sy, double lx, double ly) const
    {
        return WindowVertex(sx - frame.x(), sy - frame.y(), (frame.x() - expanded.x() + lx) / expanded.width(),
                            (frame.y() - expanded.y() + ly) / expanded.height());
    }
};
} // namespace

void ShelfGenieEffect::applyGenie(EffectWindow *w, const Animation &a, WindowQuadList &quads) const
{
    const Mapping m{w->frameGeometry(), w->expandedGeometry()};
    if (m.frame.width() < 1 || m.frame.height() < 1 || m.expanded.width() < 1 || m.expanded.height() < 1)
        return;
    const G::Rect win{m.frame.x(), m.frame.y(), m.frame.width(), m.frame.height()};
    const std::vector<G::Row> rows = G::mesh(a.progress, win, a.slot, a.edge);   // 0 = open window, 1 = in the slot
    if (rows.size() < 2)
        return;

    const bool vertical = a.edge == G::Edge::Bottom || a.edge == G::Edge::Top;
    const double breadth = vertical ? win.width : win.height;
    // A point of the mesh: `s` 0..1 across the window, `r` a (sub-)row.
    auto vert = [&](const G::Row &r, double s) {
        const double across = r.near + (r.far - r.near) * s;
        return vertical ? m.vertex(across, r.position, s * breadth, r.local)
                        : m.vertex(r.position, across, r.local, s * breadth);
    };
    auto lerp = [](const G::Row &a, const G::Row &b, double t) {
        return G::Row{a.local + (b.local - a.local) * t, a.position + (b.position - a.position) * t,
                      a.near + (b.near - a.near) * t, a.far + (b.far - a.far) * t};
    };

    WindowQuadList out;
    out.reserve(int(rows.size()) * m_subRows * m_columns);
    for (size_t k = 0; k + 1 < rows.size(); ++k) {
        if (rows[k + 1].local - rows[k].local < 1e-3)
            continue;   // a row clamped onto the previous one (inside the slot)
        for (int j = 0; j < m_subRows; ++j) {
            const G::Row r0 = lerp(rows[k], rows[k + 1], double(j) / m_subRows);
            const G::Row r1 = lerp(rows[k], rows[k + 1], double(j + 1) / m_subRows);
            for (int c = 0; c < m_columns; ++c) {
                const double s0 = double(c) / m_columns, s1 = double(c + 1) / m_columns;
                WindowQuad q;
                if (vertical) {   // clockwise from the window's top-left
                    q[0] = vert(r0, s0);
                    q[1] = vert(r0, s1);
                    q[2] = vert(r1, s1);
                    q[3] = vert(r1, s0);
                } else {
                    q[0] = vert(r0, s0);
                    q[1] = vert(r1, s0);
                    q[2] = vert(r1, s1);
                    q[3] = vert(r0, s1);
                }
                out.append(q);
            }
        }
    }
    quads = out;
}

void ShelfGenieEffect::applyScale(EffectWindow *w, const Animation &a, WindowQuadList &quads) const
{
    const Mapping m{w->frameGeometry(), w->expandedGeometry()};
    if (m.frame.width() < 1 || m.frame.height() < 1 || m.expanded.width() < 1 || m.expanded.height() < 1)
        return;
    const G::Rect &icon = a.slot;
    // The window shrinks into its tile, aspect kept, centred in it.
    const double fit = std::min(icon.width / m.frame.width(), icon.height / m.frame.height());
    const double tw = m.frame.width() * fit, th = m.frame.height() * fit;
    const double tx = icon.x + (icon.width - tw) / 2, ty = icon.y + (icon.height - th) / 2;
    const double t = 0.5 - 0.5 * std::cos(M_PI * a.progress);
    const double x = m.frame.x() + (tx - m.frame.x()) * t, y = m.frame.y() + (ty - m.frame.y()) * t;
    const double wd = m.frame.width() + (tw - m.frame.width()) * t, ht = m.frame.height() + (th - m.frame.height()) * t;
    WindowQuad q;
    q[0] = m.vertex(x, y, 0, 0);
    q[1] = m.vertex(x + wd, y, m.frame.width(), 0);
    q[2] = m.vertex(x + wd, y + ht, m.frame.width(), m.frame.height());
    q[3] = m.vertex(x, y + ht, 0, m.frame.height());
    WindowQuadList out;
    out.append(q);
    quads = out;
}

} // namespace KWin

#include "moc_genie.cpp"
