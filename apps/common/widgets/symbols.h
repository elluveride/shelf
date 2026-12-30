#pragma once
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace shelfui {
// SF Symbol by name: the owner's asset pack (<pack>/symbols/<name>.svg, SF Symbols exports) first, then ShelfKit's
// FOSS stand-ins compiled in from shelfkit/symbols (same lookup as ShelfKit's SymbolProvider), recoloured.
QPixmap symbolPixmap(const QString &name, const QColor &color, int size, qreal dpr);
bool hasSymbol(const QString &name);
QByteArray symbolSvg(const QString &name);         // as it is in the pack or compiled in; empty = there is none
QImage appArt(const QString &name, int px);        // Shelf's icon of an app (icons.h), when the pack's PNG isn't there
} // namespace shelfui
