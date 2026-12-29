#pragma once
#include "shelf_tokens.h"

#include <QColor>
#include <QFont>
#include <QKeySequence>
#include <QList>

class QMenu;
class QWidget;

// Preview's palette, all from design/tokens.json (color.preview, label, separator, accent) via shelf_tokens.h.
namespace shelfui {
namespace t = shelf::tokens;

inline QColor qc(const t::Rgba &c) { return QColor(c.r, c.g, c.b, qRound(c.a * 255)); }

struct Theme {
    bool dark = false;
    QColor sidebar, toolbar, canvas, thumbSelection, thumbSelectionLabel, thumbShadow;
    QColor capsule, capsuleStroke, capsuleDivider, capsuleActive, glyph;
    QColor title;                                  // of a toolbar window
    QColor label, secondaryLabel, tertiaryLabel, separator, accent, handle;
    QColor searchField, searchStroke;
    QColor highlight;        // selected text: Settings > Appearance > Text highlight color, read when the theme is made
    QColor accentInactive;   // for the accent in a window behind others: accentIn()
};

Theme makeTheme(bool dark);
bool systemPrefersDark();
const Theme &theme();
void setDarkTheme(bool dark);
// The font of Settings > Appearance (SF Pro Text unless chosen otherwise) at a point size; 1 pt = 1 logical px like the rest of
// Shelf. Widgets follow a new choice by themselves; a size worked out from it needs ShelfKit::UiFont::changed.
QFont uiFont(qreal pointSize, int weight);
void followFont();
// The accent of a control in this widget's window: grey while another window is in front. Repaints the widget when that changes.
QColor accentIn(QWidget *w);
bool inFront(QWidget *w);
// Pop-up menus of the widget apps, in macOS's shape instead of the platform style's
void styleMenu(QMenu *menu);
QMenu *newMenu(QWidget *parent, const QString &title = {});
// "Shift+S" -> Ctrl+Shift+S and Meta+Shift+S: keyd sends only the common Cmd chords as Ctrl, the others arrive as Meta
QList<QKeySequence> cmd(const QString &key);
// Markup colours offered by the colour menus: the accent presets plus black and white.
struct NamedColor { QString name; QColor color; };
QVector<NamedColor> markupPalette();
QVector<NamedColor> highlightPalette();
} // namespace shelfui
