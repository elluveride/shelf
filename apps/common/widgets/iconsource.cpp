// ShelfKit's icon resolver (shelfkit/src/icons.cpp, docs/icons.md) is compiled into the widget apps as it is, without the library
// around it, which would bring Qt Quick along. These are the functions it takes from there.
#include "assetpaths.h"
#include "icons.h"
#include "providers.h"
#include "symbols.h"

#include <QStandardPaths>

using namespace Qt::StringLiterals;

static QString place(const char *variable, const QString &usual)
{
    const QString set = qEnvironmentVariable(variable);
    return set.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + usual : set;
}

QString AssetPaths::packDir() { return place("SHELF_ASSETS", u"/shelf/apple-assets"_s); }
QString AssetPaths::placeholdersDir() { return place("SHELF_PLACEHOLDERS", u"/shelf/placeholders"_s); }
QImage shelfui::appArt(const QString &name, int px) { return ShelfKit::Icons::render(name, px); }
QByteArray ShelfKit::SymbolProvider::symbolSvg(const QString &name) { return shelfui::symbolSvg(name); }
