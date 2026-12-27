/*
    shelf-glass: the desktop fades into the screen saver, see saverfade.h.
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "saverfade.h"

#include "shelf_tokens.h"

#include "compositor.h"
#include "core/output.h"
#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "effect/effecthandler.h"
#include "effect/effectwindow.h"
#include "opengl/glframebuffer.h"
#include "opengl/glshader.h"
#include "opengl/glshadermanager.h"
#include "opengl/gltexture.h"
#include "scene/workspacescene.h"

#include <KScreenLocker/KsldApp>

#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace KWin
{

SaverFade::SaverFade(QObject *parent)
    : QObject(parent)
{
    m_limit.setSingleShot(true);
    m_limit.setInterval(shelf::tokens::motionSaverHoldMs);
    connect(&m_limit, &QTimer::timeout, this, [this] {
        for (auto &[screen, shot] : m_shots)
            if (!shot.fading) {
                shot.fading = true;
                shot.start = std::chrono::steady_clock::now();
            }
        effects->addRepaintFull();
    });
    connect(effects, &EffectsHandler::screenAboutToLock, this, &SaverFade::capture);
    connect(effects, &EffectsHandler::screenLockingChanged, this, [this](bool locked) {
        if (!locked)
            drop();
    });
    connect(effects, &EffectsHandler::windowAdded, this, &SaverFade::windowAdded);
    connect(effects, &EffectsHandler::screenRemoved, this, [this](LogicalOutput *screen) {
        if (m_shots.contains(screen)) {
            effects->makeOpenGLContextCurrent();
            m_shots.erase(screen);
        }
    });
}

SaverFade::~SaverFade()
{
    if (active())
        effects->makeOpenGLContextCurrent();
}

bool SaverFade::enabled()
{
    const QSettings s(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf"),
                      QSettings::IniFormat);
    return s.value(QStringLiteral("ScreenSaver/enabled"), false).toBool();
}

bool SaverFade::inGrace()
{
    return ScreenLocker::KSldApp::self()->isGraceTime();
}

void SaverFade::capture()
{
    // the locker has set its grace time before it says that it is about to lock
    if (active() || !inGrace() || !enabled() || !effects->makeOpenGLContextCurrent())
        return;
    Scene *scene = effects->scene();
    for (LogicalOutput *screen : effects->screens()) {
        auto texture = GLTexture::allocate(GL_RGBA8, screen->pixelSize());
        if (!texture)
            continue;
        texture->setFilter(GL_LINEAR);
        texture->setWrapMode(GL_CLAMP_TO_EDGE);
        {
            GLFramebuffer framebuffer(texture.get());
            RenderTarget target(&framebuffer, screen->blendingColor());
            SceneView view(scene, screen, nullptr, nullptr, Compositor::self()->primaryDevice());   // as KWin's screentransform
            view.setViewport(screen->geometryF());
            view.setScale(screen->scale());
            scene->prePaint(&view);
            scene->paint(target, QPoint(), view.deviceRect());
            scene->postPaint();
        }
        m_shots[screen].texture = std::move(texture);
    }
    if (active())
        m_limit.start();
}

void SaverFade::windowAdded(EffectWindow *w)
{
    if (!active() || !w->isLockScreen())
        return;
    // the saver comes a moment after the lock screen's first frame: wait for it
    LogicalOutput *screen = w->screen();
    QTimer::singleShot(shelf::tokens::motionSaverWaitMs, this, [this, screen] {
        if (auto it = m_shots.find(screen); it != m_shots.end() && !it->second.fading) {
            it->second.fading = true;
            it->second.start = std::chrono::steady_clock::now();
            effects->addRepaintFull();
        }
    });
}

void SaverFade::drop()
{
    m_limit.stop();
    if (!active())
        return;
    effects->makeOpenGLContextCurrent();
    m_shots.clear();
    effects->addRepaintFull();
}

double SaverFade::left(const Shot &shot) const
{
    if (!shot.fading)
        return 1;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - shot.start).count();
    const double t = std::clamp(ms / shelf::tokens::motionSaverInMs, 0.0, 1.0);
    return 1 - t * t * (3 - 2 * t);
}

void SaverFade::draw(const RenderViewport &viewport)
{
    if (!inGrace())   // the password became due: not one more frame of the desktop
        return;
    for (const auto &[screen, shot] : m_shots) {   // a view can span displays (a screenshot of everything)
        const float opacity = left(shot);
        if (opacity <= 0 || !viewport.renderRect().intersects(screen->geometryF()))
            continue;
        ShaderBinder binder(ShaderTrait::MapTexture | ShaderTrait::Modulate);
        QMatrix4x4 mvp = viewport.projectionMatrix();
        const QPointF at = screen->geometryF().topLeft() * viewport.scale();
        mvp.translate(at.x(), at.y());
        binder.shader()->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, mvp);
        binder.shader()->setUniform(GLShader::Vec4Uniform::ModulationConstant, QVector4D(opacity, opacity, opacity, opacity));
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        shot.texture->render(screen->geometryF().size() * viewport.scale());
        glDisable(GL_BLEND);
    }
}

void SaverFade::finishFrame()
{
    if (!active())
        return;
    const bool grace = inGrace();
    bool moving = false;
    for (auto it = m_shots.begin(); it != m_shots.end();) {
        if (!grace || left(it->second) <= 0) {
            effects->makeOpenGLContextCurrent();
            it = m_shots.erase(it);
            effects->addRepaintFull();   // one frame without it
        } else {
            moving |= it->second.fading;
            ++it;
        }
    }
    if (moving)
        effects->addRepaintFull();
    if (!active())
        m_limit.stop();
}

} // namespace KWin
