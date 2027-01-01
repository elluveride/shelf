#include "spaces.h"
#include "glass.h"

#include "core/output.h"
#include "virtualdesktops.h"
#include "window.h"
#include "workspace.h"

namespace KWin
{

Spaces::Spaces(GlassDBus *dbus, QObject *parent)
    : QObject(parent)
    , m_dbus(dbus)
{
    connect(VirtualDesktopManager::self(), &VirtualDesktopManager::currentChanged, this, &Spaces::tell);
    connect(workspace(), &Workspace::outputsChanged, this, &Spaces::tell);
}

void Spaces::place(Window *w, const QString &scope)
{
    if (!w || !scope.startsWith(kScope))
        return;
    if (VirtualDesktop *d = VirtualDesktopManager::self()->desktopForId(scope.mid(kScope.size())))
        w->setDesktops({d});
}

QStringList Spaces::shown()
{
    QStringList out;
    for (LogicalOutput *o : workspace()->outputs())
        if (const VirtualDesktop *d = VirtualDesktopManager::self()->currentDesktop(o))
            out << o->name() + u'=' + d->id();
    return out;
}

void Spaces::tell()
{
    const QStringList now = shown();
    if (now == m_told)
        return;
    m_told = now;
    Q_EMIT m_dbus->SpacesShown(now);
}
}
