#pragma once
// A wallpaper per Space (Settings > Wallpaper > Show on all Spaces off). The shell draws a surface for each Space, but a layer
// surface can't say which one it is for: its scope "shelf-space:<id>" does, and this puts it there, so it slides with the Space and
// KWin leaves out the others. And it tells which Space each display shows (org.shelf.Glass.SpacesShown), which KWin's own D-Bus
// interface only says for the display in use.
#include <QObject>
#include <QStringList>

namespace KWin
{
class GlassDBus;
class Window;

class Spaces : public QObject
{
    Q_OBJECT
public:
    static constexpr QStringView kScope = u"shelf-space:";
    Spaces(GlassDBus *dbus, QObject *parent);
    static void place(Window *w, const QString &scope);
    static QStringList shown();   // "<display>=<id of the Space>"

private:
    void tell();
    GlassDBus *m_dbus;
    QStringList m_told;
};
}
