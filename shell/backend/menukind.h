#pragma once
#include <QByteArray>
#include <QString>

// Which fallback menu set (menubar/Menus.js) fits an app that exports no global menu (IDEA.md 5.1). Browsers and
// Electron apps never export one on Wayland (Zen's Flatpak runtime has no libdbusmenu-gtk3; Chromium only exports on
// X11), so they get the menus they show on a Mac instead of the generic document-app set.
namespace MenuKind {
// "firefox" | "chromium" | "electron" | "" (generic). `cmdline` is /proc/<pid>/cmdline (NUL-separated).
QString classify(const QString &appId, const QByteArray &cmdline);
QString forWindow(const QString &appId, qint64 pid);   // reads /proc
}
