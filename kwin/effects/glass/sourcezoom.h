/*
    shelf-glass: windows that zoom out of the thing they were opened from and back into it (Quick Look <-> the
    file's icon in Finder).
    SPDX-License-Identifier: GPL-2.0-or-later

    A Wayland client doesn't know where its windows are and can't draw outside them, so the compositor does it: the
    opener says which part of its own window the next window of app `app` comes from (org.shelf.Glass.SetZoomSource,
    in window coordinates, so it stays right when the opener is moved), and this maps it to the screen, paints the
    window scaled/translated/faded while it opens, and keeps the closed window painted until it is back in the icon.
    Timing and curves: tokens motion.quicklook*. No icon to go to (scrolled away, opener minimised, closed or on
    another Space) or Reduce motion: a plain fade.
*/
#pragma once

#include "core/rect.h"

#include <QEasingCurve>
#include <QHash>
#include <QObject>
#include <QPointF>

#include <chrono>
#include <memory>

namespace KWin
{
class EffectWindow;
class EffectWindowDeletedRef;

class SourceZoom : public QObject
{
    Q_OBJECT

public:
    explicit SourceZoom(QObject *parent = nullptr);
    ~SourceZoom() override;

    // rect in the frame coordinates of the opener's window (process `pid`, the active one if it has several);
    // empty = nothing to zoom from
    void setSource(const QString &app, int pid, const RectF &rect);

    struct Paint {
        QPointF offset;   // of the window's top-left
        qreal scale = 1;
        qreal opacity = 1;
    };
    bool transform(const EffectWindow *w, Paint *out) const;
    bool animating() const { return !m_flights.isEmpty(); }
    void advance();          // prePaintScreen: step to now
    void finishFrame();      // postPaintScreen: drop what has arrived, ask for the next frame

private:
    struct Source {
        EffectWindow *opener = nullptr;
        RectF rect;
    };
    struct Flight {
        QString app;
        bool closing = false;
        bool fade = false;                 // no icon / Reduce motion
        qreal t = 0;                       // 0 at the icon .. 1 open, linear
        std::chrono::steady_clock::time_point last;
        RectF icon;                        // last known place on screen
        std::unique_ptr<EffectWindowDeletedRef> keep;
    };
    void windowAdded(EffectWindow *w);
    void windowClosed(EffectWindow *w);
    void windowDeleted(EffectWindow *w);
    void begin(EffectWindow *w, const QString &app, bool closing);
    void end(EffectWindow *w);
    QString appFor(const EffectWindow *w) const;
    RectF iconRect(const QString &app) const;   // on screen; empty = none
    void repaint(const EffectWindow *w, const Flight &f) const;

    QHash<QString, Source> m_sources;
    QHash<const EffectWindow *, std::shared_ptr<Flight>> m_flights;
    QEasingCurve m_spring{QEasingCurve::BezierSpline};
};

} // namespace KWin
