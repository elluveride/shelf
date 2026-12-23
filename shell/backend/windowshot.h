#pragma once
#include <QImage>
#include <QString>
#include <functional>

class QObject;

// One window's picture from KWin (ScreenShot2.CaptureWindow; the shell's desktop file lists that restricted interface),
// in memory only. `done` runs once: with a null image and KWin's reason when there is none, never after `ctx` is gone.
void captureWindow(const QString &uuid, QObject *ctx, std::function<void(const QImage &, const QString &error)> done);
