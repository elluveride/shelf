#pragma once
#include "uifont.h"

#include <QQmlEngine>

// UiFont in QML; only Tokens.qml asks it, everybody else takes Tokens' fonts.
struct UiFontQml
{
    Q_GADGET
    QML_FOREIGN(ShelfKit::UiFont)
    QML_NAMED_ELEMENT(UiFont)
    QML_SINGLETON
public:
    static ShelfKit::UiFont *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(ShelfKit::UiFont::instance(), QJSEngine::CppOwnership);
        return ShelfKit::UiFont::instance();
    }
};
