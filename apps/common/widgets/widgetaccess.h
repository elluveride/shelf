// Keyboard and screen reader access for Shelf's Qt Widgets apps; the counterpart of ShelfKit's KeyboardAccess.
// - Tab reaches the toolbar buttons too, with a focus ring; Space presses them, also those that open a menu. Where Tab is typed
//   into the document (TextEdit, Terminal) Ctrl+F5 goes to the toolbar, as on macOS, and Escape back.
// - A button that only shows a symbol is called what its tool tip says.
// - Text fields get what widgettyping.h says.
// Nothing changes before the first of these keys: clicks never take the keyboard away from the document.
#pragma once

namespace shelfui {
void installWidgetAccess();   // once, after QApplication
}
