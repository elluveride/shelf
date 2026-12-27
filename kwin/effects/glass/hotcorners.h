#pragma once
// Hot corners (IDEA.md 5.11 / macOS Desktop & Dock > Hot Corners): each screen corner can run Mission Control,
// Application Windows, Desktop, Notification Center, Apps, Start Screen Saver or
// Lock Screen. Settings writes the choice to
// ~/.config/shelf/shell.conf [HotCorners] topLeft/topRight/bottomLeft/bottomRight (= action id, "" = none); this
// reserves the configured corners as KWin electric borders and runs the action when the pointer hits one (KWin's
// own push/delay/cooldown rules apply). Actions outside KWin go to their owners over D-Bus.
#include "effect/globals.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QString>

namespace KWin
{
class Effect;
class DesktopReveal;

class HotCorners : public QObject
{
    Q_OBJECT
public:
    HotCorners(Effect *effect, DesktopReveal *reveal);
    ~HotCorners() override;
    bool activate(ElectricBorder border);   // Effect::borderActivated
    void reload();

private:
    Effect *m_effect;
    DesktopReveal *m_reveal;
    QHash<int, QString> m_actions;   // ElectricBorder -> action
    QFileSystemWatcher m_watch;
    QString m_path;
};
}
