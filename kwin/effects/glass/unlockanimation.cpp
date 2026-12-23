/*
    shelf-glass: the desktop's entrance after the lock screen, see unlockanimation.h.
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "unlockanimation.h"
#include "desktopreveal.h"

#include "shelf_tokens.h"

#include "effect/effecthandler.h"
#include "effect/effectwindow.h"

#include <algorithm>

namespace KWin
{

UnlockAnimation::UnlockAnimation(QObject *parent)
    : QObject(parent)
    , m_locked(effects->isScreenLocked())
    , m_curve(QEasingCurve::BezierSpline)
{
    m_curve.addCubicBezierSegment(QPointF(shelf::tokens::motionCurveSpring[0], shelf::tokens::motionCurveSpring[1]),
                                  QPointF(shelf::tokens::motionCurveSpring[2], shelf::tokens::motionCurveSpring[3]),
                                  QPointF(1, 1));
    connect(effects, &EffectsHandler::screenLockingChanged, this, [this](bool locked) {
        const bool unlocked = m_locked && !locked;
        m_locked = locked;
        if (locked)
            m_animating = false;   // locked again mid-way
        else if (unlocked)
            play();
    });
}

void UnlockAnimation::play()
{
    m_fadeOnly = DesktopReveal::reduceMotion();
    m_animating = true;
    m_started = false;
    m_t = 0;
    effects->addRepaintFull();
}

void UnlockAnimation::advance()
{
    if (!m_animating)
        return;
    const auto now = std::chrono::steady_clock::now();
    if (!m_started) {
        m_started = true;
        m_start = now;
    }
    const int total = m_fadeOnly ? shelf::tokens::motionReduceMotionCrossfadeMs : shelf::tokens::motionUnlockMs;
    m_t = std::clamp(std::chrono::duration<qreal, std::milli>(now - m_start).count() / std::max(1, total), 0.0, 1.0);
}

void UnlockAnimation::finishFrame()
{
    if (!m_animating)
        return;
    if (m_t >= 1)
        m_animating = false;   // this frame was painted in place
    effects->addRepaintFull();
}

UnlockAnimation::Paint UnlockAnimation::paint(const EffectWindow *w, bool wallpaper) const
{
    Paint p;
    if (!wallpaper) {
        p.opacity = m_t;
        return p;
    }
    p.brightness = shelf::tokens::motionUnlockDim + (1 - shelf::tokens::motionUnlockDim) * m_t;
    if (m_fadeOnly)
        return p;
    p.scale = shelf::tokens::motionUnlockScaleFrom + (1 - shelf::tokens::motionUnlockScaleFrom) * m_curve.valueForProgress(m_t);
    const RectF g = w->frameGeometry();
    p.offset = QPointF(g.width(), g.height()) * ((1 - p.scale) / 2);   // around its centre
    return p;
}

} // namespace KWin
