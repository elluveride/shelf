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

#include <QHash>

#include <chrono>
#include <optional>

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
        EffectWindowDeletedRef deletedRef;   // closed on its way into the Dock: it still finishes the trip
        // Progress 0 (open window) .. 1 (in the slot), on our own nanosecond clock. KWin's TimeLine counts whole
        // milliseconds and drops the rest of every frame: at 200 Hz (5 ms) a vblank 30 us early counts as 4 ms, which
        // stretched the 500 ms Genie to 555 ms (583 ms at 144 Hz).
        double progress = 0;
        int direction = 1;                   // 1 = into the Dock, -1 = out of it
        std::chrono::nanoseconds duration{0};
        std::optional<std::chrono::nanoseconds> last;       // presentation time of the last step
        std::chrono::steady_clock::time_point lastPainted;  // watchdog: a window nobody paints never finishes
        RectF bounds;                        // everything the flight can touch (window, slot)
        bool done() const { return direction > 0 ? progress >= 1 : progress <= 0; }
        void advance(std::chrono::nanoseconds presentation);
        // Latched when the animation starts: the Dock re-lays itself out (and re-sends every tile's rect) as soon as
        // the window's tile comes or goes, which would bend the funnel elsewhere mid-flight.
        shelf::genie::Rect slot;
        shelf::genie::Edge edge = shelf::genie::Edge::Bottom;
    };
    enum class Mode { Genie, Scale };

    void windowAdded(EffectWindow *w);
    void start(EffectWindow *w, bool minimize);
    void windowClosed(EffectWindow *w);
    void stop(EffectWindow *w);
    // The Dock slot the window goes into and the screen edge the funnel points at. No tile: the bottom centre of the
    // window's screen.
    void target(EffectWindow *w, shelf::genie::Rect &slot, shelf::genie::Edge &edge) const;
    void applyGenie(EffectWindow *w, const Animation &a, WindowQuadList &quads) const;
    void applyScale(EffectWindow *w, const Animation &a, WindowQuadList &quads) const;

    QHash<EffectWindow *, Animation> m_animations;
    Mode m_mode = Mode::Genie;
    std::chrono::milliseconds m_duration{500};
    std::chrono::milliseconds m_scaleDuration{300};
    double m_slowMotion = 10;
    double m_slotFraction = 0.79;   // slot width / Dock tile (35 pt on a 45 pt tile in the reference recording)
    int m_columns = 8;      // per mesh strip: KWin draws quads as two triangles, so split them to approach the
    int m_subRows = 4;      // bilinear fill the window server uses (Salaja: triangles were 4 px off)
    Qt::KeyboardModifiers m_modifiers;
};

} // namespace KWin
