#pragma once
#include <QObject>
#include <QSet>
#include <QTimer>

#include <atomic>

class QQuickWindow;

// Gives back what the shell's surfaces hold but don't use (budget: IDEA.md 11, 250 MB).
// Every QQuickWindow has its own render thread, OpenGL context, copy of each font face and textures, and Qt keeps them
// when the window hides: opening each panel once added ~240 MB for good. A surface hidden for keepMs gives them up (Qt
// builds them again on the next show); closing and reopening within that time stays as fast as before.
class SurfaceMemory : public QObject
{
    Q_OBJECT
public:
    // 30 s; the harness (SHELF_DEV_INPUT=1) can shorten it with SHELF_PANEL_KEEP_MS
    static int keepMs();

    // Call first in main(): allocator settings (big buffers go back to the system when freed, few arenas), no Mesa
    // command thread per context (a shell's few draw calls gain nothing from it)
    static void configureProcess();

    explicit SurfaceMemory(QObject *parent = nullptr);
    void watch(QQuickWindow *w);
    // return free heap pages to the system once nothing is animating
    void trimSoon();

private:
    void releaseGraphics(QQuickWindow *w);
    void trim();
    QSet<QQuickWindow *> m_surfaces;
    bool animating() const;
    // steady-clock ms of the last frame of any surface; written by the render threads, so a frame costs no extra wakeup
    std::atomic<qint64> m_lastFrame{0};
    QTimer m_trim;
};
