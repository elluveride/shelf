#pragma once
// Touchpad gestures the shell owns but only the compositor sees (IDEA.md 5.11): pinch with thumb + three fingers
// opens Apps, spread closes it (or reveals the desktop when Apps is closed). Progress is streamed 1:1 to shelf-shell
// as org.shelf.Glass.ShellGesture(kind, progress, ended) and the shell drives the view from it; the spring only runs
// after release. kind: "apps-pinch" | "spread".
#include <QObject>

#include <memory>

class QAction;

namespace KWin
{
class GlassDBus;

class ShellGestures : public QObject
{
    Q_OBJECT
public:
    ShellGestures(GlassDBus *dbus, QObject *parent);
    ~ShellGestures() override;

private:
    GlassDBus *m_dbus;
    std::unique_ptr<QAction> m_pinchDone, m_spreadDone;
    double m_pinch = 0, m_spread = 0;
};
}
