#pragma once
#include "shelfkit_export.h"
#include <QList>
#include <QString>
#include <QUrl>

// Wallpaper Engine's wallpapers in the user's Steam folders (docs/wallpaper-engine.md). In ShellSettings.wallpaper they go
// by "wpe-<folder>": the Workshop's number, or the folder's name for the ones that come with Wallpaper Engine.
namespace shelf::engine {
struct Wallpaper {
    QString name, title, type, dir;   // type: scene | video | web
    QUrl still;                       // a frame the player drew before, else the author's preview
    bool isValid() const { return !name.isEmpty(); }
};
struct Library {
    QList<Wallpaper> wallpapers;      // by title
    int windowsOnly = 0;              // programs, which only run on Windows
    QString assets;                   // Wallpaper Engine's own assets folder, "" = it isn't installed
    bool steam = false;
};
SHELFKIT_EXPORT bool isName(const QString &wallpaper);
SHELFKIT_EXPORT Library library();
SHELFKIT_EXPORT Wallpaper find(const QString &name);
SHELFKIT_EXPORT QString stillFile(const QString &name);     // where the player's frame is kept
SHELFKIT_EXPORT QString problemFile(const QString &name);   // why it couldn't be shown (the shell writes, Settings reads)
SHELFKIT_EXPORT QString player();                           // linux-wallpaperengine, "" = not installed
}
