#pragma once
// The green button's tile menu (IDEA.md 5.3, macOS 15+): a client (shelf-decoration, ShelfKit's TrafficLights) says
// "the pointer rests on my green light"; only the compositor knows which window that is and where it sits, so it
// answers with org.shelf.Glass.TileMenuRequested and shelf-shell draws the menu there. The choice comes back as
// TileWindow and uses KWin's own quick tiling, maximize and full screen (the same as Ctrl+Opt+arrows).
#include <QList>
#include <QObject>
#include <QString>

namespace KWin
{
class GlassDBus;
class Window;

class TileMenu : public QObject
{
    Q_OBJECT
public:
    TileMenu(GlassDBus *dbus, QObject *parent);
    void request(double x, double y);   // bottom centre of the light, in the window's frame coordinates
    // action: left | right | top | bottom | fill | left-right | left-quarters | quarters | fullscreen | screen:<name>
    bool apply(const QString &uuid, const QString &action);

    // Jarvis' window tools (agent/shelf_agent/system.py). JSON [{id, app, title, active, minimized, fullScreen, display, space, here}],
    // front window first; the windows a person would count, without Shelf's own surfaces and what is hidden or closed to a dot
    static QString list();
    // The actions above, and front | center | minimize | restore. Returns the windows it moved as they were, for putBack ("" = refused)
    QString arrange(const QString &uuid, const QString &action);
    static bool putBack(const QString &before);
    static bool close(const QString &uuid);

private:
    static bool tileable(const Window *w);
    static bool listed(const Window *w);
    static QList<Window *> neighbours(const Window *w);   // other windows to arrange beside it, last used first
    GlassDBus *m_dbus;
};
}
