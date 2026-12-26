#pragma once
#include <QGuiApplication>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <malloc.h>

// For the small helpers that wait all day and now and then show a window (portal, polkit agent, net agent). Left alone, glibc
// gives each window's render and driver threads a heap of their own and keeps all of it when the window is gone: after five
// Open dialogs the portal held 157 MB for 23 MB in use. The shell does the same in shell/backend/surfacememory.cpp.
namespace ShelfKit::Heap
{
// first in main()
inline void configure()
{
    mallopt(M_ARENA_MAX, 2);
    mallopt(M_MMAP_THRESHOLD, 256 * 1024);   // fixed: glibc otherwise raises it with every big picture
    mallopt(M_TRIM_THRESHOLD, 1024 * 1024);
}

// Once `window` is gone and what follows from it is done, what it leaves free goes back to the system. Not under the next dialog
// (it takes up to some 20 ms, a hitch while that one opens or somebody types a password): that one trims when it goes.
inline void trimAfter(QWindow *window)
{
    QObject::connect(window, &QObject::destroyed, qApp, [] {
        QTimer::singleShot(3000, qApp, [] {
            const auto windows = QGuiApplication::topLevelWindows();
            if (std::none_of(windows.cbegin(), windows.cend(), [](const QWindow *w) { return w->isVisible(); }))
                malloc_trim(0);
        });
    });
}
}
