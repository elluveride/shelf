#pragma once
#include <QObject>
#include <QSet>
#include <QTimer>

#include <atomic>

class QQuickWindow;

// Gives back what the shell's surfaces hold but don't use (budget: IDEA.md 11, 250 MB).
// Every QQuickWindow has its own render thread, OpenGL context, copy of each font face and textures, and Qt keeps them
// when the window hides: opening each panel once added ~240 MB for good. So (Qt builds it all again on the next show):
// - texturesMs after hiding, a surface gives up its textures, glyphs and scene graph;
// - rareMs after closing, OnDemand.qml destroys the panels that are rarely used, which frees the most.
// The OpenGL context (2 MB) and the thread stay with the window. They used to go ten minutes after hiding, but Mesa (zink on NVK,
// 26.3) loses 0.15-0.2 MB with every context destroyed while another one draws: in the turnover of eight hours that made
// 230 MB of 380 (tools/dev/soak.sh, docs/mesa-context-leak.md). For the same reason OnDemand.qml keeps a panel for
// good once it has been built three times. Do not hand contexts on from a closed window to the next instead: it was tried, and
// Mesa then showed the new window's frame on the old one's surface now and then, which ends the connection to KWin.
class SurfaceMemory : public QObject
{
    Q_OBJECT
public:
    static constexpr int texturesMs = 30'000;
    // a minute; the harness (SHELF_DEV_INPUT=1) can shorten it with SHELF_PANEL_KEEP_MS
    static int rareMs();

    // Call first in main(): allocator settings (big buffers go back to the system when freed, few arenas).
    // Fonts and OpenGL contexts are made cheaper in sharedfonts.cpp and glcontexts.cpp
    static void configureProcess();

    explicit SurfaceMemory(QObject *parent = nullptr);
    void watch(QQuickWindow *w);
    // return free heap pages to the system once nothing is animating
    void trimSoon();
    // gives pages that hold nothing but zeros back to the system; how many bytes. Any thread.
    static qsizetype returnZeroPages();

private:
    static void releaseCompiler();
    void release(QQuickWindow *w);
    void trim();
    QSet<QQuickWindow *> m_surfaces;
    bool animating() const;
    // steady-clock ms of the last frame of any surface; written by the render threads, so a frame costs no extra wakeup
    std::atomic<qint64> m_lastFrame{0};
    QTimer m_trim;
    std::atomic<int> m_trims{0};
    qint64 m_zeroPages = 0;
};
