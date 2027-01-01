/*
    shelf-glass — see glass.h for provenance.
    SPDX-License-Identifier: GPL-2.0-or-later

    What this effect adds on top of KWin's blur:
      * Glass layers 1 + 3 (IDEA.md 4.3): dual-Kawase backdrop blur with saturation boost, and an edge lens that
        displaces backdrop samples inward near the shape edge. Layers 2 + 4 (tint, edge darkening, specular rim)
        are drawn client-side by ShelfKit's Glass.qml so they stay crisp and follow glassOpacity live.
      * Shape: every Shelf layer surface gets its radius from design tokens by layer-shell namespace
        (shelf_tokens.h: glassSurfaces). Undecorated normal windows/dialogs (client-side decorated apps) get the
        window radius, so KWin 6.8's native item clipping rounds them; server-side decorated windows get it from
        shelf-decoration. Fullscreen windows are never rounded.
      * Quality levels (IDEA.md 8.3): Full / Reduced (one fewer downsample, no edge lens, no noise) / Off, with
        automatic step-down when glass GPU time exceeds the frame budget, measured with GL timer queries, and a
        retry of the next level up after a back-off. Auto stops at Reduced unless even that costs a whole frame.
      * Cost (tools/dev/glass-bench.sh): the backdrop is copied with a textured draw (glBlitFramebuffer of the output
        buffer was ~70% of the cost on NVK/Zink), and the blurred chain is cached per surface and view, reused on
        frames where nothing under the surface changed (prePaintWindow checks the windows below for repaints,
        moves, restacking and transforms; any doubt re-blurs). GPU time is read from async timestamp queries.
*/
#include "glass.h"
#include "glassquality.h"
#include "desktopreveal.h"
#include "devinput.h"
#include "fullscreenbar.h"
#include "hotcorners.h"
#include "saverfade.h"
#include "shellgestures.h"
#include "sourcezoom.h"
#include "textfield.h"
#include "tilemenu.h"
#include "unlockanimation.h"
#include "areawatch.h"
#include "csdshadow.h"
#include "hovertext.h"
#include "spaces.h"
#include "hungwatch.h"
#include "resizekeys.h"

#include "shelf_tokens.h"

#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "core/session.h"
#include "main.h"
#include "effect/effecthandler.h"
#include "effect/effectwindow.h"
#include "effect/quickeffect.h"
#include "opengl/eglcontext.h"
#include "opengl/glplatform.h"
#include "opengl/glrendertimequery.h"
#include "core/outputlayer.h"
#include "scene/backgroundeffectitem.h"
#include "scene/scene.h"
#include "scene/windowitem.h"
#include "wayland/backgroundeffect_v1.h"
#include "wayland/layershell_v1.h"
#include "wayland/surface.h"
#include "wayland_server.h"
#include "window.h"

#include <KConfigGroup>
#include <KDecoration3/Decoration>

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QGuiApplication>
#include <QQuickItem>
#include <QLoggingCategory>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>

#include <cmath>
#include <QTime>
#include <QWindow>

#include <cmath>
#include <cstdlib>

Q_LOGGING_CATEGORY(SHELF_GLASS, "shelf.glass", QtWarningMsg)

static void ensureResources()
{
    Q_INIT_RESOURCE(glass);
}

namespace KWin
{
static void appendQuad(std::span<GLVertex2D> map, size_t &i, const RectF &r, float tw, float th);

static QMatrix4x4 saturationMatrix(qreal saturation)
{
    QMatrix4x4 m;
    if (!qFuzzyCompare(saturation, 1.0)) {
        const qreal r = (1.0 - saturation) * 0.2126;
        const qreal g = (1.0 - saturation) * 0.7152;
        const qreal b = (1.0 - saturation) * 0.0722;
        m = QMatrix4x4(r + saturation, r, r, 0.0,
                       g, g + saturation, g, 0.0,
                       b, b, b + saturation, 0.0,
                       0.0, 0.0, 0.0, 1.0);
    }
    return m;
}

ShelfGlassEffect::ShelfGlassEffect()
{
    ensureResources();
    auto *sm = ShaderManager::instance();
    const auto vert = QStringLiteral(":/effects/shelf-glass/shaders/vertex.vert");

    auto loadPass = [&](Pass &p, const QString &frag) {
        p.shader = sm->generateShaderFromFile(ShaderTrait::MapTexture, vert, frag);
        if (!p.shader)
            return false;
        p.mvpMatrixLocation = p.shader->uniformLocation("modelViewProjectionMatrix");
        p.offsetLocation = p.shader->uniformLocation("offset");
        p.halfpixelLocation = p.shader->uniformLocation("halfpixel");
        return true;
    };
    if (!loadPass(m_downsamplePass, QStringLiteral(":/effects/shelf-glass/shaders/downsample.frag"))
        || !loadPass(m_upsamplePass, QStringLiteral(":/effects/shelf-glass/shaders/upsample.frag"))) {
        qCWarning(SHELF_GLASS) << "failed to load blur pass shaders";
        return;
    }

    m_onscreenPass.shader = sm->generateShaderFromFile(ShaderTrait::MapTexture,
                                                       QStringLiteral(":/effects/shelf-glass/shaders/onscreen.vert"),
                                                       QStringLiteral(":/effects/shelf-glass/shaders/onscreen_glass.frag"));
    if (!m_onscreenPass.shader) {
        qCWarning(SHELF_GLASS) << "failed to load glass onscreen shader";
        return;
    }
    auto &o = m_onscreenPass;
    o.mvpMatrixLocation = o.shader->uniformLocation("modelViewProjectionMatrix");
    o.colorMatrixLocation = o.shader->uniformLocation("colorMatrix");
    o.offsetLocation = o.shader->uniformLocation("offset");
    o.halfpixelLocation = o.shader->uniformLocation("halfpixel");
    o.boxLocation = o.shader->uniformLocation("box");
    o.cornerRadiusLocation = o.shader->uniformLocation("cornerRadius");
    o.opacityLocation = o.shader->uniformLocation("opacity");
    o.lensBandLocation = o.shader->uniformLocation("lensBand");
    o.lensStrengthLocation = o.shader->uniformLocation("lensStrength");
    o.textureSizeLocation = o.shader->uniformLocation("textureSize");
    o.dimLocation = o.shader->uniformLocation("dim");
    o.toneLocation = o.shader->uniformLocation("tone");
    o.veilGreyLocation = o.shader->uniformLocation("veilGrey");
    o.veilLocation = o.shader->uniformLocation("veil");
    o.ceilingLocation = o.shader->uniformLocation("ceiling");

    m_noisePass.shader = sm->generateShaderFromFile(ShaderTrait::MapTexture, QStringLiteral(":/effects/shelf-glass/shaders/onscreen.vert"),
                                                    QStringLiteral(":/effects/shelf-glass/shaders/noise.frag"));
    if (!m_noisePass.shader) {
        qCWarning(SHELF_GLASS) << "failed to load noise shader";
        return;
    }
    m_noisePass.mvpMatrixLocation = m_noisePass.shader->uniformLocation("modelViewProjectionMatrix");
    m_noisePass.noiseTextureSizeLocation = m_noisePass.shader->uniformLocation("noiseTextureSize");
    m_noisePass.boxLocation = m_noisePass.shader->uniformLocation("box");
    m_noisePass.cornerRadiusLocation = m_noisePass.shader->uniformLocation("cornerRadius");

    // Same strength table as KWin's blur: {minOffset, maxOffset, expandSize} per downsample level.
    m_blurOffsets = {{1.0, 2.0, 10}, {2.0, 3.0, 20}, {2.0, 5.0, 50}, {3.0, 8.0, 150}};
    const int steps = 15;
    int remaining = steps;
    float offsetSum = 0;
    for (const auto &b : m_blurOffsets)
        offsetSum += b.maxOffset - b.minOffset;
    for (int i = 0; i < m_blurOffsets.size(); ++i) {
        int n = std::ceil((m_blurOffsets[i].maxOffset - m_blurOffsets[i].minOffset) / offsetSum * steps);
        remaining -= n;
        if (remaining < 0)
            n += remaining;
        const float diff = m_blurOffsets[i].maxOffset - m_blurOffsets[i].minOffset;
        for (int j = 1; j <= n; ++j)
            m_blurStrengthValues.append({i + 1, m_blurOffsets[i].minOffset + diff / n * j});
    }

    m_dbus = new GlassDBus(this);
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/ShelfGlass"), m_dbus,
                                                 QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals
                                                     | QDBusConnection::ExportAllSlots);
    // compositor frame timing (always available, idle until Start) and, in the nested harness only, gesture injection
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/ShelfFrames"), new FramesDBus(this),
                                                 QDBusConnection::ExportAllSlots);
    m_hotCorners = new HotCorners(this, m_dbus->m_reveal);
    m_unlock = new UnlockAnimation(this);
    m_saverFade = new SaverFade(this);
    new ShellGestures(m_dbus, this);
    m_dbus->m_bar = new FullScreenBar(m_dbus, this);
    new TextField(this);
    if (DevInputDBus::enabled())
        QDBusConnection::sessionBus().registerObject(QStringLiteral("/ShelfDevInput"), new DevInputDBus(this),
                                                     QDBusConnection::ExportAllSlots);
    reconfigure(ReconfigureAll);
    trackLayerSurfaces();

    waylandServer()->backgroundEffectManager()->addBlurCapability();
    const auto watchRate = [this](LogicalOutput *o) {
        connect(o, &LogicalOutput::currentModeChanged, this, [this] {
            for (EffectWindow *w : effects->stackingOrder())
                tellStretch(w);
        });
    };
    for (LogicalOutput *o : effects->screens())
        watchRate(o);
    connect(effects, &EffectsHandler::screenAdded, this, watchRate);
    connect(effects, &EffectsHandler::windowAdded, this, &ShelfGlassEffect::slotWindowAdded);
    connect(effects, &EffectsHandler::windowDeleted, this, &ShelfGlassEffect::slotWindowDeleted);
    connect(effects, &EffectsHandler::viewRemoved, this, &ShelfGlassEffect::slotViewRemoved);
    // Sleep can empty the graphics memory: blur again instead of showing a kept texture (contents unknown after waking)
    if (Session *session = kwinApp()->session())
        connect(session, &Session::awoke, this, [this] {
            effects->makeOpenGLContextCurrent();   // the textures go with their data
            for (auto &[w, data] : m_windows)
                data.render.clear();
            effects->addRepaintFull();
        });
    for (EffectWindow *w : effects->stackingOrder())
        slotWindowAdded(w);

    m_valid = true;
}

ShelfGlassEffect::~ShelfGlassEffect()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/ShelfGlass"));
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/ShelfFrames"));
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/ShelfDevInput"));
    if (!m_freeTimers.empty() || !m_pendingTimers.empty()) {
        effects->makeOpenGLContextCurrent();
        for (const GpuTimer &t : m_pendingTimers)
            glDeleteQueries(TimerMarks, t.q);
        for (const GpuTimer &t : m_freeTimers)
            glDeleteQueries(TimerMarks, t.q);
    }
    waylandServer()->backgroundEffectManager()->removeBlurCapability();
    // Give back corner radii we set, so a different effect/decoration starts from a clean state.
    for (auto &[w, managed] : m_cornerManaged)
        if (managed && w->window())
            w->window()->setBorderRadius(BorderRadius());
}

bool ShelfGlassEffect::supported()
{
    return effects->isOpenGLCompositing() && !qEnvironmentVariableIsSet("SHELF_SAFE_MODE");   // startshelf --safe
}

bool ShelfGlassEffect::enabledByDefault()
{
    return false; // enabled explicitly by the Shelf session's kwinrc overlay, never in stock Plasma
}

void ShelfGlassEffect::reconfigure(ReconfigureFlags)
{
    const KConfigGroup cfg(effects->config(), QStringLiteral("Effect-shelf-glass"));
    // BlurRadius (px, token default 40) -> KWin strength 1..15. 40 px ~ strength 12; calibrate in M2.
    const double radius = cfg.readEntry("BlurRadius", double(shelf::tokens::glassBlurRadius));
    m_blurStrength = std::clamp(int(std::lround(radius * 12.0 / 40.0)), 1, 15);
    const double centerRadius = cfg.readEntry("CenterBlurRadius", double(shelf::tokens::glassCenterBlurRadius));
    m_centerStrength = std::clamp(int(std::lround(centerRadius * 12.0 / 40.0)), 1, 15);
    const double clearRadius = cfg.readEntry("ClearBlurRadius", double(shelf::tokens::glassClearBlurRadius));
    m_clearStrength = std::clamp(int(std::lround(clearRadius * 12.0 / 40.0)), 1, 15);
    m_clearColorMatrix = saturationMatrix(cfg.readEntry("ClearSaturation", double(shelf::tokens::glassClearSaturation)));
    m_dockDarkColorMatrix = saturationMatrix(cfg.readEntry("DockSaturationDark", double(shelf::tokens::glassDockSaturationDark)));
    m_colorMatrix = saturationMatrix(cfg.readEntry("Saturation", double(shelf::tokens::glassSaturation)));
    m_menuColorMatrix[0] = saturationMatrix(shelf::tokens::glassMenuToneLightSaturation);
    m_menuColorMatrix[1] = saturationMatrix(shelf::tokens::glassMenuToneDarkSaturation);
    m_centerColorMatrix = saturationMatrix(cfg.readEntry("CenterSaturation", double(shelf::tokens::glassCenterSaturation)));
    m_noiseStrength = std::clamp(int(std::lround(cfg.readEntry("Noise", double(shelf::tokens::glassNoise)) * 255)), 0, 14);
    m_lensBand = cfg.readEntry("LensBand", double(shelf::tokens::glassEdgeLensBand));
    m_lensStrength = cfg.readEntry("LensStrength", double(shelf::tokens::glassEdgeLensMax));
    m_windowRadius = cfg.readEntry("WindowRadius", double(shelf::tokens::windowRadius));
    m_clipAllWindows = cfg.readEntry("ClipAllWindows", true);
    // Apps with see-through windows that don't ask for blur, as no Firefox does on Linux: Zen with a transparency mod
    m_blurBehind = cfg.readEntry("BlurBehind", QStringList{QStringLiteral("app.zen_browser.zen"), QStringLiteral("zen")});
    m_lightBlur = cfg.readEntry("LightBlur", QStringList{QStringLiteral("org.shelf.terminal")});
    for (QString &c : m_blurBehind)
        c = c.trimmed().toLower();
    m_frameBudgetMs = cfg.readEntry("FrameBudgetMs", double(shelf::tokens::glassFrameBudgetMs));
    m_offBudgetMs = cfg.readEntry("OffBudgetMs", double(shelf::tokens::glassOffBudgetMs));   // 0: one frame of the fastest screen
    m_retryDelay = std::chrono::seconds(shelf::tokens::glassQualityRetrySec);
    m_probing = false;
    m_legacyTiming = cfg.readEntry("TimingMethod", QString()).toLower() == u"legacy";
    m_blitCopy = cfg.readEntry("CopyMethod", QString()).toLower() == u"blit";
    m_cache = cfg.readEntry("Cache", true);
    m_frames.clear();

    const QString q = cfg.readEntry("Quality", QStringLiteral("auto")).toLower();
    m_autoQuality = (q == u"auto");
    m_maxQuality = q == u"off" ? Quality::Off : q == u"reduced" ? Quality::Reduced : Quality::Full;
    m_quality = m_maxQuality;
    m_fixedBudget = cfg.hasKey("FrameBudgetMs");
    begin();
    m_windowGpuTime = {};
    m_windowFrames = 0;
    m_cheapWindows = 0;
    applyQuality();
    if (m_dbus)
        m_dbus->setQuality(int(m_quality));

    for (auto &[w, _] : m_cornerManaged) {
        updateBlurRegion(w);
        applyCornerPolicy(w);
    }
    effects->addRepaintFull();
}

int ShelfGlassEffect::fastestScreen() const
{
    int mHz = 60000;
    for (LogicalOutput *o : effects->screens())
        mHz = std::max(mHz, int(o->refreshRate()));
    return mHz;
}

double ShelfGlassEffect::budget() const
{
    return m_fixedBudget ? m_frameBudgetMs : GlassQuality::budgetMs(m_frameBudgetMs, fastestScreen());
}

// What was measured is kept per card and size of the largest screen: another card, or a much larger monitor, is measured again.
static KConfigGroup measured(const GLPlatform *gl, QSize size)
{
    static KConfig file(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/shelf/glass.conf"), KConfig::SimpleConfig);
    return file.group(QStringLiteral("%1 %2x%3").arg(QString::fromUtf8(gl->glRendererString())).arg(size.width()).arg(size.height()));
}

static QSize largestScreen()
{
    QSize s;
    for (LogicalOutput *o : effects->screens())
        if (const QSize p = o->pixelSize(); p.width() * p.height() > s.width() * s.height())
            s = p;
    return s;
}

void ShelfGlassEffect::begin()
{
    effects->makeOpenGLContextCurrent();
    const EglContext *ctx = effects->openglContext();
    if (!ctx)
        return;
    m_canTime = m_legacyTiming || ctx->supportsTimerQueries();
    // SHELF_GLASS_MEASURE=1: nested tests have only the processor, and let it be measured like a card
    m_software = ctx->isSoftwareRenderer() && !qEnvironmentVariableIsSet("SHELF_GLASS_MEASURE");
    if (!m_autoQuality)
        return;
    if (m_software) {
        // Every blurred pixel would be the processor's: flat, and no tries at more (KWin leaves its own blur and animations out, too)
        m_maxQuality = m_quality = Quality::Off;
        m_autoQuality = false;
        return;
    }
    const KConfigGroup known = measured(ctx->glPlatform(), largestScreen());
    m_fullMs = known.readEntry("Full", -1.0);
    m_reducedMs = known.readEntry("Reduced", -1.0);
    if (m_fullMs < 0) {   // the first login on this card: once the desktop is there and quiet
        QTimer::singleShot(8000, this, [this] {
            if (m_fullMs < 0 && m_autoQuality)
                measure();
        });
        return;
    }
    m_quality = Quality(GlassQuality::start(m_fullMs, m_reducedMs, m_frameBudgetMs, fastestScreen()));
    if (m_quality < m_maxQuality) {   // known to be slow: no try after a minute, which would only stutter
        m_retryDelay = std::chrono::seconds(shelf::tokens::glassQualityRetryMaxSec);
        m_retryAt = std::chrono::steady_clock::now() + m_retryDelay;
    }
}

// Times the blur of a whole screen at both levels, off screen: the same passes, textures and shaders as blur(). By the clock around
// glFinish and not with timer queries, which some drivers don't have.
void ShelfGlassEffect::measure()
{
    effects->makeOpenGLContextCurrent();
    const QSize size = largestScreen();
    if (size.isEmpty() || !EglContext::currentContext())
        return;
    auto time = [&](int strength) {
        const auto &v = m_blurStrengthValues[strength - 1];
        std::vector<std::unique_ptr<GLTexture>> textures;
        std::vector<std::unique_ptr<GLFramebuffer>> framebuffers;
        for (int i = 0; i <= v.iteration; ++i) {
            auto t = GLTexture::allocate(GL_RGBA8, (size / (1 << i)).expandedTo(QSize(1, 1)));
            if (!t)
                return -1.0;
            t->setFilter(GL_LINEAR);
            t->setWrapMode(GL_CLAMP_TO_EDGE);
            auto f = std::make_unique<GLFramebuffer>(t.get());
            if (!f->valid())
                return -1.0;
            textures.push_back(std::move(t));
            framebuffers.push_back(std::move(f));
        }
        GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
        QMatrix4x4 projection;
        projection.ortho(QRectF(QPointF(), QSizeF(size)));
        const auto draw = [&](Pass &p, GLTexture *from, GLFramebuffer *to) {
            p.shader->setUniform(p.halfpixelLocation, QVector2D(0.5 / from->width(), 0.5 / from->height()));
            from->bind();
            GLFramebuffer::pushFramebuffer(to);
            vbo->draw(GL_TRIANGLES, 0, 6);
            GLFramebuffer::popFramebuffer();
        };
        QList<double> rounds;
        for (int round = 0; round < 12; ++round) {   // the first ones compile the shaders and wake the card up
            glFinish();
            const auto from = std::chrono::steady_clock::now();
            vbo->reset();
            vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));
            auto map = vbo->map<GLVertex2D>(6);
            if (!map)
                return -1.0;
            size_t n = 0;
            appendQuad(*map, n, RectF(0, 0, size.width(), size.height()), size.width(), size.height());
            vbo->unmap();
            vbo->bindArrays();
            for (Pass *p : {&m_downsamplePass, &m_upsamplePass}) {
                ShaderManager::instance()->pushShader(p->shader.get());
                p->shader->setUniform(p->mvpMatrixLocation, projection);
                p->shader->setUniform(p->offsetLocation, float(v.offset));
                if (p == &m_downsamplePass)
                    for (size_t i = 1; i < framebuffers.size(); ++i)
                        draw(*p, textures[i - 1].get(), framebuffers[i].get());
                else
                    for (size_t i = framebuffers.size() - 1; i > 0; --i)
                        draw(*p, textures[i].get(), framebuffers[i - 1].get());
                ShaderManager::instance()->popShader();
            }
            vbo->unbindArrays();
            glFinish();
            rounds << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            if (round >= 2 && rounds.last() > 100)   // clear enough; never by the first, which has the compiling in it
                break;
        }
        // the best one: whatever else drew at that moment only makes it longer
        return *std::ranges::min_element(rounds);
    };
    m_fullMs = time(m_blurStrength);
    m_reducedMs = time(reducedStrength());
    if (m_fullMs < 0 || m_reducedMs < 0) {
        m_fullMs = -1;
        return;
    }
    KConfigGroup g = measured(effects->openglContext()->glPlatform(), size);
    g.writeEntry("Full", m_fullMs);
    g.writeEntry("Reduced", m_reducedMs);
    g.sync();
    const Quality q = Quality(GlassQuality::start(m_fullMs, m_reducedMs, m_frameBudgetMs, fastestScreen()));
    qCInfo(SHELF_GLASS) << "glass: a full-screen blur takes" << m_fullMs << "ms, reduced" << m_reducedMs << "ms -> quality" << int(q);
    if (q < m_quality) {
        setQuality(q);
        m_retryDelay = std::chrono::seconds(shelf::tokens::glassQualityRetryMaxSec);
        m_retryAt = std::chrono::steady_clock::now() + m_retryDelay;
    }
}

int ShelfGlassEffect::reducedStrength() const
{
    return std::max(std::min(m_blurStrength, 3), m_blurStrength - 5);   // never so sharp that text behind a menu can be read
}

void ShelfGlassEffect::applyQuality()
{
    int strength = m_blurStrength;
    if (m_quality == Quality::Reduced) // drop to the top of the previous downsample level
        strength = reducedStrength();
    const auto &v = m_blurStrengthValues[strength - 1];
    m_iterationCount = v.iteration;
    m_offset = v.offset;
    m_expandSize = m_blurOffsets[m_iterationCount - 1].expandSize;
    const auto &c = m_blurStrengthValues[std::min(strength, m_centerStrength) - 1];
    m_centerIterations = c.iteration;
    m_centerOffset = c.offset;
    const auto &clear = m_blurStrengthValues[std::min(strength, m_clearStrength) - 1];
    m_clearIterations = clear.iteration;
    m_clearOffset = clear.offset;
    if (!m_windows.empty())
        effects->makeOpenGLContextCurrent();
    for (auto &[w, data] : m_windows) {
        if (data.blurItem)
            data.blurItem->setPixelsToExpandRepaintsBelowOpaqueRegions(m_expandSize);
        data.render.clear(); // texture chain length changes with iteration count
    }
    qCInfo(SHELF_GLASS) << "quality" << int(m_quality) << "strength" << strength << "iterations" << m_iterationCount;
}

void ShelfGlassEffect::setQuality(Quality q)
{
    m_quality = q;
    m_cheapWindows = 0;
    m_windowGpuTime = {};
    m_windowFrames = 0;
    applyQuality();
    if (m_dbus)
        m_dbus->setQuality(int(q));
    effects->addRepaintFull();
}

// Wallpaper Engine's player (shell/backend/livewallpaper.h) lies below the see-through desktop and moves with it
static constexpr QStringView kLivePlayer = u"linux-wallpaperengine";
static bool isWallpaper(const QString &scope) { return scope == u"shelf-desktop" || scope == kLivePlayer || scope.startsWith(Spaces::kScope); }

QString ShelfGlassEffect::shelfScope(const EffectWindow *w) const
{
    SurfaceInterface *s = w->surface();
    return s ? m_shelfScopes.value(s) : QString();
}

// KWin doesn't export LayerShellV1Window, so listen on the exported protocol object instead and remember the
// namespace of every shelf-* layer surface. Surfaces created before this effect loaded are not seen (they get
// plain blur until shelf-shell restarts); in a Shelf session the effect loads with KWin, before shelf-shell.
void ShelfGlassEffect::trackLayerSurfaces()
{
    auto *shell = waylandServer()->findChild<LayerShellV1Interface *>();
    if (!shell) {
        qCWarning(SHELF_GLASS) << "no layer-shell global found; Shelf surfaces will get plain blur";
        return;
    }
    connect(shell, &LayerShellV1Interface::surfaceCreated, this, [this](LayerSurfaceV1Interface *ls) {
        const QString scope = ls->scope();
        if (!scope.startsWith(u"shelf-") && scope != kLivePlayer)
            return;
        SurfaceInterface *surface = ls->surface();
        m_shelfScopes.insert(surface, scope);
        connect(ls, &QObject::destroyed, this, [this, surface] { m_shelfScopes.remove(surface); });
    });
}

static bool isTiledScope(const QString &scope)
{
    for (const char *t : shelf::tokens::glassTiledSurfaces)
        if (scope.startsWith(QLatin1String(t)))
            return true;
    return false;
}

void ShelfGlassEffect::applyCornerPolicy(EffectWindow *w)
{
    Window *win = w->window();
    if (!win)
        return;
    std::optional<qreal> radius;
    bool own = false;   // draws its frame itself

    const QString scope = shelfScope(w);
    if (!scope.isEmpty()) {
        for (const auto &s : shelf::tokens::glassSurfaces) {
            if (scope.startsWith(QLatin1String(s.scope))) {
                if (isTiledScope(scope)) { // full-screen surface: tiles are rounded in the shader, don't clip the window
                    radius = 0.0;
                    break;
                }
                RectF g = w->frameGeometry();
                if (auto it = m_windows.find(w); it != m_windows.end() && it->second.content && !it->second.content->isEmpty())
                    g = it->second.content->boundingRect();
                radius = s.radius < 0 ? std::min(g.width(), g.height()) / 2.0 : qreal(s.radius);
                break;
            }
        }
    } else if (m_clipAllWindows && !w->hasDecoration() && (w->isNormalWindow() || w->isDialog())
               && !w->isPopupWindow() && !w->isSpecialWindow()) {
        // Client-side decorated app: round it ourselves (SSD windows get the radius from shelf-decoration).
        radius = w->isFullScreen() ? 0.0 : qreal(m_windowRadius);
        own = true;
    }
    if (!own)
        m_csdShadows.erase(w);
    else if (!m_csdShadows.contains(w) && win->windowItem() && CsdShadow::wanted(win))
        m_csdShadows.emplace(w, std::make_unique<CsdShadow>(win, m_dark));

    if (!radius) {
        if (m_cornerManaged[w]) { // policy no longer applies (e.g. gained a decoration): hand back
            win->setBorderRadius(BorderRadius());
            m_cornerManaged[w] = false;
        }
        return;
    }
    win->setBorderRadius(*radius > 0 ? BorderRadius(*radius) : BorderRadius());
    m_cornerManaged[w] = true;
}

// Its main windows only: menus and tooltips have shadows of their own in their surface, which would be blurred with them
bool ShelfGlassEffect::wantsBlurBehind(const EffectWindow *w) const
{
    if (m_blurBehind.isEmpty() || !w->surface() || !w->isNormalWindow() || w->isPopupWindow() || w->isSpecialWindow())
        return false;
    const Window *win = w->window();
    return win && (m_blurBehind.contains(win->resourceClass().toLower()) || m_blurBehind.contains(win->desktopFileName().toLower()));
}

// what the app doesn't call opaque, in the window's coordinates: a page that covers everything costs no blur
RegionF ShelfGlassEffect::seeThrough(const EffectWindow *w) const
{
    RegionF region = w->contentsRect();
    if (const SurfaceInterface *s = w->surface()) {
        const QPointF at = w->window()->bufferGeometry().topLeft() - w->window()->frameGeometry().topLeft();
        region -= s->opaque().translated(at);
    }
    return region;
}

void ShelfGlassEffect::updateBlurRegion(EffectWindow *w)
{
    std::optional<RegionF> content;
    std::optional<RegionF> frame;
    QRectF ownGlass;

    if (SurfaceInterface *surface = w->surface()) {
        if (!surface->blurRegion().isEmpty())
            content = surface->blurRegion();
    }
    if (auto internal = w->internalWindow()) {
        const auto property = internal->property("kwin_blur");
        if (property.isValid())
            content = property.value<RegionF>();
        ownGlass = internal->property("shelfGlass").toRectF();   // KWin's outline (kwin/outline/outline.qml)
        if (!ownGlass.isEmpty())
            content = RegionF(RectF(ownGlass));
    }
    // Only token-listed Shelf surfaces are glass; they cover their whole shape unless they set a blur region.
    // Tiled surfaces (CC, NC, banners) are full-screen overlays whose glass is only their tiles: no region means
    // no tiles, not "the whole screen" (an empty Notification Center frosted everything).
    const QString scope = shelfScope(w);
    bool shelf = false;
    for (const auto &s : shelf::tokens::glassSurfaces)
        shelf = shelf || (!scope.isEmpty() && scope.startsWith(QLatin1String(s.scope)));
    if (shelf && !content && !isTiledScope(scope))
        content = RegionF();

    const bool behindApp = !content && scope.isEmpty() && wantsBlurBehind(w) && !seeThrough(w).isEmpty();
    if (behindApp)
        content = RegionF();

    if (w->decorationHasAlpha() && decorationSupportsBlurBehind(w))
        frame = decorationBlurRegion(w);

    // nearly all: apps leave out the rounded corners
    bool wholeFrame = false;
    if (content && !behindApp && w->decoration() && scope.isEmpty()) {
        const RectF inside = w->contentsRect();
        qreal area = content->isEmpty() ? inside.width() * inside.height() : 0;
        for (const RectF &r : (content->translated(inside.topLeft()) & inside).rects())
            area += r.width() * r.height();
        wholeFrame = area > 0.95 * inside.width() * inside.height();
    }
    if (w->decoration() && w->decoration()->property("shelfSeeThrough").toBool() != wholeFrame)
        w->decoration()->setProperty("shelfSeeThrough", wholeFrame);   // shelf-decoration paints its band accordingly

    if (content || frame) {
        GlassWindowData &data = m_windows[w];
        data.content = content;
        data.wholeFrame = wholeFrame;
        data.frame = frame;
        data.behindApp = behindApp;
        data.lightBlur = scope.isEmpty() && w->window()
            && (m_lightBlur.contains(w->window()->resourceClass().toLower()) || m_lightBlur.contains(w->window()->desktopFileName().toLower()));
        data.shelfSurface = shelf || !ownGlass.isEmpty();
        data.whiteInk = shelf && std::any_of(std::begin(shelf::tokens::glassDarkDimSurfaces), std::end(shelf::tokens::glassDarkDimSurfaces),
                                             [&](const char *s) { return scope.startsWith(QLatin1String(s)); });
        data.alwaysWhiteInk = shelf && std::any_of(std::begin(shelf::tokens::glassLightDimSurfaces), std::end(shelf::tokens::glassLightDimSurfaces),
                                                   [&](const char *s) { return scope.startsWith(QLatin1String(s)); });
        data.clearDim = shelf && std::any_of(std::begin(shelf::tokens::glassClearDimSurfaces), std::end(shelf::tokens::glassClearDimSurfaces),
                                             [&](const char *s) { return scope.startsWith(QLatin1String(s)); });
        data.menuTone = shelf && std::any_of(std::begin(shelf::tokens::glassMenuToneSurfaces), std::end(shelf::tokens::glassMenuToneSurfaces),
                                             [&](const char *s) { return scope.startsWith(QLatin1String(s)); });
        data.firstPanel = -1;
        for (const auto &p : shelf::tokens::glassPanelTiles) {
            if (shelf && scope.startsWith(QLatin1String(p.scope)))
                data.firstPanel = p.first;
        }
        data.centerBlur = shelf && std::any_of(std::begin(shelf::tokens::glassCenterBlurSurfaces), std::end(shelf::tokens::glassCenterBlurSurfaces),
                                               [&](const char *s) { return scope.startsWith(QLatin1String(s)); });
        data.clearBlur = shelf && std::any_of(std::begin(shelf::tokens::glassClearBlurSurfaces), std::end(shelf::tokens::glassClearBlurSurfaces),
                                               [&](const char *s) { return scope.startsWith(QLatin1String(s)); });
        data.tiled = !ownGlass.isEmpty() || (shelf && isTiledScope(scope));
        data.tileRadius = ownGlass.isEmpty() ? 0 : w->internalWindow()->property("shelfGlassRadius").toReal();
        for (const auto &s : shelf::tokens::glassSurfaces)
            if (scope.startsWith(QLatin1String(s.scope)))
                data.tileRadius = s.radius < 0 ? 1e6 : s.radius;
        data.tileRules.clear();
        for (const auto &tr : shelf::tokens::glassTileRadii) {
            if (tr.count <= 0 || !scope.startsWith(QLatin1String(tr.scope)))
                continue;
            GlassWindowData::TileRule rule{tr.width, tr.height, {}};
            for (int i = 0; i < tr.count; ++i)
                rule.radii.append(tr.radii[i]);
            data.tileRules.append(rule);
        }
        if (!data.blurItem)
            data.blurItem = std::make_unique<BackgroundEffectItem>(w->windowItem());
        data.blurItem->setPixelsToExpandRepaintsBelowOpaqueRegions(m_expandSize);
        data.blurItem->setEffectBoundingRect(blurRegion(w).boundingRect());
    } else if (auto it = m_windows.find(w); it != m_windows.end()) {
        effects->makeOpenGLContextCurrent();
        m_windows.erase(it);
    }
}

// KWin's TimeLine counts whole milliseconds and drops the rest of every frame (genie.h), so what a scripted effect animates runs
// long: by 4 % at 240 Hz and 11 % at 180. (At 200 Hz the frame is 5 ms sharp: nothing is lost on a virtual output, up to 11 % with
// a real screen's scatter; left alone.) A script cannot ask for the refresh rate; windowmotion reads the factor from this role of the window and shortens its durations by it.
static constexpr int StretchRole = 0x53480001;   // main.js has the same number
static double timelineStretch(uint32_t mHz)
{
    if (mHz == 0)
        return 1;
    const double frame = 1e6 / mHz, whole = std::floor(frame + 0.05);
    return whole < 1 ? 1 : std::max(1.0, frame / whole);
}

void ShelfGlassEffect::tellStretch(EffectWindow *w)
{
    LogicalOutput *o = w->screen();
    const double s = o ? timelineStretch(o->refreshRate()) : 1;
    if (w->data(StretchRole).toDouble() != s)
        w->setData(StretchRole, s);
}

void ShelfGlassEffect::slotWindowAdded(EffectWindow *w)
{
    Spaces::place(w->window(), shelfScope(w));
    tellStretch(w);
    if (SurfaceInterface *surf = w->surface()) {
        m_blurChangedConnections[w] = connect(surf, &SurfaceInterface::blurChanged, this, [this, w]() {
            updateBlurRegion(w);
            applyCornerPolicy(w); // capsule radius follows the region
        });
        connect(surf, &SurfaceInterface::opaqueChanged, w, [this, w]() {
            if (wantsBlurBehind(w))
                updateBlurRegion(w);
        });
    }
    if (auto internal = w->internalWindow()) {
        internal->installEventFilter(this);
        // the glass moves with the picture it belongs to: read again when a frame of it is done
        if (internal->metaObject()->indexOfProperty("shelfGlass") >= 0 && internal->metaObject()->indexOfSignal("frameSwapped()") >= 0)
            connect(internal, SIGNAL(frameSwapped()), this, SLOT(slotInternalFrame()), Qt::UniqueConnection);
    }
    if (w->decoration()) {
        connect(w->decoration(), &KDecoration3::Decoration::blurRegionChanged, this, [this, w]() {
            updateBlurRegion(w);
        });
    }
    connect(w, &EffectWindow::windowDecorationChanged, this, [this, w]() {
        updateBlurRegion(w);
        applyCornerPolicy(w);
    });
    connect(w, &EffectWindow::windowFullScreenChanged, this, [this](EffectWindow *ew) { applyCornerPolicy(ew); });
    if (Window *win = w->window()) {   // the margin an app paints its shadow in comes with its first picture, or later
        connect(win, &Window::bufferGeometryChanged, w, [this, w, win] {
            if (!m_csdShadows.contains(w) && CsdShadow::wanted(win))
                applyCornerPolicy(w);
        });
        connect(win, &Window::shadowChanged, w, [this, w, win] {
            if (win->shadow())
                m_csdShadows.erase(w);
        });
    }
    connect(w, &EffectWindow::windowFrameGeometryChanged, this, [this](EffectWindow *ew) {
        tellStretch(ew);               // it may be on another display now
        if (!shelfScope(ew).isEmpty()) // pills track their height
            applyCornerPolicy(ew);
        else if (wantsBlurBehind(ew))
            updateBlurRegion(ew);
    });
    m_cornerManaged.try_emplace(w, false);
    updateBlurRegion(w);
    applyCornerPolicy(w);
    // Shelf's surfaces animate themselves (QML + SetSurfaceMotion). KWin's scale effect would zoom every one of them
    // in from 0.92 on map and replay its last frame zooming out on unmap, with forced blur: a ghost panel after
    // Spotlight/menus had already faded out. Grabbing both roles makes it leave them alone (it also cancels a
    // scale-in that started before this slot ran).
    if (!shelfScope(w).isEmpty()) {
        w->setData(WindowAddedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
        w->setData(WindowClosedGrabRole, QVariant::fromValue(static_cast<void *>(this)));
    }
}

void ShelfGlassEffect::slotWindowDeleted(EffectWindow *w)
{
    if (auto it = m_windows.find(w); it != m_windows.end()) {
        effects->makeOpenGLContextCurrent();
        m_windows.erase(it);
    }
    if (auto it = m_blurChangedConnections.find(w); it != m_blurChangedConnections.end()) {
        disconnect(*it);
        m_blurChangedConnections.erase(it);
    }
    m_cornerManaged.erase(w);
    m_csdShadows.erase(w);
    for (auto &[view, f] : m_frames) {
        f.previous.remove(w);
        f.current.removeIf([w](const FrameWindow &fw) { return fw.window == w; });
    }
}

void ShelfGlassEffect::slotViewRemoved(RenderView *view)
{
    m_frames.erase(view);
    for (auto &[w, data] : m_windows) {
        if (auto it = data.render.find(view); it != data.render.end()) {
            effects->makeOpenGLContextCurrent();
            data.render.erase(it);
        }
    }
}

void ShelfGlassEffect::slotInternalFrame()
{
    auto internal = qobject_cast<QWindow *>(sender());
    EffectWindow *w = internal ? effects->findWindow(internal) : nullptr;
    if (!w)
        return;
    const QRectF now = internal->property("shelfGlass").toRectF();
    const auto it = m_windows.find(w);
    const QRectF before = it != m_windows.end() && it->second.content ? QRectF(it->second.content->boundingRect()) : QRectF();
    if (now == before)
        return;
    updateBlurRegion(w);
    w->addRepaintFull();
}

bool ShelfGlassEffect::eventFilter(QObject *watched, QEvent *event)
{
    auto internal = qobject_cast<QWindow *>(watched);
    if (internal && event->type() == QEvent::DynamicPropertyChange
        && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == "kwin_blur") {
        if (auto w = effects->findWindow(internal))
            updateBlurRegion(w);
    }
    return false;
}

bool ShelfGlassEffect::decorationSupportsBlurBehind(const EffectWindow *w) const
{
    return w->decoration() && !w->decoration()->blurRegion().isNull();
}

RegionF ShelfGlassEffect::decorationBlurRegion(const EffectWindow *w) const
{
    if (!decorationSupportsBlurBehind(w))
        return RegionF();
    const RegionF decorationRegion = RegionF(w->decoration()->rect()) - w->contentsRect();
    return decorationRegion.intersected(RegionF(w->decoration()->blurRegion()));
}

RegionF ShelfGlassEffect::blurRegion(EffectWindow *w) const
{
    RegionF region;
    if (auto it = m_windows.find(w); it != m_windows.end()) {
        const auto &content = it->second.content;
        const auto &frame = it->second.frame;
        if (content) {
            if (it->second.wholeFrame && w->decoration())
                region = RectF(QPointF(), w->frameGeometry().size());
            else if (it->second.behindApp)
                region = seeThrough(w);
            else if (content->isEmpty())
                region = w->contentsRect();
            else if (w->decoration())
                region = content->translated(w->contentsRect().topLeft()) & w->contentsRect();
            else
                region = *content & w->contentsRect();
            if (frame)
                region += *frame;
        } else if (frame) {
            region = *frame;
        }
    }
    return region;
}

void ShelfGlassEffect::prePaintScreen(ScreenPrePaintData &data)
{
    m_currentView = data.view;
    m_drewThisFrame = false;
    if (DesktopReveal *r = desktopReveal())
        r->advance();
    if (SourceZoom *z = sourceZoom(); z && z->animating()) {
        z->advance();
        data.mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS;
    }
    if (m_unlock && m_unlock->animating()) {
        m_unlock->advance();
        data.mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS;
    }
    if (m_cache) {
        ViewFrame &f = m_frames[data.view];
        f.previous.clear();
        for (const FrameWindow &fw : std::as_const(f.current))
            f.previous.insert(fw.window, fw);
        f.current.clear();
    }
    effects->prePaintScreen(data);
    m_covered = coveredByScene(data.screen);   // after the chain: the view has drawn its picture for this frame by now
}

// Mission Control's view is a picture without transparency over the whole display, above every window; KWin draws the
// desktop with all its windows and their glass beneath it all the same, in every frame. The view says that it wants none
// of it (hidesDesktop in MissionControlView.qml); its thumbnails are drawn on their own and don't come from here.
bool ShelfGlassEffect::coveredByScene(LogicalOutput *screen)
{
    auto *scene = qobject_cast<QuickSceneEffect *>(effects->activeFullScreenEffect());
    if (!scene || !scene->isActive() || effects->isScreenLocked())   // the lock screen is always drawn
        return false;
    const QuickSceneView *view = scene->viewForScreen(screen);
    return view && view->isVisible() && !view->isDirty() && view->geometry() == screen->geometry() && view->rootItem()
        && view->rootItem()->property("hidesDesktop").toBool();
}

static bool itemTreeHasRepaints(Item *item, RenderView *view)
{
    if (item->hasRepaints(view))
        return true;
    const auto children = item->childItems();
    for (Item *child : children)
        if (itemTreeHasRepaints(child, view))
            return true;
    return false;
}

void ShelfGlassEffect::prePaintWindow(RenderView *view, EffectWindow *w, WindowPrePaintData &data)
{
    if (DesktopReveal *r = desktopReveal()) {
        QPointF offset;
        qreal opacity = 1;
        if (r->transform(w, &offset, &opacity)) {
            data.setTransformed();
            if (opacity < 1)
                data.setTranslucent();
        }
    }
    if (SourceZoom *z = sourceZoom()) {
        SourceZoom::Paint p;
        if (z->transform(w, &p)) {
            data.setTransformed();
            data.setTranslucent();
        }
    }
    if (m_unlock && m_unlock->animating()) {
        if (isWallpaper(shelfScope(w)))
            data.setTransformed();
        else
            data.setTranslucent();
    }
    effects->prePaintWindow(view, w, data); // the rest of the chain first: its masks and repaints count too
    if (!m_cache || m_covered)   // covered: not recorded, so the first frame without the cover draws all glass anew
        return;
    ViewFrame &f = m_frames[view];
    // Glass windows judge their backdrop now: every window below has been through the whole prePaint chain, and the
    // scene hasn't collected (cleared) the item repaints yet. A window repainting itself doesn't matter.
    if (auto it = m_windows.find(w); it != m_windows.end())
        if (auto r = it->second.render.find(view); r != it->second.render.end())
            r->second.backdropClean = backdropUnchanged(view, w, r->second);
    WindowItem *item = w->windowItem();
    f.current.append(FrameWindow{
        .window = w,
        .bounds = item ? RectF(item->mapToScene(item->boundingRect())) : w->expandedGeometry(),
        .mask = data.mask,
        .repaints = item && itemTreeHasRepaints(item, view),
    });
}

// Conservative: any doubt counts as a change. Repaints are known per item, not where, so a window with pending
// repaints whose bounds (now or last frame) touch the backdrop rect counts as changed.
bool ShelfGlassEffect::backdropUnchanged(RenderView *view, EffectWindow *w, GlassRenderData &render)
{
    const RectF rect = blurRegion(w).boundingRect().translated(w->pos()).adjusted(-1, -1, 1, 1);
    if (rect.isEmpty())
        return false;
    ViewFrame &f = m_frames[view];
    bool clean = true;
    if (OutputLayer *layer = view->layer()) // repaints added on the output (effects->addRepaint, full repaints)
        clean = !layer->deviceRepaints().intersects(view->mapToDeviceCoordinatesAligned(rect));
    QList<EffectWindow *> below;
    for (const FrameWindow &fw : std::as_const(f.current)) {
        const auto prev = f.previous.constFind(fw.window);
        const bool known = prev != f.previous.cend();
        if (!fw.bounds.intersects(rect) && !(known && prev->bounds.intersects(rect)))
            continue;
        below.append(fw.window);
        if (!clean)
            continue;
        if (fw.repaints || !known || prev->bounds != fw.bounds || prev->repaints
            || ((fw.mask | prev->mask) & (PAINT_WINDOW_TRANSFORMED | PAINT_SCREEN_TRANSFORMED | PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS)))
            clean = false;
    }
    if (below != render.below) // something appeared, vanished or restacked under the surface
        clean = false;
    render.below = std::move(below);
    return clean;
}

void ShelfGlassEffect::postPaintScreen()
{
    if (m_drewThisFrame)
        ++m_stats.frames;
    if (DesktopReveal *r = desktopReveal(); r && r->animating())
        effects->addRepaintFull();
    if (SourceZoom *z = sourceZoom(); z && z->animating())
        z->finishFrame();
    if (m_unlock)
        m_unlock->finishFrame();
    if (m_saverFade)
        m_saverFade->finishFrame();
    if (!m_legacyTiming)
        pollTimers();
    else
        drainLegacyQueries();
    if (m_autoQuality && m_drewThisFrame && m_canTime) {
        ++m_windowFrames;
        collectTimings();
    }
    // Below the configured maximum: after the back-off, probe one level up. At Off nothing is drawn (and timed), so
    // without this a single slow window would leave the desktop without glass for the rest of the session.
    if (m_autoQuality && m_canTime && m_quality < m_maxQuality && std::chrono::steady_clock::now() >= m_retryAt) {
        m_probing = true;
        qCInfo(SHELF_GLASS) << "glass: retrying quality" << int(m_quality) + 1;
        setQuality(Quality(int(m_quality) + 1));
    }
    effects->postPaintScreen();
}

// Auto quality: average glass GPU time over 120 drawn frames. Over budget -> step down immediately.
// Under 40% of budget for 5 consecutive windows (~600 frames) -> step back up toward the configured maximum.
void ShelfGlassEffect::drainLegacyQueries()
{
    while (!m_pendingQueries.empty()) {
        auto span = m_pendingQueries.front()->query(); // blocks until the GPU is done
        if (!span)
            break;
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(span->end - span->start);
        m_windowGpuTime += ns;
        m_stats.gpu += ns;
        ++m_stats.gpuSamples;
        m_pendingQueries.pop_front();
    }
    if (m_pendingQueries.size() > 256) // driver never answers: give up measuring rather than leak
        m_pendingQueries.clear();
}

void ShelfGlassEffect::collectTimings()
{

    if (m_windowFrames < 120)
        return;
    const double msPerFrame = std::chrono::duration<double, std::milli>(m_windowGpuTime).count() / m_windowFrames;
    m_windowGpuTime = {};
    m_windowFrames = 0;

    // Reduced is the floor of auto mode: Off only when Reduced alone eats the whole frame (offBudgetMs).
    const double wholeFrame = m_offBudgetMs > 0 ? m_offBudgetMs : GlassQuality::wholeFrameMs(fastestScreen());
    const double budgetMs = budget();
    const bool canDrop = m_quality == Quality::Full || (m_quality == Quality::Reduced && msPerFrame > wholeFrame);
    if (msPerFrame > budgetMs && canDrop) {
        // a failed retry backs off exponentially; a drop after a good stretch starts from the base delay
        using namespace std::chrono;
        m_retryDelay = m_probing ? std::min(m_retryDelay * 2, seconds(shelf::tokens::glassQualityRetryMaxSec))
                                 : seconds(shelf::tokens::glassQualityRetrySec);
        m_retryAt = steady_clock::now() + m_retryDelay;
        m_probing = false;
        qCWarning(SHELF_GLASS) << "glass" << msPerFrame << "ms/frame over budget" << budgetMs << "-> quality"
                               << int(m_quality) - 1 << "retry in" << m_retryDelay.count() << "s";
        setQuality(Quality(int(m_quality) - 1));
    } else if (msPerFrame <= budgetMs) {
        m_probing = false;   // the level holds
        if (msPerFrame < 0.4 * budgetMs && m_quality < m_maxQuality && ++m_cheapWindows >= 5)
            setQuality(Quality(int(m_quality) + 1));
    } else {
        m_probing = false;   // over budget at the floor: stay
        m_cheapWindows = 0;
        // don't keep probing upward from a level that is already over budget
        if (m_quality < m_maxQuality)
            m_retryAt = std::chrono::steady_clock::now() + m_retryDelay;
    }
}

void ShelfGlassEffect::timerBegin()
{
    m_activeTimer = {};
    if (!m_timerQueries) {
        EglContext *ctx = EglContext::currentContext();
        if (!ctx || !ctx->supportsTimerQueries())
            return;
        m_timerQueries = true;
    }
    if (m_freeTimers.empty()) {
        GpuTimer t;
        glGenQueries(TimerMarks, t.q);
        if (!t.q[TimerMarks - 1])
            return;
        m_freeTimers.push_back(t);
    }
    m_activeTimer = m_freeTimers.back();
    m_freeTimers.pop_back();
    timerMark(0);
}

void ShelfGlassEffect::timerMark(int mark)
{
    if (!m_activeTimer.q[0])
        return;
    while (m_activeTimer.next <= mark)
        glQueryCounter(m_activeTimer.q[m_activeTimer.next++], GL_TIMESTAMP);
}

void ShelfGlassEffect::timerEnd()
{
    if (!m_activeTimer.q[0])
        return;
    timerMark(TimerMarks - 1);
    m_pendingTimers.push_back(m_activeTimer);
    m_activeTimer = {};
    if (m_pendingTimers.size() > 256) { // driver never answers: stop measuring rather than leak
        for (const GpuTimer &t : m_pendingTimers)
            glDeleteQueries(TimerMarks, t.q);
        m_pendingTimers.clear();
        m_timerQueries = false;
    }
}

// Non-blocking: take only results the GPU has already written (they complete in submission order).
void ShelfGlassEffect::pollTimers()
{
    while (!m_pendingTimers.empty()) {
        GpuTimer t = m_pendingTimers.front();
        GLint available = 0;
        glGetQueryObjectiv(t.q[TimerMarks - 1], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available)
            break;
        GLuint64 stamp[TimerMarks] = {};
        for (int i = 0; i < TimerMarks; ++i)
            glGetQueryObjectui64v(t.q[i], GL_QUERY_RESULT, &stamp[i]);
        for (int i = 1; i < TimerMarks; ++i)
            m_stats.stage[i - 1] += std::chrono::nanoseconds(stamp[i] > stamp[i - 1] ? stamp[i] - stamp[i - 1] : 0);
        const std::chrono::nanoseconds ns(stamp[TimerMarks - 1] > stamp[0] ? stamp[TimerMarks - 1] - stamp[0] : 0);
        m_windowGpuTime += ns;
        m_stats.gpu += ns;
        ++m_stats.gpuSamples;
        m_pendingTimers.pop_front();
        t.next = 0;
        m_freeTimers.push_back(t);
    }
}

GlassDBus::GlassDBus(ShelfGlassEffect *effect)
    : QObject(effect)
    , m_effect(effect)
    , m_reveal(new DesktopReveal(this))
    , m_zoom(new SourceZoom(this))
    , m_tileMenu(new TileMenu(this, this))
    , m_areas(new AreaWatch(this, this))
    , m_hung(new HungWatch(this))
    , m_hover(new HoverText(this, this))
    , m_spaces(new KWin::Spaces(this, this))
    , m_resize(new ResizeKeys(this))
{
    connect(m_reveal, &DesktopReveal::revealedChanged, this, &GlassDBus::DesktopRevealedChanged);
    connect(m_hung, &HungWatch::windowsChanged, this, &GlassDBus::HungWindowsChanged);
    // a shell that crashes mid-fade must not leave its scopes' glass invisible
    m_motionClients = new QDBusServiceWatcher(this);
    m_motionClients->setConnection(QDBusConnection::sessionBus());
    m_motionClients->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_motionClients, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &service) {
        m_motionClients->removeWatchedService(service);
        if (service == m_darkClient)
            m_effect->setDark(false);
        if (service == m_barClient && m_bar)
            m_bar->shellGone();
        if (service == m_areaClient)
            m_areas->clear();
        if (service == m_hungClient)
            m_hung->watchAll(false);
        if (service == m_hoverClient)
            m_hover->setOn(false);
        m_effect->clearSurfaceMotion();
    });
}

void GlassDBus::RequestTileMenu(double x, double y)
{
    m_tileMenu->request(x, y);
}

bool GlassDBus::TileWindow(const QString &uuid, const QString &action)
{
    return m_tileMenu->apply(uuid, action);
}

QString GlassDBus::ListWindows() { return TileMenu::list(); }
QString GlassDBus::ArrangeWindow(const QString &uuid, const QString &action) { return m_tileMenu->arrange(uuid, action); }
bool GlassDBus::PutWindowsBack(const QString &before) { return TileMenu::putBack(before); }
bool GlassDBus::CloseWindow(const QString &uuid) { return TileMenu::close(uuid); }

void GlassDBus::SetSurfaceMotion(const QString &scope, double opacity, double scale, double originX, double originY)
{
    if (calledFromDBus() && !m_motionClients->watchedServices().contains(message().service()))
        m_motionClients->addWatchedService(message().service());
    ShelfGlassEffect::SurfaceMotion m;
    m.opacity = std::clamp(opacity, 0.0, 1.0);
    m.scale = std::clamp(scale, 0.05, 2.0);
    m.origin = QPointF(originX, originY);
    m_effect->setSurfaceMotion(scope, m);
}

void GlassDBus::SetTileOpacity(const QString &scope, int tile, double opacity)
{
    if (calledFromDBus() && !m_motionClients->watchedServices().contains(message().service()))
        m_motionClients->addWatchedService(message().service());
    m_effect->setTileOpacity(scope, tile, std::clamp(opacity, 0.0, 1.0));
}

void GlassDBus::SetOtherTilesOpacity(const QString &scope, double x, double y, double opacity)
{
    if (calledFromDBus() && !m_motionClients->watchedServices().contains(message().service()))
        m_motionClients->addWatchedService(message().service());
    m_effect->setOtherTilesOpacity(scope, QPointF(x, y), std::clamp(opacity, 0.0, 1.0));
}

void GlassDBus::WatchArea(const QString &id, double x, double y, double width, double height)
{
    if (calledFromDBus()) {
        m_areaClient = message().service();
        if (!m_motionClients->watchedServices().contains(m_areaClient))
            m_motionClients->addWatchedService(m_areaClient);
    }
    m_areas->watch(id, RectF(x, y, width, height));
}

QStringList GlassDBus::hungWindows() const { return m_hung->windows(); }

void GlassDBus::WatchHung(bool on)
{
    if (calledFromDBus()) {
        m_hungClient = message().service();
        if (!m_motionClients->watchedServices().contains(m_hungClient))
            m_motionClients->addWatchedService(m_hungClient);
    }
    m_hung->watchAll(on);
}

QStringList GlassDBus::spacesShown() const { return KWin::Spaces::shown(); }

void GlassDBus::SetHoverText(bool on)
{
    if (calledFromDBus()) {
        m_hoverClient = message().service();
        if (!m_motionClients->watchedServices().contains(m_hoverClient))
            m_motionClients->addWatchedService(m_hoverClient);
    }
    m_hover->setOn(on);
}

void GlassDBus::SetDark(bool dark)
{
    if (calledFromDBus()) {
        m_darkClient = message().service();
        if (!m_motionClients->watchedServices().contains(m_darkClient))
            m_motionClients->addWatchedService(m_darkClient);
    }
    m_effect->setDark(dark);
}

void GlassDBus::watchBarClient()
{
    if (calledFromDBus()) {
        m_barClient = message().service();
        if (!m_motionClients->watchedServices().contains(m_barClient))
            m_motionClients->addWatchedService(m_barClient);
    }
}

void GlassDBus::SetBarHides(bool on)
{
    watchBarClient();
    if (m_bar)
        m_bar->setAlways(on);
}

void GlassDBus::SetBarStays(bool on)
{
    watchBarClient();
    if (m_bar)
        m_bar->setStays(on);
}

void ShelfGlassEffect::setDark(bool dark)
{
    if (dark == m_dark)
        return;
    m_dark = dark;
    for (auto &[w, shadow] : m_csdShadows)
        shadow->setDark(dark);
    effects->addRepaintFull();
}

DesktopReveal *ShelfGlassEffect::desktopReveal() const
{
    return m_dbus ? m_dbus->m_reveal : nullptr;
}

SourceZoom *ShelfGlassEffect::sourceZoom() const
{
    return m_dbus ? m_dbus->m_zoom : nullptr;
}

void GlassDBus::SetZoomSource(const QString &app, int pid, double x, double y, double width, double height)
{
    m_zoom->setSource(app, pid, RectF(x, y, std::max(0.0, width), std::max(0.0, height)));
}

void ShelfGlassEffect::setSurfaceMotion(const QString &scope, const SurfaceMotion &m)
{
    if (!scope.startsWith(u"shelf-"))
        return;
    if (qFuzzyCompare(m.opacity, 1.0) && qFuzzyCompare(m.scale, 1.0))
        m_motion.remove(scope);
    else
        m_motion.insert(scope, m);
    for (EffectWindow *w : effects->stackingOrder())
        if (shelfScope(w) == scope)
            w->addRepaintFull();
}

void ShelfGlassEffect::setTileOpacity(const QString &scope, int tile, qreal opacity)
{
    if (!scope.startsWith(u"shelf-") || tile < 0 || tile > 15)
        return;
    QList<qreal> &v = m_tileOpacity[scope];
    while (v.size() <= tile)
        v.append(1);
    if (v[tile] == opacity)
        return;
    v[tile] = opacity;
    if (std::all_of(v.cbegin(), v.cend(), [](qreal o) { return o >= 1; }))
        m_tileOpacity.remove(scope);
    for (EffectWindow *w : effects->stackingOrder())
        if (shelfScope(w) == scope)
            w->addRepaintFull();
}

void ShelfGlassEffect::setOtherTilesOpacity(const QString &scope, const QPointF &kept, qreal opacity)
{
    if (!scope.startsWith(u"shelf-"))
        return;
    if (opacity >= 1) {
        if (!m_otherTiles.remove(scope))
            return;
    } else {
        m_otherTiles.insert(scope, {kept, opacity});
    }
    for (EffectWindow *w : effects->stackingOrder())
        if (shelfScope(w) == scope)
            w->addRepaintFull();
}

void ShelfGlassEffect::clearSurfaceMotion()
{
    if (m_motion.isEmpty() && m_tileOpacity.isEmpty() && m_otherTiles.isEmpty())
        return;
    m_otherTiles.clear();
    m_motion.clear();
    m_tileOpacity.clear();
    effects->addRepaintFull();
}

const ShelfGlassEffect::SurfaceMotion *ShelfGlassEffect::motionFor(const EffectWindow *w) const
{
    if (m_motion.isEmpty())
        return nullptr;
    const auto it = m_motion.constFind(shelfScope(w));
    return it == m_motion.cend() ? nullptr : &*it;
}

bool GlassDBus::desktopRevealed() const
{
    return m_reveal->revealed();
}

void GlassDBus::SetDesktopRevealed(bool revealed)
{
    m_reveal->setRevealed(revealed);
}

void GlassDBus::HideWindows(const QStringList &uuids)
{
    m_effect->setMinimizedInstantly(uuids, true);
}

void GlassDBus::UnhideWindows(const QStringList &uuids)
{
    m_effect->setMinimizedInstantly(uuids, false);
}

void GlassDBus::CloseWindows(const QStringList &uuids)
{
    m_effect->setMinimizedInstantly(uuids, true, true);
}

void ShelfGlassEffect::setMinimizedInstantly(const QStringList &uuids, bool minimized, bool closed)
{
    // KWin's minimize effects return early while a full-screen effect is active (they check it synchronously in
    // their windowMinimized/windowUnminimized slots), so claim that role for the duration of the state change.
    // While Mission Control (or another full-screen effect) runs they skip it anyway: leave it alone then.
    const bool claim = !effects->activeFullScreenEffect();
    if (claim)
        effects->setActiveFullScreenEffect(this);
    EffectWindow *last = nullptr;
    for (const QString &id : uuids) {
        EffectWindow *w = effects->findWindow(QUuid::fromString(id));
        if (!w || !(w->isNormalWindow() || w->isDialog()))
            continue;
        if (Window *win = closed ? w->window() : nullptr; win && !win->skipSwitcher()) {
            // not in Mission Control and App Exposé either, until it comes back on whatever way
            win->setSkipSwitcher(true);
            auto back = std::make_shared<QMetaObject::Connection>();
            *back = connect(win, &Window::minimizedChanged, this, [win, back] {
                if (win->isMinimized())
                    return;
                win->setSkipSwitcher(false);
                disconnect(*back);
            });
        }
        if (minimized && !w->isMinimized())
            w->minimize();
        else if (!minimized && w->isMinimized())
            w->unminimize();
        last = w;
    }
    if (claim)
        effects->setActiveFullScreenEffect(nullptr);
    if (!minimized && last)
        effects->activateWindow(last);
}

QString GlassDBus::Stats()
{
    const auto &s = m_effect->m_stats;
    const double frames = std::max<qint64>(1, s.frames);
    const double ms = std::chrono::duration<double, std::milli>(s.gpu).count();
    auto perFrame = [&](std::chrono::nanoseconds ns) {
        return QString::number(std::chrono::duration<double, std::milli>(ns).count() / frames, 'f', 4);
    };
    return QStringLiteral(R"({"frames": %1, "gpuSamples": %2, "gpuMsPerFrame": %3, "copyMs": %8, "blurMs": %9, "onscreenMs": %10, "cpuMsPerFrame": %4, "reblurs": %5, "cached": %6, "quality": %7, "blits": %11, "software": %12, "budgetMs": %13, "measuredFullMs": %14, "measuredReducedMs": %15})")
        .arg(s.frames)
        .arg(s.gpuSamples)
        .arg(ms / frames, 0, 'f', 4)
        .arg(std::chrono::duration<double, std::milli>(s.cpu).count() / frames, 0, 'f', 4)
        .arg(s.reblurs)
        .arg(s.cached)
        .arg(m_effect->currentQuality())
        .arg(perFrame(s.stage[0]), perFrame(s.stage[1]), perFrame(s.stage[2]))
        .arg(s.blits)
        .arg(m_effect->m_software ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(m_effect->budget(), 0, 'f', 2)
        .arg(m_effect->m_fullMs, 0, 'f', 2)
        .arg(m_effect->m_reducedMs, 0, 'f', 2);
}

void GlassDBus::ResetStats()
{
    m_effect->m_stats = {};
}

bool ShelfGlassEffect::shouldBlur(const EffectWindow *w, int mask, const WindowPaintData &data) const
{
    if (m_quality == Quality::Off)
        return false;
    if (effects->activeFullScreenEffect() && !w->data(WindowForceBlurRole).toBool())
        return false;
    if (w->isDesktop())
        return false;
    const bool scaled = !qFuzzyCompare(data.xScale(), 1.0) && !qFuzzyCompare(data.yScale(), 1.0);
    const bool translated = data.xTranslation() || data.yTranslation();
    if ((scaled || translated || (mask & PAINT_WINDOW_TRANSFORMED)) && !w->data(WindowForceBlurRole).toBool())
        return false;
    return true;
}

// Desktop reveal: windows sliding to / peeking at the screen edges (desktopreveal.h)
bool ShelfGlassEffect::paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w,
                                   int mask, const Region &deviceRegion, WindowPaintData &data)
{
    if (m_covered)
        return true;
    if (DesktopReveal *r = desktopReveal()) {
        QPointF offset;
        qreal opacity = 1;
        if (r->transform(w, &offset, &opacity)) {
            data += offset;
            data.multiplyOpacity(opacity);
        }
    }
    if (SourceZoom *z = sourceZoom()) {
        SourceZoom::Paint p;
        if (z->transform(w, &p)) {
            data += p.offset;
            data.setXScale(data.xScale() * p.scale);
            data.setYScale(data.yScale() * p.scale);
            data.multiplyOpacity(p.opacity);
        }
    }
    if (m_unlock && m_unlock->animating()) {
        const bool wallpaper = isWallpaper(shelfScope(w));
        // larger than its display for a moment: never onto the one beside it
        if (wallpaper && !viewport.renderRect().contains(w->frameGeometry().center()))
            return true;
        const UnlockAnimation::Paint p = m_unlock->paint(w, wallpaper);
        data += p.offset;
        data.setXScale(data.xScale() * p.scale);
        data.setYScale(data.yScale() * p.scale);
        data.multiplyOpacity(p.opacity);
        data.multiplyBrightness(p.brightness);
        // With an infinite region KWin 6.8 cuts the quads to the screen itself and forgets the scale (clipQuads in
        // itemrenderer_opengl.cpp): a black line at the left and top edge. A finite one makes it use the scissor.
        if (wallpaper)
            return effects->paintWindow(renderTarget, viewport, w, mask, deviceRegion & renderTarget.transformedRect(), data);
    }
    return effects->paintWindow(renderTarget, viewport, w, mask, deviceRegion, data);
}

bool ShelfGlassEffect::drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w,
                                  int mask, const Region &deviceRegion, WindowPaintData &data)
{
    blur(renderTarget, viewport, w, mask, deviceRegion, data);
    // clipQuads again (paintWindow above): a window growing into full screen while the desktop slides by lost its right and
    // lower part, for the slide draws with an infinite region
    if (deviceRegion == Region::infinite() && (data.xScale() != 1 || data.yScale() != 1))
        return effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion & renderTarget.transformedRect(), data);
    return effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion, data);
}

GLTexture *ShelfGlassEffect::ensureNoiseTexture()
{
    if (m_noiseStrength == 0)
        return nullptr;
    const qreal scale = std::max(1.0, QGuiApplication::primaryScreen()->logicalDotsPerInch() / 96.0);
    if (!m_noisePass.noiseTexture || m_noisePass.noiseTextureScale != scale
        || m_noisePass.noiseTextureStrength != m_noiseStrength) {
        std::srand(uint(QTime::currentTime().msec()));
        QImage noise(QSize(256, 256), QImage::Format_Grayscale8);
        for (int y = 0; y < noise.height(); ++y) {
            uint8_t *line = noise.scanLine(y);
            for (int x = 0; x < noise.width(); ++x)
                line[x] = std::rand() % m_noiseStrength;
        }
        noise = noise.scaled(noise.size() * scale);
        m_noisePass.noiseTexture = GLTexture::upload(noise);
        if (!m_noisePass.noiseTexture)
            return nullptr;
        m_noisePass.noiseTexture->setFilter(GL_NEAREST);
        m_noisePass.noiseTexture->setWrapMode(GL_REPEAT);
        m_noisePass.noiseTextureScale = scale;
        m_noisePass.noiseTextureStrength = m_noiseStrength;
    }
    return m_noisePass.noiseTexture.get();
}

// Bounding boxes of groups of rects that touch or overlap (a region's band decomposition splits one tile into
// several rects; Control Center tiles are separated by gaps, so touching == same tile).
static QList<RectF> groupTouching(QSpan<const RectF> rects)
{
    const qsizetype n = rects.size();
    QList<qsizetype> parent(n);
    for (qsizetype i = 0; i < n; ++i)
        parent[i] = i;
    auto find = [&](qsizetype x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
    for (qsizetype i = 0; i < n; ++i)
        for (qsizetype j = i + 1; j < n; ++j)
            if (rects[i].adjusted(-0.5, -0.5, 0.5, 0.5).intersects(rects[j]))
                parent[find(i)] = find(j);
    QHash<qsizetype, RectF> boxes;
    for (qsizetype i = 0; i < n; ++i) {
        const qsizetype root = find(i);
        boxes[root] = boxes.contains(root) ? boxes[root].united(rects[i]) : rects[i];
    }
    return boxes.values();
}

static void appendQuad(std::span<GLVertex2D> map, size_t &i, const RectF &r, float tw, float th)
{
    const float x0 = r.left(), y0 = r.top(), x1 = r.right(), y1 = r.bottom();
    const float u0 = x0 / tw, v0 = 1.0f - y0 / th, u1 = x1 / tw, v1 = 1.0f - y1 / th;
    map[i++] = {.position = QVector2D(x0, y0), .texcoord = QVector2D(u0, v0)};
    map[i++] = {.position = QVector2D(x1, y1), .texcoord = QVector2D(u1, v1)};
    map[i++] = {.position = QVector2D(x0, y1), .texcoord = QVector2D(u0, v1)};
    map[i++] = {.position = QVector2D(x0, y0), .texcoord = QVector2D(u0, v0)};
    map[i++] = {.position = QVector2D(x1, y0), .texcoord = QVector2D(u1, v0)};
    map[i++] = {.position = QVector2D(x1, y1), .texcoord = QVector2D(u1, v1)};
}

void ShelfGlassEffect::blur(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask,
                            const Region &deviceRegion, WindowPaintData &data)
{
    auto it = m_windows.find(w);
    if (it == m_windows.end())
        return;
    GlassWindowData &info = it->second;
    GlassRenderData &render = info.render[m_currentView];
    if (!shouldBlur(w, mask, data))
        return;
    // SetSurfaceMotion: the panel is fading/zooming in or out; its glass follows
    const SurfaceMotion *motion = info.shelfSurface ? motionFor(w) : nullptr;
    if (motion && motion->opacity <= 0.002)
        return;
    const qreal motionScale = motion ? motion->scale : 1.0;
    const qreal motionOpacity = motion ? motion->opacity : 1.0;

    const auto cpuStart = std::chrono::steady_clock::now();
    std::unique_ptr<GLRenderTimeQuery> timer;
    if (m_legacyTiming)
        timer = GLRenderTimeQuery::begin();
    else
        timerBegin();
    // every return below this point ends the GPU timer and books the CPU time
    struct Finish {
        ShelfGlassEffect *e;
        std::unique_ptr<GLRenderTimeQuery> &timer;
        std::chrono::steady_clock::time_point start;
        ~Finish()
        {
            if (timer) {
                timer->end();
                e->m_pendingQueries.push_back(std::move(timer));
            } else {
                e->timerEnd();
            }
            e->m_stats.cpu += std::chrono::steady_clock::now() - start;
        }
    } finish{this, timer, cpuStart};

    RegionF blurShape = blurRegion(w);
    // scale about the motion origin, in surface coordinates (before any paint transform / window position)
    QPointF motionOrigin;
    auto aboutOrigin = [&](const RectF &r) {
        return RectF(motionOrigin + (r.topLeft() - motionOrigin) * motionScale, r.size() * motionScale);
    };
    if (motionScale != 1.0) {
        motionOrigin = motion->origin.x() < 0 || motion->origin.y() < 0 ? QPointF(blurShape.boundingRect().center())
                                                                        : motion->origin;
        blurShape.translate(-motionOrigin);
        blurShape.scale(motionScale);
        blurShape.translate(motionOrigin);
    }
    if (data.xScale() != 1 || data.yScale() != 1)
        blurShape.scale(data.xScale(), data.yScale());
    if (data.xTranslation() || data.yTranslation())
        blurShape.translate(data.xTranslation(), data.yTranslation());
    blurShape.translate(w->pos());

    const Rect backgroundRect = blurShape.boundingRect().rounded();
    const Rect scaledBackgroundRect = backgroundRect.scaled(viewport.scale()).rounded();
    const Rect deviceBackgroundRect = viewport.mapToDeviceCoordinates(backgroundRect).rounded();
    const auto opacity = w->opacity() * data.opacity();
    // the panel's own fade (QML opacity) is linear: the blur mixes in linearly with it
    const float glassOpacity = float(opacity * opacity * motionOpacity);

    // Glass "tiles": each gets its own SDF rounded box. Normal surfaces are one tile (frame, or the bounding box of
    // an explicit region); tiled Shelf surfaces (Control Center) make one tile per touching group of region rects.
    QList<RectF> tiles;
    QList<qreal> tileRadii;
    if (info.tiled) {
        tiles = groupTouching(blurShape.rects());
        if (!info.tileRules.isEmpty()) // rule indices count tiles top to bottom
            std::stable_sort(tiles.begin(), tiles.end(), [](const RectF &a, const RectF &b) {
                return a.y() < b.y() - 0.5 || (std::abs(a.y() - b.y()) <= 0.5 && a.x() < b.x());
            });
        QList<qsizetype> ruleHits(info.tileRules.size(), 0);
        for (const RectF &t : tiles) {
            const qreal half = std::min(t.width(), t.height()) / 2.0;
            qreal r = info.tileRadius;
            for (qsizetype k = 0; k < info.tileRules.size(); ++k) {
                const auto &rule = info.tileRules[k];
                const bool anySize = rule.width <= 0 || rule.height <= 0;
                // rules name the resting size; a zooming tile matches by its unscaled size
                const qreal tw = t.width() / motionScale, th = t.height() / motionScale;
                if (!anySize && (std::abs(tw - rule.width) >= 1.0 || std::abs(th - rule.height) >= 1.0))
                    continue;
                r = rule.radii[std::min(ruleHits[k]++, rule.radii.size() - 1)];
                if (r < 0) { // capsule; a taller tile (the pill grown into the answer card) turns into the surface radius
                    r = half / motionScale;
                    if (th > shelf::tokens::glassCapsuleMaxHeight) {
                        const qreal t = std::min(1.0, (th - shelf::tokens::glassCapsuleMaxHeight) / shelf::tokens::glassCapsuleBlend);
                        const qreal from = std::min(r, shelf::tokens::glassCapsuleMaxHeight / 2.0);
                        r = from + (info.tileRadius - from) * t;
                    }
                }
                break;
            }
            tileRadii.append(std::min(r * motionScale, half));
        }
    } else {
        RectF shapeRect = w->frameGeometry();
        if (info.shelfSurface && info.content && !info.content->isEmpty())
            shapeRect = info.content->boundingRect().translated(w->contentsRect().topLeft() + w->pos());
        if (motionScale != 1.0)
            shapeRect = aboutOrigin(shapeRect.translated(-w->pos())).translated(w->pos());
        tiles.append(RectF{shapeRect.x() + data.xTranslation(), shapeRect.y() + data.yTranslation(),
                           shapeRect.width() * data.xScale(), shapeRect.height() * data.yScale()});
        const qreal zoom = motionScale * data.xScale();
        if (info.shelfSurface) // the token radius: KWin's border radius of a layer surface can read back as 0, which
                               // left square glass outside the Dock's rounded corners
            tileRadii.append(std::min(info.tileRadius * zoom, std::min(tiles.last().width(), tiles.last().height()) / 2.0));
        else
            tileRadii.append(-zoom - 1); // the window's border radius times the zoom
    }

    // Per tile: the blur-shape rects inside it, clipped to the repaint region, in device coords of the background.
    QList<QList<RectF>> tileShapes(tiles.size());
    qsizetype rectTotal = 0;
    for (qsizetype t = 0; t < tiles.size(); ++t) {
        const RectF grown = tiles[t].adjusted(-0.5, -0.5, 0.5, 0.5);
        for (const RectF &shapeRect : blurShape.rects()) {
            if (!grown.contains(shapeRect.center()))
                continue;
            const RectF deviceShapeRect = shapeRect.translated(-backgroundRect.topLeft()).scaled(viewport.scale()).rounded();
            if (deviceRegion != Region::infinite()) {
                for (const Rect &clipRect : deviceRegion.rects()) {
                    const RectF deviceClipRect = clipRect.translated(-deviceBackgroundRect.topLeft());
                    if (const RectF r = deviceClipRect.intersected(deviceShapeRect); !r.isEmpty())
                        tileShapes[t].append(r);
                }
            } else {
                tileShapes[t].append(deviceShapeRect);
            }
        }
        rectTotal += tileShapes[t].size();
    }
    if (rectTotal == 0)
        return;

    GLenum textureFormat = GL_RGBA8;
    if (renderTarget.texture())
        textureFormat = renderTarget.texture()->internalFormat();

    // The blurred chain from an earlier frame is still right if nothing under the backdrop rect changed since
    // (prePaintWindow proved it this frame) and that blur saw the whole rect.
    const size_t iterations = info.centerBlur ? m_centerIterations : info.clearBlur || info.lightBlur ? m_clearIterations : m_iterationCount;
    const float blurOffset = info.centerBlur ? m_centerOffset : info.clearBlur || info.lightBlur ? m_clearOffset : m_offset;
    const bool backdropClean = std::exchange(render.backdropClean, false);
    if (render.framebuffers.size() != (iterations + 1) || render.textures[0]->size() != backgroundRect.size()
        || render.textures[0]->internalFormat() != textureFormat) {
        render.cacheValid = false;
        render.framebuffers.clear();
        render.textures.clear();
        glClearColor(0, 0, 0, 0);
        for (size_t i = 0; i <= iterations; ++i) {
            // at least 1x1: a surface a few pixels wide (first frames of a scale-in) halved down to an empty texture,
            // whose framebuffer is invalid, and was drawn without its glass
            auto texture = GLTexture::allocate(textureFormat, (backgroundRect.size() / (1 << i)).expandedTo(QSize(1, 1)));
            if (!texture) {
                qCWarning(SHELF_GLASS) << "failed to allocate offscreen texture";
                return;
            }
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);
            auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
            if (!framebuffer->valid()) {
                qCWarning(SHELF_GLASS) << "failed to create offscreen framebuffer";
                return;
            }
            EglContext::currentContext()->pushFramebuffer(framebuffer.get());
            glClear(GL_COLOR_BUFFER_BIT);
            EglContext::currentContext()->popFramebuffer();
            render.textures.push_back(std::move(texture));
            render.framebuffers.push_back(std::move(framebuffer));
        }
    }

    const bool reuse = m_cache && backdropClean && render.cacheValid && render.cachedRect == backgroundRect
        && deviceRegion != Region::infinite();
    const Region dirtyRegion = reuse ? Region() : viewport.mapFromDeviceCoordinatesContained(deviceRegion) & backgroundRect;
    if (!reuse) {
        render.cachedRect = backgroundRect;
        render.cacheValid = deviceRegion != Region::infinite() && (Region(backgroundRect) - dirtyRegion).isEmpty();
    }
    // Copy the backdrop with a textured draw, not glBlitFramebuffer: on NVK/Zink the blit of the output buffer cost
    // ~0.55 ms per glass surface (layout transitions of the whole render target), the draw ~0.03 ms.
    // KWin's own blitFromRenderTarget takes this path for rotated outputs, so it handles every content transform.
    GLTexture *source = m_blitCopy ? nullptr : renderTarget.texture();
    if (source && !dirtyRegion.isEmpty()) {
        GLFramebuffer::pushFramebuffer(render.framebuffers[0].get());
        ShaderBinder binder(ShaderTrait::MapTexture);
        for (const Rect &dirtyRect : dirtyRegion.rects()) {
            ++m_stats.blits;
            const Rect dst = dirtyRect.translated(-backgroundRect.topLeft());
            QMatrix4x4 mat;
            mat.ortho(QRectF(QPointF(), render.framebuffers[0]->size()));
            mat.translate(dst.x(), dst.y());
            binder.shader()->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, mat);
            source->render(viewport.mapToRenderTargetTexture(dirtyRect), Region::infinite(), dst.size(), 1);
        }
        GLFramebuffer::popFramebuffer();
    } else {
        for (const Rect &dirtyRect : dirtyRegion.rects()) {
            ++m_stats.blits;
            render.framebuffers[0]->blitFromRenderTarget(renderTarget, viewport, dirtyRect, dirtyRect.translated(-backgroundRect.topLeft()));
        }
    }

    timerMark(1);
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));
    const int vertexCount = int(rectTotal) * 6;
    if (auto result = vbo->map<GLVertex2D>(6 + vertexCount)) {
        auto map = *result;
        size_t i = 0;
        appendQuad(map, i, RectF(0, 0, backgroundRect.width(), backgroundRect.height()), backgroundRect.width(), backgroundRect.height());
        for (const auto &shape : tileShapes)
            for (const RectF &rect : shape)
                appendQuad(map, i, rect, scaledBackgroundRect.width(), scaledBackgroundRect.height());
        vbo->unmap();
    } else {
        qCWarning(SHELF_GLASS) << "failed to map vertex buffer";
        return;
    }
    vbo->bindArrays();

    QMatrix4x4 offscreenProjection;
    offscreenProjection.ortho(QRectF(0.0, 0.0, backgroundRect.width(), backgroundRect.height()));

    ++(reuse ? m_stats.cached : m_stats.reblurs);
    if (!reuse) {
        // Dual Kawase downsample
        ShaderManager::instance()->pushShader(m_downsamplePass.shader.get());
        m_downsamplePass.shader->setUniform(m_downsamplePass.mvpMatrixLocation, offscreenProjection);
        m_downsamplePass.shader->setUniform(m_downsamplePass.offsetLocation, blurOffset);
        for (size_t i = 1; i < render.framebuffers.size(); ++i) {
            const auto &read = render.framebuffers[i - 1];
            const auto &draw = render.framebuffers[i];
            m_downsamplePass.shader->setUniform(m_downsamplePass.halfpixelLocation,
                                                QVector2D(0.5 / read->colorAttachment()->width(), 0.5 / read->colorAttachment()->height()));
            read->colorAttachment()->bind();
            GLFramebuffer::pushFramebuffer(draw.get());
            vbo->draw(GL_TRIANGLES, 0, 6);
        }
        ShaderManager::instance()->popShader();

        // Dual Kawase upsample (down to level 1; the final upsample happens on screen)
        ShaderManager::instance()->pushShader(m_upsamplePass.shader.get());
        m_upsamplePass.shader->setUniform(m_upsamplePass.mvpMatrixLocation, offscreenProjection);
        m_upsamplePass.shader->setUniform(m_upsamplePass.offsetLocation, blurOffset);
        for (size_t i = render.framebuffers.size() - 1; i > 1; --i) {
            GLFramebuffer::popFramebuffer();
            const auto &read = render.framebuffers[i];
            m_upsamplePass.shader->setUniform(m_upsamplePass.halfpixelLocation,
                                              QVector2D(0.5 / read->colorAttachment()->width(), 0.5 / read->colorAttachment()->height()));
            read->colorAttachment()->bind();
            vbo->draw(GL_TRIANGLES, 0, 6);
        }
        ShaderManager::instance()->popShader();
        GLFramebuffer::popFramebuffer(); // back to the render target
    }

    const QList<qreal> tileOpacity = info.tiled && !m_tileOpacity.isEmpty() ? m_tileOpacity.value(shelfScope(w)) : QList<qreal>();
    const OtherTiles others = info.tiled && !m_otherTiles.isEmpty() ? m_otherTiles.value(shelfScope(w)) : OtherTiles();
    // Draws every tile with its rounded box set. Each pass that touches the screen goes through this: the grain once drew
    // the plain rects and left a speckled square around every rounded corner.
    auto drawTiles = [&](GLShader *shader, int boxLocation, int cornerRadiusLocation, auto &&setOpacity) {
        int first = 6;
        for (qsizetype t = 0; t < tiles.size(); ++t) {
            const int count = int(tileShapes[t].size()) * 6;
            if (count == 0)
                continue;
            float shown = glassOpacity * float(t < tileOpacity.size() ? tileOpacity[t] : 1.0);
            if (others.opacity < 1 && !tiles[t].contains(others.kept + w->pos()))
                shown *= float(others.opacity);
            if (shown <= 0.002f) {
                first += count;
                continue;
            }
            setOpacity(shown, t);
            const RectF nativeBox = tiles[t].scaled(viewport.scale()).rounded().translated(-scaledBackgroundRect.topLeft());
            const qreal zoom = tileRadii[t] < 0 ? -tileRadii[t] - 1 : 1;   // -1 - zoom: window radius times zoom (a plain -1 read as zoom 0: square blur at round corners)
            // a decorated window's radius is its decoration's: Window has none then, and the blur stuck out at the corners
            const BorderRadius windowRadius = w->decoration() ? BorderRadius::from(w->decoration()->borderRadius()) : w->window()->borderRadius();
            const BorderRadius nativeRadius = (tileRadii[t] < 0 ? windowRadius.scaled(zoom) : BorderRadius(tileRadii[t]))
                                                  .scaled(viewport.scale()).rounded();
            shader->setUniform(boxLocation, QVector4D(nativeBox.horizontalCenter(), nativeBox.verticalCenter(),
                                                      nativeBox.width() * 0.5, nativeBox.height() * 0.5));
            shader->setUniform(cornerRadiusLocation, nativeRadius.toVector());
            vbo->draw(GL_TRIANGLES, first, count);
            first += count;
        }
    };

    timerMark(2);
    // On-screen: final upsample + saturation + SDF shape mask + edge lens (Shelf surfaces, Full quality only)
    {
        auto &o = m_onscreenPass;
        ShaderManager::instance()->pushShader(o.shader.get());
        QMatrix4x4 projection = viewport.projectionMatrix();
        projection.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());
        const auto &read = render.framebuffers[1];

        const bool lens = info.shelfSurface && m_quality == Quality::Full;

        o.shader->setUniform(o.mvpMatrixLocation, projection);
        o.shader->setUniform(o.colorMatrixLocation, info.menuTone ? m_menuColorMatrix[m_dark] : info.centerBlur ? m_centerColorMatrix : info.clearBlur ? (m_dark && !info.clearDim ? m_dockDarkColorMatrix : m_clearColorMatrix) : m_colorMatrix);
        o.shader->setUniform(o.halfpixelLocation, QVector2D(0.5 / read->colorAttachment()->width(), 0.5 / read->colorAttachment()->height()));
        o.shader->setUniform(o.offsetLocation, blurOffset);
        o.shader->setUniform(o.lensBandLocation, float(m_lensBand * viewport.scale()));
        o.shader->setUniform(o.lensStrengthLocation, lens ? float(m_lensStrength * viewport.scale()) : 0.0f);
        namespace T = shelf::tokens;
        const QVector2D dim = info.clearDim
            ? (m_dark ? QVector2D(T::glassClearDimDarkFrom, T::glassClearDimDarkCeiling) : QVector2D(T::glassClearDimLightFrom, T::glassClearDimLightCeiling))
            : m_dark && info.whiteInk ? QVector2D(T::glassDarkDimFrom, T::glassDarkDimCeiling)
            : info.alwaysWhiteInk     ? QVector2D(T::glassLightDimFrom, T::glassLightDimCeiling)
                                      : QVector2D();
        o.shader->setUniform(o.toneLocation, !info.menuTone ? QVector2D()
                                             : m_dark       ? QVector2D(T::glassMenuToneDarkReach, T::glassMenuToneDarkBend)
                                                            : QVector2D(T::glassMenuToneLightReach, T::glassMenuToneLightBend));
        const auto &menu = m_dark ? T::menu_glass_dark : T::menu_glass_light;
        o.shader->setUniform(o.veilGreyLocation, info.menuTone ? menu.r / 255.0f : T::glassPanelGrey);
        o.shader->setUniform(o.veilLocation, info.menuTone ? QVector4D(menu.a, 0.5f, menu.a, menu.a)
                                                           : QVector4D(T::glassPanelFill[0], T::glassPanelFill[1], T::glassPanelFill[2], T::glassPanelFill[3]));
        o.shader->setUniform(o.textureSizeLocation, QVector2D(scaledBackgroundRect.width(), scaledBackgroundRect.height()));

        read->colorAttachment()->bind();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawTiles(o.shader.get(), o.boxLocation, o.cornerRadiusLocation,
                  [&](float shown, qsizetype tile) {
                      const bool panel = info.firstPanel >= 0 && tile >= info.firstPanel && !m_dark;
                      o.shader->setUniform(o.dimLocation, panel ? QVector2D() : dim);
                      o.shader->setUniform(o.ceilingLocation, panel ? T::glassPanelCeiling
                                                              : !info.menuTone ? 0.0f : m_dark ? T::glassMenuToneDarkCeiling : T::glassMenuToneLightCeiling);
                      o.shader->setUniform(o.opacityLocation, shown);
                  });
        glDisable(GL_BLEND);
        ShaderManager::instance()->popShader();
    }

    if (m_noiseStrength > 0 && m_quality == Quality::Full) {
        if (GLTexture *noise = ensureNoiseTexture()) {
            glEnable(GL_BLEND);
            ShaderManager::instance()->pushShader(m_noisePass.shader.get());
            QMatrix4x4 projection = viewport.projectionMatrix();
            projection.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());
            m_noisePass.shader->setUniform(m_noisePass.mvpMatrixLocation, projection);
            m_noisePass.shader->setUniform(m_noisePass.noiseTextureSizeLocation, QVector2D(noise->width(), noise->height()));
            noise->bind();
            drawTiles(m_noisePass.shader.get(), m_noisePass.boxLocation, m_noisePass.cornerRadiusLocation, [](float shown, qsizetype) {
                glBlendColor(0, 0, 0, shown);
                glBlendFunc(shown < 1.0f ? GL_CONSTANT_ALPHA : GL_ONE, GL_ONE);
            });
            ShaderManager::instance()->popShader();
            glDisable(GL_BLEND);
        }
    }
    vbo->unbindArrays();
    m_drewThisFrame = true;
}

bool ShelfGlassEffect::borderActivated(ElectricBorder border)
{
    return m_hotCorners && m_hotCorners->activate(border);
}

bool ShelfGlassEffect::isActive() const
{
    return m_valid && (!effects->isScreenLocked() || (m_saverFade && m_saverFade->active()));
}

bool ShelfGlassEffect::blocksDirectScanout() const
{
    return m_saverFade && m_saverFade->active();   // the lock screen alone would go straight to the display
}

bool ShelfGlassEffect::paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport, int mask, const Region &deviceRegion,
                                   LogicalOutput *screen)
{
    const bool ok = effects->paintScreen(renderTarget, viewport, mask, deviceRegion, screen);
    if (ok && m_saverFade && m_saverFade->active())
        m_saverFade->draw(viewport);
    return ok;
}

} // namespace KWin

#include "moc_glass.cpp"
