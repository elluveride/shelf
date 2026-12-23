#pragma once
// Can anyone see this spot of the desktop? The shell asks for places that change all the time (the Clock widget's hands)
// and stops while a window covers them, the display is off or the session is locked: a client can't tell, KWin keeps
// sending frame callbacks to covered surfaces.
#include <QHash>
#include <QObject>
#include <QTimer>

#include "core/rect.h"

namespace KWin
{
class GlassDBus;
class Window;

class AreaWatch : public QObject
{
    Q_OBJECT
public:
    AreaWatch(GlassDBus *dbus, QObject *parent);
    void watch(const QString &id, const RectF &area);   // global coordinates; an empty area ends it
    void clear();

private:
    struct Area {
        RectF rect;
        bool seen = true;
    };
    static bool visible(const RectF &area);
    void track(Window *w);
    void later();      // something moved: look again soon, at most every 200 ms
    void check();
    GlassDBus *m_dbus;
    QHash<QString, Area> m_areas;
    QTimer m_soon;
};
}
