/*
    shelf-glass: Liquid Glass material, corner policy and quality levels for Shelf (IDEA.md 4.3, 5.3, 8.3).

    Forked from KWin 6.8.3 src/plugins/blur (dual Kawase blur):
    SPDX-FileCopyrightText: 2010 Fredrik Höglund <fredrik@kde.org>
    SPDX-FileCopyrightText: 2011 Philipp Knechtges <philipp-dev@knechtges.com>
    SPDX-FileCopyrightText: 2018 Alex Nemeth <alex.nemeth329@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#pragma once

#include <chrono>

#include "effect/effect.h"
#include "opengl/glutils.h"
#include "scene/item.h"

#include <epoxy/gl.h>

#include <QDBusContext>
#include <QDBusMessage>

class QDBusServiceWatcher;

#include <deque>
#include <memory>
#include <unordered_map>

namespace KWin
{

class BackgroundEffectItem;
class CsdShadow;
class DesktopReveal;
class TileMenu;
class AreaWatch;
class FullScreenBar;
class Spaces;
class HoverText;
class HungWatch;
class ResizeKeys;
class GLRenderTimeQuery;
class ShelfGlassEffect;
class SourceZoom;
class SurfaceInterface;
class SaverFade;
class UnlockAnimation;

struct GlassRenderData
{
    std::vector<std::unique_ptr<GLTexture>> textures;
    std::vector<std::unique_ptr<GLFramebuffer>> framebuffers;

    // Backdrop cache: the blurred chain is reused while nothing below the surface changed (most frames only the
    // surface itself, or something above it, repaints: a clock, a hover, Dock magnification).
    bool cacheValid = false;           // the last re-blur copied the whole backdrop rect
    Rect cachedRect;                   // backdrop rect it was blurred for
    bool backdropClean = false;        // this frame: proven unchanged below (set in prePaintWindow, used once)
    QList<EffectWindow *> below;       // windows under the backdrop rect at the last check, bottom to top
};

struct GlassWindowData
{
    std::optional<RegionF> content;
    std::optional<RegionF> frame;
    bool shelfSurface = false;   // shelf-shell layer surface: full glass (edge lens) applies
    bool whiteInk = false;       // white labels on it in Dark Mode (tokens glass.darkDim): bright backdrops are dimmed
    bool alwaysWhiteInk = false; // white labels in Light Mode too (tokens glass.lightDim)
    bool clearDim = false;       // white labels over clear glass: limits of their own (tokens glass.clearDim)
    bool centerBlur = false;     // a centre panel: its own, lighter blur (tokens glass.centerBlur)
    bool menuTone = false;       // a menu: brightness and colour of its own (tokens glass.menuTone)
    int firstPanel = -1;         // the tiles from this one on are results panels (tokens glass.lightDim.panels)
    bool clearBlur = false;      // Control Center, Dock: hardly blurred (tokens glass.clearBlur)
    bool wholeFrame = false;     // all of a decorated window's content is see-through: the title bar joins in
    bool lightBlur = false;      // an app window blurred as lightly as the Dock (LightBlur): shapes behind it stay visible
    bool behindApp = false;      // an app that asks for no blur itself (BlurBehind): wherever it is see-through
    bool tiled = false;          // one rounded glass tile per touching group of region rects (Control Center)
    qreal tileRadius = 0;
    // Per-tile radius rules (tokens glass.tileRadii): first rule whose size matches (0 = any) wins; the k-th tile
    // (top to bottom) a rule matches gets radii[k] (last repeats, -1 = capsule).
    struct TileRule {
        qreal width = 0, height = 0;
        QList<qreal> radii;
    };
    QList<TileRule> tileRules;
    std::unordered_map<RenderView *, GlassRenderData> render;
    std::unique_ptr<BackgroundEffectItem> blurItem;
};

// D-Bus face of the effect's quality level (Off 0 / Reduced 1 / Full 2), for shelf-shell, plus the measured cost
// (Stats / ResetStats) for tools/dev/glass-bench.sh.
class GlassDBus : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Glass")
    Q_PROPERTY(int Quality READ quality)
    // Reveal desktop (desktopreveal.h): app windows hidden, Shelf's surfaces stay. Ends by itself when an app window
    // comes forward; DesktopRevealedChanged tells the shell.
    Q_PROPERTY(bool DesktopRevealed READ desktopRevealed)
    Q_PROPERTY(QStringList FullScreen MEMBER m_fullScreen)   // see FullScreenScreens
    Q_PROPERTY(QStringList BarStays MEMBER m_barStays)       // see BarStaysScreens
    Q_PROPERTY(QStringList Spaces READ spacesShown)          // see SpacesShown
    Q_PROPERTY(QStringList HungWindows READ hungWindows)     // apps that don't answer (hungwatch.h)

public:
    explicit GlassDBus(ShelfGlassEffect *effect);
    bool desktopRevealed() const;
    QStringList spacesShown() const;
    QStringList hungWindows() const;
    int quality() const { return m_quality; }
    void setQuality(int q)
    {
        if (q == m_quality)
            return;
        m_quality = q;
        Q_EMIT QualityChanged(q);
    }

public Q_SLOTS:
    // JSON: frames with glass, GPU ms per such frame (async timer queries), CPU ms per frame spent in the effect,
    // full re-blurs vs. draws served from the cached backdrop, quality.
    QString Stats();
    void ResetStats();
    void SetDesktopRevealed(bool revealed);
    // The next window of `app` (desktop file name) zooms out of this rect of the caller's window (frame coordinates;
    // pid = the caller's) and closes back into it: Finder's icon -> Quick Look (sourcezoom.h). Empty rect: it fades.
    void SetZoomSource(const QString &app, int pid, double x, double y, double width, double height);
    // Open/close motion of a Shelf surface's glass (the compositor draws the blur, so QML opacity/scale can't reach
    // it): every surface with layer-shell namespace `scope` gets its glass drawn at `opacity` (0..1) and scaled by
    // `scale` around (originX, originY) in surface coordinates (negative: the centre of its glass region), so the
    // blur fades/zooms together with the panel's content. (1, 1) ends it. Values reset when the caller leaves the bus.
    void SetSurfaceMotion(const QString &scope, double opacity, double scale, double originX, double originY);
    // Opacity (0..1) of one glass tile of a tiled surface, counted from the top (Spotlight: 0 = pill, 1 = results
    // panel), on top of SetSurfaceMotion: a panel that comes in while the rest of the surface already stands.
    void SetTileOpacity(const QString &scope, int tile, double opacity);
    // Opacity of every glass tile of a surface but the one under (x, y) (surface coordinates), on top of the others: a
    // Control Center tile opens up while the rest of the grid fades. 1 ends it.
    void SetOtherTilesOpacity(const QString &scope, double x, double y, double opacity);
    // Dark Mode is on: Shelf's surfaces have white labels, so bright windows behind them are dimmed (tokens
    // glass.darkDim). Ends when the caller leaves the bus.
    void SetDark(bool dark);
    // The menu bar hides on the desktop, too: FullScreenEdge then tells of every screen. Ends when the caller leaves the bus.
    void SetBarHides(bool on);
    // The menu bar stays over full-screen windows, which begin under it (fullscreenroom.h). Ends when the caller leaves the bus.
    void SetBarStays(bool on);
    // Tells (AreaSeen, at once and on every change) whether this rect of the screen can be seen: areawatch.h. Global
    // coordinates; an empty rect ends it, as does the caller leaving the bus.
    void WatchArea(const QString &id, double x, double y, double width, double height);
    // Ask every app whether it still answers, not only those in use, until turned off or the caller leaves the bus
    void WatchHung(bool on);
    // Hover Text (hovertext.h). Ends when the caller leaves the bus.
    void SetHoverText(bool on);
    // Hide / unhide (Cmd+H, Hide Others, IDEA.md 5.3): macOS hides an app's windows at once, without the Genie, and
    // brings them back the same way. KWin keeps them as minimized windows (so every KWin path still restores them),
    // but this minimizes/unminimizes them without letting the minimize effects (shelf-genie, magiclamp, squash) see it. `uuids`
    // are KWin internal ids (= org_kde_plasma_window uuids); UnhideWindows activates the last one.
    void HideWindows(const QStringList &uuids);
    void UnhideWindows(const QStringList &uuids);
    // The same for a window that is closed while its app goes on (Music): it also counts as skipSwitcher while it is away, so
    // Mission Control and App Exposé leave it out, and a shell that starts anew knows it from a minimized one.
    void CloseWindows(const QStringList &uuids);
    // Green button (tilemenu.h): the pointer rests on / holds the green light of the window under it, whose bottom
    // centre is at (x, y) in the window's frame coordinates; LeaveTileMenu when the pointer leaves the light (now =
    // it was clicked: close at once). TileWindow carries out the choice.
    void RequestTileMenu(double x, double y);
    void LeaveTileMenu(bool now) { Q_EMIT TileMenuLeft(now); }
    bool TileWindow(const QString &uuid, const QString &action);
    // Jarvis: which windows there are, moving one (returns how things were, "" = refused), Undo, close (tilemenu.h)
    QString ListWindows();
    QString ArrangeWindow(const QString &uuid, const QString &action);
    bool PutWindowsBack(const QString &before);
    bool CloseWindow(const QString &uuid);

Q_SIGNALS:
    void QualityChanged(int quality);
    void DesktopRevealedChanged(bool revealed);
    // touchpad gesture the shell follows 1:1 (shellgestures.h): progress 0..1, ended = fingers lifted / cancelled
    void ShellGesture(const QString &kind, double progress, bool ended);
    // pointer pushed against the top edge of a screen with a full-screen app / left the menu bar's strip again
    // (fullscreenbar.h); Gone = the app isn't full screen any more, the bar over it has nothing to cover
    void FullScreenEdge(const QString &screen, bool inside);
    void FullScreenEdgeGone(const QString &screen);
    // screens whose front window is full screen, whenever that changes
    void FullScreenScreens(const QStringList &screens);
    // screens where a full-screen window has left the menu bar its place
    void BarStaysScreens(const QStringList &screens);
    // x, y: where the menu hangs from, in the screen's coordinates; windows = how many others it can be arranged with
    void TileMenuRequested(const QString &uuid, const QString &screen, double x, double y, bool tileable,
                           bool fullScreenable, int windows, const QStringList &otherScreens);
    void TileMenuLeft(bool now);
    void AreaSeen(const QString &id, bool seen);
    void HungWindowsChanged(const QStringList &uuids);
    // Command is held: the window under the pointer, the pointer in it (x, y), its size, the screen and the pointer on that
    void HoverTextAt(int pid, const QString &caption, double x, double y, double width, double height, const QString &screen, double screenX, double screenY);
    void HoverTextGone();
    // which Space each display shows now, "<display>=<id>" (spaces.h)
    void SpacesShown(const QStringList &shown);

private:
    friend class ShelfGlassEffect;
    friend class FullScreenBar;
    friend class AreaWatch;
    ShelfGlassEffect *m_effect;
    QStringList m_fullScreen, m_barStays;
    DesktopReveal *m_reveal;
    SourceZoom *m_zoom;
    TileMenu *m_tileMenu;
    QDBusServiceWatcher *m_motionClients = nullptr;
    QString m_darkClient, m_areaClient, m_hungClient, m_hoverClient;
    QString m_barClient;
    void watchBarClient();
    FullScreenBar *m_bar = nullptr;
    AreaWatch *m_areas;
    HungWatch *m_hung;
    HoverText *m_hover;
    KWin::Spaces *m_spaces;
    ResizeKeys *m_resize;
    int m_quality = 2;
};

class ShelfGlassEffect : public Effect
{
    Q_OBJECT

public:
    enum class Quality { Off = 0, Reduced = 1, Full = 2 };

    ShelfGlassEffect();
    ~ShelfGlassEffect() override;

    static bool supported();
    static bool enabledByDefault();

    void reconfigure(ReconfigureFlags flags) override;
    bool borderActivated(ElectricBorder border) override;   // hot corners (hotcorners.h)
    void prePaintScreen(ScreenPrePaintData &data) override;
    void prePaintWindow(RenderView *view, EffectWindow *w, WindowPrePaintData &data) override;
    void postPaintScreen() override;
    bool paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport, int mask, const Region &deviceRegion,
                     LogicalOutput *screen) override;
    bool paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask,
                     const Region &deviceRegion, WindowPaintData &data) override;
    bool drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask,
                    const Region &deviceRegion, WindowPaintData &data) override;

    bool provides(Feature feature) override { return feature == Blur || Effect::provides(feature); }
    bool isActive() const override;
    int requestedEffectChainPosition() const override { return 20; }
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool blocksDirectScanout() const override;

    // Also published on D-Bus (org.kde.KWin /ShelfGlass, org.shelf.Glass: property Quality, signal QualityChanged):
    // shelf-shell switches its surfaces to Reduce Transparency fills while the blur is off.
    Q_PROPERTY(int currentQuality READ currentQuality)
    int currentQuality() const { return int(m_quality); }

    // SetSurfaceMotion state per layer-shell scope (glass.h GlassDBus)
    struct SurfaceMotion {
        qreal opacity = 1, scale = 1;
        QPointF origin{-1, -1};
    };
    void setSurfaceMotion(const QString &scope, const SurfaceMotion &m);
    void setTileOpacity(const QString &scope, int tile, qreal opacity);
    void setOtherTilesOpacity(const QString &scope, const QPointF &kept, qreal opacity);
    void clearSurfaceMotion();
    void setDark(bool dark);
    DesktopReveal *desktopReveal() const;
    SourceZoom *sourceZoom() const;
    UnlockAnimation *unlockAnimation() const { return m_unlock; }
    void setMinimizedInstantly(const QStringList &uuids, bool minimized, bool closed = false);

private Q_SLOTS:
    void slotWindowAdded(KWin::EffectWindow *w);
    void slotWindowDeleted(KWin::EffectWindow *w);
    void slotViewRemoved(KWin::RenderView *view);

private:
    void applyQuality();
    void setQuality(Quality q);
    void applyCornerPolicy(EffectWindow *w);
    QString shelfScope(const EffectWindow *w) const;
    void trackLayerSurfaces();
    RegionF blurRegion(EffectWindow *w) const;
    RegionF decorationBlurRegion(const EffectWindow *w) const;
    bool decorationSupportsBlurBehind(const EffectWindow *w) const;
    bool shouldBlur(const EffectWindow *w, int mask, const WindowPaintData &data) const;
    void updateBlurRegion(EffectWindow *w);
    void blur(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask,
              const Region &deviceRegion, WindowPaintData &data);
    GLTexture *ensureNoiseTexture();
    void collectTimings();
    void drainLegacyQueries();

    struct Pass {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation = -1;
        int offsetLocation = -1;
        int halfpixelLocation = -1;
    };
    Pass m_downsamplePass;
    Pass m_upsamplePass;

    struct {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation = -1;
        int colorMatrixLocation = -1;
        int offsetLocation = -1;
        int halfpixelLocation = -1;
        int boxLocation = -1;
        int cornerRadiusLocation = -1;
        int opacityLocation = -1;
        int lensBandLocation = -1;
        int lensStrengthLocation = -1;
        int textureSizeLocation = -1;
        int dimLocation = -1;
        int toneLocation = -1;
        int veilGreyLocation = -1;
        int veilLocation = -1;
        int ceilingLocation = -1;
    } m_onscreenPass;

    struct {
        std::unique_ptr<GLShader> shader;
        int mvpMatrixLocation = -1;
        int noiseTextureSizeLocation = -1;
        int boxLocation = -1;
        int cornerRadiusLocation = -1;
        std::unique_ptr<GLTexture> noiseTexture;
        qreal noiseTextureScale = 1.0;
        int noiseTextureStrength = 0;
    } m_noisePass;

    bool m_valid = false;
    bool m_dark = false;
    RenderView *m_currentView = nullptr;

    // configuration (kwinrc [Effect-shelf-glass], defaults from design tokens)
    QMatrix4x4 m_colorMatrix;
    QMatrix4x4 m_centerColorMatrix;
    QMatrix4x4 m_menuColorMatrix[2];   // light, dark
    QMatrix4x4 m_clearColorMatrix, m_dockDarkColorMatrix;   // the Dock in Dark keeps less colour (tokens glass.clearBlur)
    int m_blurStrength = 12;          // 1..15, KWin's scale; derived from BlurRadius
    int m_centerStrength = 8;         // the same for the centre panels (CenterBlurRadius)
    size_t m_centerIterations = 3;
    float m_centerOffset = 3;
    int m_clearStrength = 2;          // and for the clear glass (ClearBlurRadius)
    size_t m_clearIterations = 2;
    float m_clearOffset = 2;
    size_t m_iterationCount = 1;
    float m_offset = 1;
    int m_expandSize = 10;
    int m_noiseStrength = 0;
    float m_lensBand = 20;
    float m_lensStrength = 14;
    float m_windowRadius = 12;
    bool m_clipAllWindows = true;
    QStringList m_blurBehind;   // window classes, lower case
    QStringList m_lightBlur;   // kwinrc LightBlur
    bool m_autoQuality = true;
    Quality m_maxQuality = Quality::Full;
    Quality m_quality = Quality::Full;
    friend class GlassDBus;   // Stats()
    double m_frameBudgetMs = 1.5;
    bool m_fixedBudget = false;   // FrameBudgetMs is in the settings: taken as it is, whatever the screen's rate
    bool m_canTime = true;        // the driver answers timer queries; without them only the measurement at the start counts
    bool m_software = false;      // the processor draws
    double m_fullMs = -1, m_reducedMs = -1;   // one full-screen blur on this card, measured once (measure())
    int fastestScreen() const;    // mHz
    double budget() const;
    void begin();                 // the level to begin with, in auto mode
    void measure();
    int reducedStrength() const;

    // auto quality: GPU time of all glass passes per frame, averaged over a window of frames
    std::deque<std::unique_ptr<GLRenderTimeQuery>> m_pendingQueries;
    std::chrono::nanoseconds m_windowGpuTime{0};
    int m_windowFrames = 0;
    int m_cheapWindows = 0;
    static bool coveredByScene(LogicalOutput *screen);
    bool m_covered = false; // this screen shows nothing but an opaque scene effect's view (Mission Control): windows needn't be drawn
    bool m_drewThisFrame = false;
    double m_offBudgetMs = 0;   // 0: one frame of the fastest screen
    // after a step down, retry one level up at m_retryAt; a retry that fails again doubles m_retryDelay
    std::chrono::steady_clock::time_point m_retryAt{};
    std::chrono::seconds m_retryDelay{60};
    bool m_probing = false;
    GlassDBus *m_dbus = nullptr;

    // Async GPU timing: two GL_TIMESTAMP counters around each window's glass passes, polled with
    // GL_QUERY_RESULT_AVAILABLE in postPaintScreen and never waited for. (KWin's GLRenderTimeQuery starts from
    // glGetInteger64v(GL_TIMESTAMP), the GPU clock when the CPU *issues* the call: that adds the whole submission
    // latency to every sample, and on Zink it is a synchronous round trip to the GPU, and its query() blocks.)
    // Marks: 0 start, 1 backdrop copied, 2 blurred (down/upsample), 3 drawn on screen.
    static constexpr int TimerMarks = 4;
    struct GpuTimer { GLuint q[TimerMarks] = {}; int next = 0; };
    std::vector<GpuTimer> m_freeTimers;
    std::deque<GpuTimer> m_pendingTimers;
    GpuTimer m_activeTimer;
    bool m_timerQueries = false;
    bool m_legacyTiming = false;      // kwinrc TimingMethod=legacy: the old GLRenderTimeQuery path (benchmarks only)
    bool m_blitCopy = false;          // kwinrc CopyMethod=blit: the old glBlitFramebuffer backdrop copy (benchmarks only)
    bool m_cache = true;              // kwinrc Cache=false: re-blur every painted frame (benchmarks, kill switch)

    // What every window looked like to the scene this frame and last frame (per view), in paint order, so a glass
    // surface can tell whether anything under its backdrop rect changed: repaints pending on a window's items, a
    // window that moved, appeared, vanished, restacked or is transformed by an effect.
    struct FrameWindow {
        EffectWindow *window;
        RectF bounds;    // scene bounding rect of the window item tree (shadow, decoration, subsurfaces)
        int mask;        // final prePaintWindow mask (after every effect in the chain)
        bool repaints;   // items with pending repaints
    };
    struct ViewFrame {
        QList<FrameWindow> current;
        QHash<EffectWindow *, FrameWindow> previous;
    };
    std::unordered_map<RenderView *, ViewFrame> m_frames;
    bool backdropUnchanged(RenderView *view, EffectWindow *w, GlassRenderData &render);
    void timerBegin();
    void timerMark(int mark);         // marks skipped by an early return are filled in by timerEnd
    void timerEnd();
    void pollTimers();

public:
    struct Stats {
        qint64 frames = 0;        // painted frames with at least one glass draw
        qint64 gpuSamples = 0;
        std::chrono::nanoseconds gpu{0};
        std::chrono::nanoseconds stage[TimerMarks - 1] = {}; // copy, blur, on-screen
        std::chrono::nanoseconds cpu{0};
        qint64 reblurs = 0;       // draws that rebuilt the blurred backdrop
        qint64 blits = 0;         // backdrop copies out of the render target
        qint64 cached = 0;        // draws that reused it
    } m_stats;
private:

    struct OffsetStruct { float minOffset; float maxOffset; int expandSize; };
    QList<OffsetStruct> m_blurOffsets;
    struct BlurValuesStruct { int iteration; float offset; };
    QList<BlurValuesStruct> m_blurStrengthValues;

    QMap<EffectWindow *, QMetaObject::Connection> m_blurChangedConnections;
    bool wantsBlurBehind(const EffectWindow *w) const;
    RegionF seeThrough(const EffectWindow *w) const;
    std::unordered_map<EffectWindow *, GlassWindowData> m_windows;
    std::unordered_map<EffectWindow *, std::unique_ptr<CsdShadow>> m_csdShadows;
    std::unordered_map<EffectWindow *, bool> m_cornerManaged; // radius we set ourselves (so we may reset it)
    // layer-shell namespace of Shelf surfaces, recorded as they are created (LayerShellV1Window isn't exported)
    class HotCorners *m_hotCorners = nullptr;
    UnlockAnimation *m_unlock = nullptr;
    SaverFade *m_saverFade = nullptr;
    QHash<SurfaceInterface *, QString> m_shelfScopes;
    QHash<QString, SurfaceMotion> m_motion;
    QHash<QString, QList<qreal>> m_tileOpacity;   // SetTileOpacity, per scope; no entry = all opaque
    struct OtherTiles {
        QPointF kept;
        qreal opacity = 1;
    };
    QHash<QString, OtherTiles> m_otherTiles;      // SetOtherTilesOpacity, per scope
    const SurfaceMotion *motionFor(const EffectWindow *w) const;
    void tellStretch(EffectWindow *w);
private Q_SLOTS:
    void slotInternalFrame();
private:
};

} // namespace KWin
