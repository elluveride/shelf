#pragma once
// Drop shadow for Shelf's frameless app windows (edge-to-edge sidebar under the traffic lights): asks KWin for the
// shadow shelf-decoration gives decorated windows (tokens shadow.active / shadow.inactive). Lifted from
// shelf-settings' main.cpp so other ShelfKit apps can share one copy; compile it into the app target and link
// KF6::WindowSystem.
#include <QObject>

class KWindowShadow;
class QWindow;

class ShelfWindowShadow : public QObject
{
public:
    explicit ShelfWindowShadow(QWindow *w);

private:
    void update();
    QWindow *m_window;
    KWindowShadow *m_shadow = nullptr;
    bool m_active = true;
    bool m_dirty = false;
};
