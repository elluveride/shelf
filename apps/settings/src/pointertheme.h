#pragma once
#include <QByteArray>
#include <QColor>
#include <QString>

// Settings > Accessibility > Display > Pointer outline and fill colour: a copy of the cursor theme with its black turned
// into the fill colour and its white into the outline colour. Coloured parts (the wait cursor, the green plus) stay.
namespace PointerTheme
{
// "ShelfPointer-<fill>-<outline>": the colours are in the name, because KWin loads a theme again only under a new one
QString nameFor(const QColor &fill, const QColor &outline);
// one Xcursor file, recoloured; empty = not one
QByteArray recoloured(const QByteArray &xcursor, const QColor &fill, const QColor &outline);
// `icons`: the folder themes are written to. Returns the theme's name, "" if it couldn't be made. Whole or not at all.
QString create(const QString &source, const QString &icons, const QColor &fill, const QColor &outline);
void removeOthers(const QString &icons, const QString &keep);   // earlier ones of ours
}
