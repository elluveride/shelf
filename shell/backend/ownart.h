#pragma once
// Shelf's own wallpapers, sounds and account pictures, in packages built without Apple's files (docs/icons.md). "" elsewhere.

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

inline QString ownArtDir()
{
    if (qEnvironmentVariableIsSet("SHELF_OWN_ART"))    // tests
        return qEnvironmentVariable("SHELF_OWN_ART");
    if (QCoreApplication::instance())                  // a build tree or a private prefix, like the icons
        if (const QDir d(QCoreApplication::applicationDirPath() + QStringLiteral("/../share/shelf/own")); d.exists())
            return d.canonicalPath();
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("shelf/own"), QStandardPaths::LocateDirectory);
}
