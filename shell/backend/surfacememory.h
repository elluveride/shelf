#pragma once
#include <QObject>
#include <QSet>
#include <QTimer>

#include <atomic>

class QQuickWindow;

// Gives back what the shell's surfaces hold but don't use (budget: IDEA.md 11, 250 MB).
// Every QQuickWindow has its own render thread, OpenGL context, copy of each font face and textures, and Qt keeps them
// when the window hides: opening each panel once added ~240 MB for good. A hidden surface gives them up in two steps
// (Qt builds them again on the next show):
// - after texturesMs its textures, glyphs and scene graph;
// - after goneMs the context and its thread too, and OnDemand.qml destroys the panels that are rarely used. Not sooner:
//   Mesa (zink on NVK, 26.3) loses 0.1-0.4 MB with every context destroyed, so this must stay a rare event.
class SurfaceMemory : public QObject
{
    Q_OBJECT
public:
    static constexpr int texturesMs = 30'000;
    // 10 min; the harness (SHELF_DEV_INPUT=1) can shorten it with SHELF_PANEL_KEEP_MS
    static int goneMs();

    // Call first in main(): allocator settings (big buffers go back to the system when freed, few arenas), no Mesa
    // command thread per context (a shell's few draw calls gain nothing from it)
    static void configureProcess();

    explicit SurfaceMemory(QObject *parent = nullptr);
    void watch(QQuickWindow *w);
    // return free heap pages to the system once nothing is animating
    void trimSoon();

private:
    void release(QQuickWindow *w, bool context);
    void trim();
    QSet<QQuickWindow *> m_surfaces;
    bool animating() const;
    // steady-clock ms of the last frame of any surface; written by the render threads, so a frame costs no extra wakeup
    std::atomic<qint64> m_lastFrame{0};
    QTimer m_trim;
};
