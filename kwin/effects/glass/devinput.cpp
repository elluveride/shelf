#include "devinput.h"
#include "glass.h"
#include "unlockanimation.h"

#include "core/backendoutput.h"
#include "core/output.h"
#include "core/renderloop.h"
#include "core/session.h"
#include "effect/effecthandler.h"
#include "input.h"
#include "main.h"
#include "pointer_input.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <chrono>

namespace KWin
{

static std::chrono::microseconds nowUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch());
}

// ------------------------------------------------------------------ frames
FramesDBus::FramesDBus(QObject *parent)
    : QObject(parent)
{
}

void FramesDBus::Start()
{
    Stop();
    for (LogicalOutput *o : effects->screens()) {
        RenderLoop *loop = o->backendOutput() ? o->backendOutput()->renderLoop() : nullptr;
        if (!loop)
            continue;
        m_tracks.insert(loop, Track{o->name(), loop->refreshRate() / 1000.0, 0, {}});
        m_conns << connect(loop, &RenderLoop::framePresented, this,
                           [this](RenderLoop *l, std::chrono::nanoseconds ts, PresentationMode) {
                               auto it = m_tracks.find(l);
                               if (it == m_tracks.end())
                                   return;
                               const qint64 t = ts.count();
                               if (it->last)
                                   it->intervals << (t - it->last) / 1e6;
                               it->last = t;
                           });
    }
}

QString FramesDBus::Stop()
{
    for (const auto &c : std::as_const(m_conns))
        disconnect(c);
    m_conns.clear();
    QJsonArray outs;
    for (const Track &t : std::as_const(m_tracks)) {
        QJsonArray iv;
        for (double d : t.intervals)
            iv.append(std::round(d * 1000) / 1000);
        outs.append(QJsonObject{{QStringLiteral("name"), t.name}, {QStringLiteral("refreshHz"), t.refreshHz},
                                {QStringLiteral("frames"), int(t.intervals.size()) + (t.last ? 1 : 0)},
                                {QStringLiteral("intervalsMs"), iv}});
    }
    m_tracks.clear();
    return QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("outputs"), outs}}).toJson(QJsonDocument::Compact));
}

// ------------------------------------------------------------------ dev input
DevInputDBus::DevInputDBus(QObject *parent)
    : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &DevInputDBus::step);
    m_clock.start();
}

bool DevInputDBus::enabled()
{
    return qEnvironmentVariableIntValue("SHELF_DEV_INPUT") == 1;
}

static PointerInputRedirection *pointer()
{
    return input() ? input()->pointer() : nullptr;
}

void DevInputDBus::SwipeBegin(int fingers)
{
    m_log.clear();
    m_clock.restart();
    m_log << QStringLiteral("%1 swipe-begin %2").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2).arg(fingers);
    if (auto *p = pointer())
        p->processSwipeGestureBegin(fingers, nowUs());
}

void DevInputDBus::SwipeUpdate(double dx, double dy)
{
    m_log << QStringLiteral("%1 swipe %2,%3").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2).arg(dx).arg(dy);
    if (auto *p = pointer())
        p->processSwipeGestureUpdate(QPointF(dx, dy), nowUs());
}

void DevInputDBus::SwipeEnd()
{
    m_timer.stop();
    m_kind = Kind::None;
    m_log << QStringLiteral("%1 swipe-end").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2);
    if (auto *p = pointer())
        p->processSwipeGestureEnd(nowUs());
}

void DevInputDBus::SwipeCancel()
{
    m_timer.stop();
    m_kind = Kind::None;
    m_log << QStringLiteral("%1 swipe-cancel").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2);
    if (auto *p = pointer())
        p->processSwipeGestureCancelled(nowUs());
}

void DevInputDBus::PinchBegin(int fingers)
{
    m_log.clear();
    m_clock.restart();
    m_scale = 1;
    m_log << QStringLiteral("%1 pinch-begin %2").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2).arg(fingers);
    if (auto *p = pointer())
        p->processPinchGestureBegin(fingers, nowUs());
}

void DevInputDBus::PinchUpdate(double scale)
{
    m_scale = scale;
    m_log << QStringLiteral("%1 pinch %2").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2).arg(scale);
    if (auto *p = pointer())
        p->processPinchGestureUpdate(scale, 0, QPointF(), nowUs());
}

void DevInputDBus::PinchEnd()
{
    m_timer.stop();
    m_kind = Kind::None;
    m_log << QStringLiteral("%1 pinch-end").arg(m_clock.nsecsElapsed() / 1e6, 0, 'f', 2);
    if (auto *p = pointer())
        p->processPinchGestureEnd(nowUs());
}

void DevInputDBus::Swipe(int fingers, double dx, double dy, int steps, int intervalMs, bool end)
{
    m_timer.stop();
    SwipeBegin(fingers);
    m_kind = Kind::Swipe;
    m_steps = std::max(1, steps);
    m_done = 0;
    m_delta = QPointF(dx, dy) / m_steps;
    m_end = end;
    m_timer.start(std::max(1, intervalMs));
}

void DevInputDBus::Pinch(int fingers, double scale, int steps, int intervalMs, bool end)
{
    m_timer.stop();
    PinchBegin(fingers);
    m_kind = Kind::Pinch;
    m_steps = std::max(1, steps);
    m_done = 0;
    m_scaleFrom = 1;
    m_scaleTo = scale;
    m_end = end;
    m_timer.start(std::max(1, intervalMs));
}

// dx, dy: the way the fingers move; natural scrolling reports the opposite axis direction (the content follows)
void DevInputDBus::axis(double dx, double dy)
{
    auto *p = pointer();
    if (!p)
        return;
    const double sign = m_natural ? -1 : 1;
    if (m_delta.x() != 0)
        p->processAxis(PointerAxis::Horizontal, sign * dx, 0, PointerAxisSource::Finger, m_natural, false, nowUs());
    if (m_delta.y() != 0)
        p->processAxis(PointerAxis::Vertical, sign * dy, 0, PointerAxisSource::Finger, m_natural, false, nowUs());
    p->processFrame();
}

void DevInputDBus::Scroll(double dx, double dy, int steps, int intervalMs, bool natural)
{
    m_timer.stop();
    m_kind = Kind::Scroll;
    m_natural = natural;
    m_steps = std::max(1, steps);
    m_done = 0;
    m_delta = QPointF(dx, dy) / m_steps;
    m_timer.start(std::max(1, intervalMs));
}

void DevInputDBus::step()
{
    if (m_kind == Kind::None) {
        m_timer.stop();
        return;
    }
    ++m_done;
    if (m_kind == Kind::Swipe)
        SwipeUpdate(m_delta.x(), m_delta.y());
    else if (m_kind == Kind::Scroll)
        axis(m_delta.x(), m_delta.y());
    else
        PinchUpdate(m_scaleFrom + (m_scaleTo - m_scaleFrom) * m_done / m_steps);
    if (m_done < m_steps)
        return;
    m_timer.stop();
    const Kind k = m_kind;
    m_kind = Kind::None;
    if (k == Kind::Scroll) {
        axis(0, 0);
        return;
    }
    if (m_end) {
        if (k == Kind::Swipe)
            SwipeEnd();
        else
            PinchEnd();
    }
}

void DevInputDBus::PlayUnlock()
{
    if (auto *glass = qobject_cast<ShelfGlassEffect *>(parent()); glass && glass->unlockAnimation())
        glass->unlockAnimation()->play();
}

void DevInputDBus::Wake()
{
    Q_EMIT kwinApp()->session()->awoke();
}

QString DevInputDBus::Log()
{
    return m_log.join(QLatin1Char('\n'));
}
}
