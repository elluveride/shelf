#include "surfacememory.h"

#include "glcontexts.h"
#include "kwinwatch.h"

#include <QFile>
#include <QQuickWindow>

#include <rhi/qrhi.h>

#include <algorithm>
#include <chrono>

#include <malloc.h>
#include <sys/mman.h>

namespace {
constexpr int kTrimMs = 3'000;
constexpr qint64 kQuietMs = 500;        // no frame for this long: nothing is animating

qint64 nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// On the window's render thread, its scene graph just gone. What stays with the context is the lists Qt uploads by: they keep the
// size of the busiest frame (0.5 MB per closed panel). The only call that empties them takes the linked shader programs along,
// which would make the next opening slower, so those are put back.
void dropUploadLists(QRhi *rhi)
{
    const QByteArray programs = rhi ? rhi->pipelineCacheData() : QByteArray();
    if (programs.isEmpty())   // couldn't be put back
        return;
    rhi->releaseCachedResources();
    rhi->setPipelineCacheData(programs);
}
}

void SurfaceMemory::configureProcess()
{
    mallopt(M_MMAP_THRESHOLD, 256 * 1024);   // fixed: glibc otherwise raises it to 32 MB after the first 4K wallpaper
    mallopt(M_TRIM_THRESHOLD, 1024 * 1024);
    mallopt(M_ARENA_MAX, 2);                 // one more for the ~10 render/driver threads, not one each
    GlContexts::silenceDecorationWarning();
}

int SurfaceMemory::goneMs()
{
    static const int ms = [] {
        const int v = qEnvironmentVariableIntValue("SHELF_DEV_INPUT") == 1 ? qEnvironmentVariableIntValue("SHELF_PANEL_KEEP_MS") : 0;
        return v > 0 ? v : 600'000;
    }();
    return ms;
}

SurfaceMemory::SurfaceMemory(QObject *parent)
    : QObject(parent)
{
    m_trim.setSingleShot(true);
    connect(&m_trim, &QTimer::timeout, this, &SurfaceMemory::trim);
    m_trim.start(4 * kTrimMs);   // what startup left behind
}

void SurfaceMemory::watch(QQuickWindow *w)
{
    if (!w || m_surfaces.contains(w))
        return;
    m_surfaces.insert(w);
    const QByteArray kind = w->metaObject()->className();   // one QML type, however often it is built
    for (const bool context : {false, true}) {
        auto *t = new QTimer(w);
        t->setSingleShot(true);
        t->setInterval(context ? goneMs() : std::min(texturesMs, goneMs()));
        connect(t, &QTimer::timeout, this, [this, w, context, kind] {
            if (w->isVisible() || (context && !m_budget.mayGo(kind)))
                return;
            if (context && w->rhi())
                m_budget.setDriver(w->rhi()->driverInfo().deviceName);
            release(w, context);
            if (context) {
                const auto heap = mallinfo2();
                m_budget.went(kind, qint64(heap.uordblks + heap.hblkhd));
            }
        });
        connect(w, &QWindow::visibleChanged, t, [t](bool visible) { visible ? t->stop() : t->start(); });
    }
    connect(w, &QQuickWindow::frameSwapped, this, [this] { m_lastFrame.store(nowMs(), std::memory_order_relaxed); KWinWatch::drawn(); }, Qt::DirectConnection);
    connect(w, &QObject::destroyed, this, [this, w, kind] {
        m_surfaces.remove(w);
        m_budget.went(kind);
        trimSoon();
    });
}

void SurfaceMemory::renew()
{
    for (QQuickWindow *w : std::as_const(m_surfaces))
        release(w, true);   // only hidden ones; Qt sees to the others
}

bool SurfaceMemory::animating() const
{
    return nowMs() - m_lastFrame.load(std::memory_order_relaxed) < kQuietMs;
}

void SurfaceMemory::release(QQuickWindow *w, bool context)
{
    if (w->isVisible())
        return;
    w->setPersistentSceneGraph(false);
    w->setPersistentGraphics(!context);
    static const bool off = qgetenv("SHELF_MEMORY_SAVERS").startsWith('0');
    QMetaObject::Connection lists;
    if (!context && !off)
        lists = connect(w, &QQuickWindow::sceneGraphInvalidated, this, [w] { dropUploadLists(w->rhi()); }, Qt::DirectConnection);
    w->releaseResources();   // returns when the render thread is done
    disconnect(lists);
    // the next hide starts over: everything stays until the timers run out
    w->setPersistentGraphics(true);
    w->setPersistentSceneGraph(true);
    trimSoon();
}

void SurfaceMemory::trimSoon()
{
    if (!m_trim.isActive())
        m_trim.start(kTrimMs);
}

void SurfaceMemory::trim()
{
    if (animating()) {
        m_trim.start(int(kQuietMs));
        return;
    }
    malloc_trim(0);
    // With transparent huge pages "always", khugepaged fills the holes this leaves with 2 MB pages again. Only the heap:
    // the process-wide switch (PR_SET_THP_DISABLE) would be inherited by every app the shell starts.
    QFile maps(QStringLiteral("/proc/self/maps"));
    if (!maps.open(QIODevice::ReadOnly))
        return;
    for (const QByteArray &line : maps.readAll().split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        const bool heap = f.size() == 6 && f.at(5) == "[heap]";
        if (!heap && !(f.size() == 5 && f.at(1) == "rw-p" && f.at(4) == "0"))
            continue;
        const QList<QByteArray> r = f.at(0).split('-');
        const quintptr from = r.value(0).toULongLong(nullptr, 16), to = r.value(1).toULongLong(nullptr, 16);
        if (to - from >= 1024 * 1024)
            madvise(reinterpret_cast<void *>(from), to - from, MADV_NOHUGEPAGE);
    }
}
