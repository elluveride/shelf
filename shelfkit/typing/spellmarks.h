#pragma once
// The misspelt words of one text on screen. Only the paragraphs in sight are looked at, after a pause and in the speller's
// thread, so the length of the document doesn't matter. What is found hangs on the paragraphs (QTextBlockUserData) and is
// painted over the text: the document itself, what is saved of it and its undo history never change.
#include "speller.h"

#include <QPainter>
#include <QPointer>
#include <QRectF>
#include <QTextDocument>
#include <QTimer>

class SpellMarks : public QObject
{
    Q_OBJECT
public:
    // What differs between QTextEdit, QPlainTextEdit and QML's TextEdit
    struct View {
        std::function<QTextDocument *()> document;
        std::function<std::pair<int, int>()> visible;      // first and last position in sight
        std::function<QRectF(int)> caretAt;                // where the caret stands at a position
        std::function<int()> caret;
        std::function<bool()> wanted;                      // editable, and meant for prose
        std::function<void()> repaint;
    };
    SpellMarks(View view, QObject *parent);
    ~SpellMarks() override;

    static SpellMarks *of(const QObject *target);          // the one attached to a text field, or null

    void viewMoved();                                      // scrolled, resized: other paragraphs may be in sight
    void caretMoved();
    void documentChanged();                                // the view shows another one
    QList<QRectF> underlines() const;                      // one per line a word is on, in the view's coordinates
    void paint(QPainter *p, bool dark) const;

    struct Word { int position = -1, length = 0; QString text; };
    Word wordAt(int position) const;                       // the misspelt word there, if it is one
    void replace(const Word &w, const QString &with);      // one step to undo
    void ignore(const QString &word);                      // in this document, until it is closed

private:
    void edited(int from, int removed, int added);
    void check();
    QList<Word> words() const;                             // in sight
    View m_view;
    QPointer<QTextDocument> m_doc;
    QTimer m_soon;
    int m_typing = -1;                                     // the word being typed isn't judged yet
    bool m_using = false;
};
