/*
    shelf-glass: the desktop's entrance after the lock screen (IDEA.md 5.9).
    SPDX-License-Identifier: GPL-2.0-or-later

    It belongs here and not to the greeter: unlocking must never wait for a picture. The greeter quits the moment the
    password is right, as before; KWin takes the lock screen away and says so (screenLockingChanged), and only then
    does this change how the first frames of the already unlocked desktop are painted. Input, focus and the lock are
    not involved. If nothing paints, or the effect isn't loaded, the desktop is simply there.
*/
#pragma once

#include <QEasingCurve>
#include <QObject>
#include <QPointF>

#include <chrono>

namespace KWin
{
class EffectWindow;

class UnlockAnimation : public QObject
{
    Q_OBJECT

public:
    explicit UnlockAnimation(QObject *parent);

    void play();   // also for the harness (org.shelf.DevInput PlayUnlock)
    bool animating() const { return m_animating; }
    void advance();       // prePaintScreen; the clock starts with the first painted frame
    void finishFrame();   // postPaintScreen

    struct Paint {
        QPointF offset;
        qreal scale = 1, opacity = 1, brightness = 1;
    };
    Paint paint(const EffectWindow *w, bool wallpaper) const;

private:
    bool m_locked = false;
    bool m_animating = false, m_started = false, m_fadeOnly = false;
    std::chrono::steady_clock::time_point m_start;
    qreal m_t = 0;   // linear 0..1
    QEasingCurve m_curve;
};

} // namespace KWin
