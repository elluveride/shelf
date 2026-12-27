#pragma once
#include <QByteArray>
#include <QDir>
#include <QString>
#include <QStringList>

// Which fallback menu set (menubar/Menus.js) fits an app that exports no global menu (IDEA.md 5.1). Browsers and
// Electron apps never export one on Wayland (Zen's Flatpak runtime has no libdbusmenu-gtk3; Chromium only exports on
// X11), so they get the menus they show on a Mac instead of the generic document-app set.
namespace MenuKind {
// "firefox" | "chromium" | "electron" | "" (generic). `cmdline` is /proc/<pid>/cmdline (NUL-separated).
// `roots`: where the paths in it are to be looked up when the program has a file system of its own (Flatpak)
QString classify(const QString &appId, const QByteArray &cmdline, const QStringList &roots = {});
QStringList rootsOf(qint64 pid, const QString &proc = QStringLiteral("/proc"),
                    const QStringList &installations = {QStringLiteral("/var/lib/flatpak"), QDir::homePath() + QStringLiteral("/.local/share/flatpak")});
QString forWindow(const QString &appId, qint64 pid);   // reads /proc
}
