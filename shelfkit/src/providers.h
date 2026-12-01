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

// image://appicon/<name>  : Shelf app icon from the asset pack's icon theme, then placeholders, then the
// freedesktop icon theme (third-party apps), then a generic app icon.
class AppIconProvider : public QQuickImageProvider
{
public:
    AppIconProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};

// Registers both providers on an engine. Every Shelf process calls this once.
SHELFKIT_EXPORT void registerImageProviders(QQmlEngine *engine);

} // namespace ShelfKit
