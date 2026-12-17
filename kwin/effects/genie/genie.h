// SPDX-License-Identifier: GPL-2.0-or-later
// shelf-genie: the macOS minimise animations (System Settings > Desktop & Dock > "Minimize windows using").
//   Mode=genie  the Dock's Genie (geniemesh.h): the sides bend into a funnel toward the Dock tile, then the window
//               pours down it; restore plays the same mesh backwards out of the tile. Linear progress, Duration ms.
//   Mode=scale  the Scale effect: the window shrinks (aspect kept) into its tile over ScaleDuration ms.
// Shift held while minimising slows it down SlowMotionFactor x (macOS's Shift-click slow motion).
// Replaces KWin's magiclamp/squash in Shelf sessions (generated kwinrc-motion).
#pragma once

#include "geniemesh.h"

#include <effect/effectwindow.h>
#include <effect/offscreeneffect.h>
#include <effect/timeline.h>

#include <QHash>

namespace KWin
{

class ShelfGenieEffect : public OffscreenEffect
{
    Q_OBJECT

public:
    ShelfGenieEffect();

    void reconfigure(ReconfigureFlags) override;
    void prePaintScreen(ScreenPrePaintData &data) override;
    void prePaintWindow(RenderView *view, EffectWindow *w, WindowPrePaintData &data) override;
    void postPaintScreen() override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override { return 50; }

    static bool supported();

protected:
    void apply(EffectWindow *window, int mask, WindowPaintData &data, WindowQuadList &quads) override;

private:
    struct Animation {
        EffectWindowVisibleRef visibleRef;
        TimeLine timeLine;
    };
    enum class Mode { Genie, Scale };

    void windowAdded(EffectWindow *w);
    void start(EffectWindow *w, bool minimize);
    // The Dock tile (iconGeometry) and the screen edge the funnel points at. No tile: the bottom centre of the
    // window's screen.
    void target(EffectWindow *w, shelf::genie::Rect &icon, shelf::genie::Edge &edge) const;
    void applyGenie(EffectWindow *w, qreal progress, WindowQuadList &quads) const;
    void applyScale(EffectWindow *w, qreal progress, WindowQuadList &quads) const;

    QHash<EffectWindow *, Animation> m_animations;
    Mode m_mode = Mode::Genie;
    std::chrono::milliseconds m_duration{500};
    std::chrono::milliseconds m_scaleDuration{300};
    double m_slowMotion = 10;
    int m_columns = 8;      // per mesh strip: KWin draws quads as two triangles, so split them to approach the
    int m_subRows = 4;      // bilinear fill the window server uses (Salaja: triangles were 4 px off)
    Qt::KeyboardModifiers m_modifiers;
};

} // namespace KWin
