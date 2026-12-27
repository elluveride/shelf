/*
    shelf-glass: the desktop fades into the screen saver (docs/IDEA2.0.md 5.9, docs/screen-saver.md).
    SPDX-License-Identifier: GPL-2.0-or-later

    The screen saver lives in the lock screen. KWin locks first, as always; this only keeps a picture of the desktop as it
    was on the screens until the lock screen is up, and lets it fade. It takes part only while no password is due yet (the
    grace time after an idle lock): the first key or movement would bring that desktop back anyway. Lock Screen, sleep and
    "Require password: immediately" never show the desktop once the lock is on. Input and the lock are not involved.
*/
#pragma once

#include <QObject>
#include <QTimer>

#include <chrono>
#include <memory>
#include <unordered_map>

namespace KWin
{
class EffectWindow;
class GLTexture;
class LogicalOutput;
class RenderViewport;

class SaverFade : public QObject
{
    Q_OBJECT

public:
    explicit SaverFade(QObject *parent);
    ~SaverFade() override;

    bool active() const { return !m_shots.empty(); }
    void draw(const RenderViewport &viewport, LogicalOutput *screen);   // after everything else was painted
    void finishFrame();                                                 // postPaintScreen

private:
    struct Shot {
        std::unique_ptr<GLTexture> texture;
        bool fading = false;
        std::chrono::steady_clock::time_point start;
    };
    static bool enabled();
    static bool inGrace();
    void capture();
    void windowAdded(EffectWindow *w);
    void drop();
    double left(const Shot &shot) const;   // 1..0
    std::unordered_map<LogicalOutput *, Shot> m_shots;
    QTimer m_limit;   // the lock screen never came: fade all the same
};

} // namespace KWin
