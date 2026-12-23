/*
    shelf-glass: Quick Look's zoom, see sourcezoom.h.
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "sourcezoom.h"
#include "desktopreveal.h"

#include "shelf_tokens.h"

#include "effect/effecthandler.h"
#include "effect/effectwindow.h"

#include <algorithm>

namespace KWin
{

SourceZoom::SourceZoom(QObject *parent)
    : QObject(parent)
{
    m_spring.addCubicBezierSegment(QPointF(shelf::tokens::motionCurveSpring[0], shelf::tokens::motionCurveSpring[1]),
                                   QPointF(shelf::tokens::motionCurveSpring[2], shelf::tokens::motionCurveSpring[3]),
                                   QPointF(1, 1));
    connect(effects, &EffectsHandler::windowAdded, this, &SourceZoom::windowAdded);
    connect(effects, &EffectsHandler::windowClosed, this, &SourceZoom::windowClosed);
    connect(effects, &EffectsHandler::windowDeleted, this, &SourceZoom::windowDeleted);
}

SourceZoom::~SourceZoom() = default;

void SourceZoom::setSource(const QString &app, int pid, const RectF &rect)
{
    if (app.isEmpty())
        return;
    // Remembered even when empty: the app is one that zooms, it just has no icon to go to right now (-> fades).
    Source s;
    s.rect = rect;
    if (!rect.isEmpty()) {
        if (EffectWindow *a = effects->activeWindow(); a && a->pid() == pid)
            s.opener = a;
        // the zoomed window has the focus (arrow keys in Quick Look): keep the opener
        if (EffectWindow *old = m_sources.value(app).opener; !s.opener && old && old->pid() == pid)
            s.opener = old;
        const auto stack = effects->stackingOrder();
        for (auto it = stack.crbegin(); !s.opener && it != stack.crend(); ++it)
            if ((*it)->pid() == pid && (*it)->isNormalWindow())
                s.opener = *it;
    }
    m_sources.insert(app, s);
}

QString SourceZoom::appFor(const EffectWindow *w) const
{
    if (m_sources.isEmpty() || !w->isNormalWindow())
        return {};
    const QStringList names = w->windowClass().split(u' ', Qt::SkipEmptyParts);
    for (auto it = m_sources.cbegin(); it != m_sources.cend(); ++it)
        if (names.contains(it.key()))
            return it.key();
    return {};
}

RectF SourceZoom::iconRect(const QString &app) const
{
    const Source s = m_sources.value(app);
    if (!s.opener || s.rect.isEmpty() || s.opener->isDeleted() || s.opener->isMinimized() || s.opener->isHidden()
        || !s.opener->isOnCurrentDesktop())
        return {};
    return s.rect.translated(s.opener->frameGeometry().topLeft());
}

void SourceZoom::windowAdded(EffectWindow *w)
{
    const QString app = appFor(w);
    if (!app.isEmpty() && !effects->activeFullScreenEffect())
        begin(w, app, false);
}

void SourceZoom::windowClosed(EffectWindow *w)
{
    const QString app = appFor(w);
    if (app.isEmpty())
        return;
    if (effects->activeFullScreenEffect() || w->isMinimized() || !w->isOnCurrentDesktop())
        end(w);
    else
        begin(w, app, true);
}

void SourceZoom::begin(EffectWindow *w, const QString &app, bool closing)
{
    // KWin's scale effect leaves the window alone (this also cancels a scale it started a moment ago)
    const QVariant grab = QVariant::fromValue(static_cast<void *>(this));
    w->setData(WindowAddedGrabRole, grab);
    w->setData(WindowClosedGrabRole, grab);
    w->setData(WindowForceBlurRole, true);   // the glass zooms along
    auto f = m_flights.value(w);
    if (!f) {
        f = std::make_shared<Flight>();
        f->t = closing ? 1 : 0;
        m_flights.insert(w, f);
    }
    f->app = app;
    f->closing = closing;   // closed while still opening: turns around where it is
    f->last = std::chrono::steady_clock::now();
    f->icon = iconRect(app);
    f->fade = f->icon.isEmpty() || DesktopReveal::reduceMotion();
    if (closing && !f->keep)
        f->keep = std::make_unique<EffectWindowDeletedRef>(w);
    repaint(w, *f);
}

void SourceZoom::end(EffectWindow *w)
{
    const auto f = m_flights.take(w);   // keeps a closed window alive until this returns
    if (!f)
        return;
    repaint(w, *f);
    if (!w->isDeleted())
        w->setData(WindowForceBlurRole, QVariant());
}

void SourceZoom::windowDeleted(EffectWindow *w)
{
    m_flights.remove(w);
    for (Source &s : m_sources)
        if (s.opener == w)
            s.opener = nullptr;
}

void SourceZoom::advance()
{
    const auto now = std::chrono::steady_clock::now();
    for (const auto &f : std::as_const(m_flights)) {
        const qreal ms = std::chrono::duration<qreal, std::milli>(now - f->last).count();
        f->last = now;
        const int total = f->fade ? shelf::tokens::motionReduceMotionCrossfadeMs
            : f->closing          ? shelf::tokens::motionQuicklookOutMs
                                  : shelf::tokens::motionQuicklookInMs;
        f->t = std::clamp(f->t + (f->closing ? -1 : 1) * ms / std::max(1, total), 0.0, 1.0);
        if (const RectF r = iconRect(f->app); !r.isEmpty())
            f->icon = r;   // the opener may move meanwhile
    }
}

void SourceZoom::finishFrame()
{
    QList<const EffectWindow *> done;
    for (auto it = m_flights.cbegin(); it != m_flights.cend(); ++it) {
        if ((*it)->closing ? (*it)->t <= 0 : (*it)->t >= 1)
            done.append(it.key());
        else
            repaint(it.key(), **it);
    }
    for (const EffectWindow *w : std::as_const(done))
        end(const_cast<EffectWindow *>(w));
}

void SourceZoom::repaint(const EffectWindow *w, const Flight &f) const
{
    effects->addRepaint(w->expandedGeometry().united(f.icon).adjusted(-2, -2, 2, 2));
}

bool SourceZoom::transform(const EffectWindow *w, Paint *out) const
{
    const auto it = m_flights.constFind(w);
    if (it == m_flights.cend())
        return false;
    const Flight &f = **it;
    if (f.fade) {
        *out = Paint{QPointF(), 1, f.t};
        return true;
    }
    static const QEasingCurve inOut(QEasingCurve::InOutQuad);
    const qreal e = f.closing ? inOut.valueForProgress(f.t) : m_spring.valueForProgress(f.t);
    const RectF g = w->frameGeometry();
    // the panel fits inside the icon (aspect kept) at one end and has its own size at the other
    const qreal small = std::min(f.icon.width() / std::max(1.0, g.width()), f.icon.height() / std::max(1.0, g.height()));
    out->scale = small + (1 - small) * e;
    const QPointF centre = f.icon.center() + (g.center() - f.icon.center()) * e;
    out->offset = centre - QPointF(g.width(), g.height()) * (out->scale / 2) - g.topLeft();
    out->opacity = std::min(1.0, f.t / shelf::tokens::motionQuicklookFade);
    return true;
}

} // namespace KWin
