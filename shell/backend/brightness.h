#pragma once
#include <QByteArray>
#include <QStringList>

// Display brightness for Control Center, the brightness keys and the HUD (IDEA.md 5.5). KWin 6.8 owns per-output
// brightness (DDC/CI on desktop monitors, the backlight on laptops, or its own dimming) and kscreen-doctor sets it;
// only without that does a real backlight go through brightnessctl --class=backlight. Plain brightnessctl picks the
// first LED device on a desktop (the keyboard's Kana LED), so the Display slider used to toggle a keyboard light.
namespace Brightness {
struct Outputs {
    QStringList names;   // enabled outputs that report a brightness, main display first
    double value = -1;   // the main display's brightness 0..1, -1 when no output offers one
};
Outputs parseKScreen(const QByteArray &json);    // `kscreen-doctor -j`
QStringList kscreenArgs(const QStringList &outputs, double value);   // output.<name>.brightness.<0-100> each
}
