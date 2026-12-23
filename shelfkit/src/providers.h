#pragma once
#include "shelfkit_export.h"
#include <QQuickImageProvider>

class QQmlEngine;

namespace ShelfKit
{

// image://symbol/<name>?c=<#AARRGGBB>  : SF Symbol (asset pack) or Shelf stand-in, recoloured, rendered at the
// requested size (SVG, so crisp at any scale).
class SHELFKIT_EXPORT SymbolProvider : public QQuickImageProvider
{
public:
    SymbolProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    static QByteArray symbolSvg(const QString &name); // exposed for tests
};

// image://appicon/<name>?dark=1&full=1  : the icon of an app, folder or place (icons.h). `full`: folder art fills its
// cell (Finder's grid) instead of sitting on the app icon grid.
class SHELFKIT_EXPORT AppIconProvider : public QQuickImageProvider
{
public:
    AppIconProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};

// image://docicon/<type>/<LABEL>  : a document sheet with its type's symbol; get the URL from AssetPaths.docIcon().
class SHELFKIT_EXPORT DocIconProvider : public QQuickImageProvider
{
public:
    DocIconProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};

// Registers the providers on an engine. Every Shelf process calls this once.
SHELFKIT_EXPORT void registerImageProviders(QQmlEngine *engine);

} // namespace ShelfKit
