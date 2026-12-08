#pragma once
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace preview {
// SF Symbol by name: the owner's asset pack (<pack>/symbols/<name>.svg, SF Symbols exports) first, then ShelfKit's
// FOSS stand-ins compiled in from shelfkit/symbols (same lookup as ShelfKit's SymbolProvider), recoloured.
QPixmap symbolPixmap(const QString &name, const QColor &color, int size, qreal dpr);
bool hasSymbol(const QString &name);
} // namespace preview
