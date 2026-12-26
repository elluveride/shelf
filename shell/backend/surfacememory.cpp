#include "surfacememory.h"
#include "kwinwatch.h"
#include "glcontexts.h"

#include <QFile>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickWindow>

#include <algorithm>
#include <chrono>

#include <array>
#include <cerrno>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <malloc.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <unistd.h>

namespace {
constexpr int kTrimMs = 3'000;
constexpr qint64 kQuietMs = 500;        // no frame for this long: nothing is animating
constexpr qint64 kZeroPagesMs = 60'000; // at most this often

qint64 nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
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
            if (w->isVisible() || (context && m_gone.value(kind) >= lettingGo))
                return;
            m_gone[kind] += context;
            release(w, context);
        });
        connect(w, &QWindow::visibleChanged, t, [t](bool visible) { visible ? t->stop() : t->start(); });
    }
    // On the render thread, its context current. Mesa keeps its table of GLSL's built-in functions (6 MB) until every context
    // has let go of the compiler; the next shader brings it back (3 ms). So after a trim, not while a panel opens.
    auto let = std::make_shared<std::atomic<int>>(m_trims.load());
    connect(w, &QQuickWindow::frameSwapped, this, [this, let] {
        m_lastFrame.store(nowMs(), std::memory_order_relaxed);
        KWinWatch::drawn();
        if (const int trims = m_trims.load(std::memory_order_relaxed); let->exchange(trims, std::memory_order_relaxed) != trims)
            releaseCompiler();
    }, Qt::DirectConnection);
    connect(w, &QQuickWindow::sceneGraphInvalidated, this, &SurfaceMemory::releaseCompiler, Qt::DirectConnection);
    connect(w, &QObject::destroyed, this, [this, w, kind] {
        m_surfaces.remove(w);
        ++m_gone[kind];
        trimSoon();
    });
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
    w->releaseResources();
    // the next hide starts over: everything stays until the timers run out
    w->setPersistentGraphics(true);
    w->setPersistentSceneGraph(true);
    trimSoon();
}

void SurfaceMemory::releaseCompiler()
{
    static const bool on = [] {
        const auto zero = [](const char *name) { return qgetenv(name) == "0"; };
        return !zero("SHELF_FREE_COMPILER") && !zero("SHELF_MEMORY_SAVERS");
    }();
    if (auto *c = on ? QOpenGLContext::currentContext() : nullptr)
        c->functions()->glReleaseShaderCompiler();
}

// Mesa clears each new context (1 MB of it is never used), and freed memory leaves pages of zeros behind. The kernel keeps a
// swapped page of zeros as one bit, not in swap (since 6.12), so tell it to take exactly these. Should another thread write to
// one just then, nothing is lost: the page is swapped with what is in it. Reads through /proc, because memory may be
// unmapped meanwhile. Without swap it does nothing.
qsizetype SurfaceMemory::returnZeroPages()
{
    struct sysinfo info;
    if (sysinfo(&info) != 0 || info.totalswap == 0)
        return 0;
    constexpr std::size_t kPage = 4096, kAtOnce = 64;
    if (sysconf(_SC_PAGESIZE) != long(kPage))
        return 0;
    QFile maps(QStringLiteral("/proc/self/maps"));
    const int memory = ::open("/proc/self/mem", O_RDONLY | O_CLOEXEC), pagemap = ::open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
    qsizetype returned = 0;
    if (memory >= 0 && pagemap >= 0 && maps.open(QIODevice::ReadOnly)) {
        std::vector<char> data(kPage * kAtOnce);
        std::array<quint64, kAtOnce> entry;
        for (const QByteArray &line : maps.readAll().split('\n')) {
            const QList<QByteArray> f = line.simplified().split(' ');
            if (!(f.size() == 6 && f.at(5) == "[heap]") && !(f.size() == 5 && f.at(1) == "rw-p" && f.at(4) == "0"))
                continue;
            const QList<QByteArray> r = f.at(0).split('-');
            const quintptr from = r.value(0).toULongLong(nullptr, 16), to = r.value(1).toULongLong(nullptr, 16);
            quintptr zeros = 0;   // where the run of pages of zeros began
            const auto flush = [&](quintptr end) {
                if (zeros && madvise(reinterpret_cast<void *>(zeros), end - zeros, MADV_PAGEOUT) == 0)
                    returned += qsizetype(end - zeros);
                zeros = 0;
            };
            for (quintptr at = from; at < to; at += kPage * kAtOnce) {
                const std::size_t n = std::min<std::size_t>(kAtOnce, (to - at) / kPage);
                if (pread(pagemap, entry.data(), n * 8, off_t(at / kPage * 8)) != ssize_t(n * 8))
                    break;
                // only what is in memory: reading would bring the rest back
                const auto present = [&](std::size_t i) { return bool(entry[i] >> 63); };
                for (std::size_t i = 0; i < n;) {
                    std::size_t end = i;
                    while (end < n && present(end) == present(i))
                        ++end;
                    if (!present(i) || pread(memory, data.data() + i * kPage, (end - i) * kPage, off_t(at + i * kPage)) != ssize_t((end - i) * kPage))
                        std::memset(data.data() + i * kPage, 1, (end - i) * kPage);
                    i = end;
                }
                for (std::size_t i = 0; i < n; ++i) {
                    const char *page = data.data() + i * kPage;
                    const bool zero = page[0] == 0 && std::memcmp(page, page + 1, kPage - 1) == 0;
                    if (zero && !zeros)
                        zeros = at + i * kPage;
                    else if (!zero)
                        flush(at + i * kPage);
                }
            }
            flush(to);
        }
    }
    if (memory >= 0)
        ::close(memory);
    if (pagemap >= 0)
        ::close(pagemap);
    return returned;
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
    if (++m_trims == 1)
        for (QQuickWindow *w : std::as_const(m_surfaces))   // the Dock may not draw again for hours
            w->update();
    static const bool on = [] {
        const auto zero = [](const char *name) { return qgetenv(name) == "0"; };
        return !zero("SHELF_ZERO_PAGES") && !zero("SHELF_MEMORY_SAVERS");
    }();
    if (const qint64 now = nowMs(); on && (!m_zeroPages || now - m_zeroPages >= kZeroPagesMs)) {
        m_zeroPages = now;
        // 30 ms of work: aside, and only when nobody else wants the processor
        std::thread([] {
            const sched_param none{};
            sched_setscheduler(0, SCHED_IDLE, &none);
            returnZeroPages();
        }).detach();
    }
}
