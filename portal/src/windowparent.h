#pragma once
#include <QPair>
#include <QString>

class QWindow;

// Attaches a portal dialog to the app window that asked for it (the request's parent_window):
// "wayland:<handle>" is an xdg-foreign v2 handle the app exported; importing it and calling set_parent_of makes the
// dialog a transient of that window (KWin keeps it above the app, centres it on it and moves it along). Modal
// requests also go through xdg-dialog-v1 set_modal, so KWin dims and blocks the parent like a macOS sheet.
// "x11:<xid>" parents only exist for X11 apps (XWayland); a Wayland dialog can't be parented to them, so those
// just get a centred dialog.
namespace WindowParent
{
void attach(QWindow *window, const QString &parentHandle, bool modal);
// "wayland:abc" -> {"wayland", "abc"}; anything malformed -> {} (tests)
inline QPair<QString, QString> parse(const QString &parentHandle)
{
    const qsizetype colon = parentHandle.indexOf(u':');
    if (colon <= 0 || colon == parentHandle.size() - 1)
        return {};
    const QString kind = parentHandle.left(colon);
    if (kind != QLatin1String("wayland") && kind != QLatin1String("x11"))
        return {};
    return {kind, parentHandle.mid(colon + 1)};
}
}
