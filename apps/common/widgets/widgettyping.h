#pragma once
// The Qt Widgets side of shelfkit/typing: accents and Emacs keys in every field, spelling lines and suggestions in the
// multi-line ones. installWidgetAccess() installs it. TextEdit says with setProse() which texts are prose.
#include <QPoint>

class QMenu;
class QWidget;

namespace shelfui {
void installTyping();
// `edit`: a QTextEdit or QPlainTextEdit. Code gets neither.
void setProse(QWidget *edit, bool smart, bool spelling);
void typingDocumentChanged(QWidget *edit);                          // after setDocument()
void addJarvis(QMenu *menu, QWidget *edit);                // "Write with Jarvis…" for its selected text, last in the menu
bool addSpelling(QMenu *menu, QWidget *edit, const QPoint &pos);    // suggestions for the misspelt word there, first in the menu
}
