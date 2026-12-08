#pragma once
#include "shelf_tokens.h"

#include <QColor>
#include <QFont>

// Preview's palette, all from design/tokens.json (color.preview, label, separator, accent) via shelf_tokens.h.
namespace preview {
namespace t = shelf::tokens;

inline QColor qc(const t::Rgba &c) { return QColor(c.r, c.g, c.b, qRound(c.a * 255)); }

struct Theme {
    bool dark = false;
    QColor sidebar, toolbar, canvas, thumbSelection, thumbSelectionLabel, thumbShadow;
    QColor capsule, capsuleStroke, capsuleDivider, capsuleActive, glyph;
    QColor label, secondaryLabel, tertiaryLabel, separator, accent, handle;
    QColor searchField, searchStroke;
};

Theme makeTheme(bool dark);
bool systemPrefersDark();
const Theme &theme();
void setDarkTheme(bool dark);
// SF Pro Text (tokens fontFamilyText) at a point size; 1 pt = 1 logical px like the rest of Shelf.
QFont uiFont(qreal pointSize, int weight);
// Markup colours offered by the colour menus: the accent presets plus black and white.
struct NamedColor { QString name; QColor color; };
QVector<NamedColor> markupPalette();
QVector<NamedColor> highlightPalette();
} // namespace preview
