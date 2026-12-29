#pragma once
// Typing as on a Mac in every text field of an app: the accents of a held key, Emacs keys, and (where the field asks for it)
// smart quotes, dashes and capitals. It works through what Qt gives input methods, so a QLineEdit and a QML TextInput are the
// same to it.
//
// A field can say (as a property, in QML `property bool smartText: true`):
//   smartText   true: prose, quotes and dashes become curly; off unless set, because fields hold addresses and commands
//   spellCheck  false: no spelling lines in this multi-line field, and no text replacements
// Physical Ctrl reaches a Shelf app as Ctrl+Alt+Cmd for the Emacs keys (keyd/apps.conf): Cmd+A arrives as plain Ctrl+A.
#include "choicepopover.h"

#include <QColor>
#include <QFont>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QTextDocument>
#include <QTimer>

#include <functional>

class QKeyEvent;
class QWindow;

class Typing : public QObject
{
    Q_OBJECT
public:
    struct Host {
        std::function<QTextDocument *(QObject *)> document;   // of a multi-line field, else null
        std::function<bool(const QObject *)> inSight;          // the field and its window are shown, and it isn't disabled
        std::function<QRectF(QObject *, QRectF)> toWindow;     // a rectangle of the field in its window
        std::function<bool()> dark;
        std::function<QColor()> accent;
        std::function<QFont()> font;
        std::function<void(QObject *)> focused;                // a text field got the keyboard
    };
    static Typing *install(const Host &host);      // once per app; null: there is one already
    static Typing *instance();

    // the field with the keyboard, or the one that had it when this app's window lost it
    QObject *textField() const;
    QRectF caretInWindow(QObject *field) const;
    QTextDocument *document(QObject *field) const { return m_host.document(field); }   // of a multi-line field, else null
    bool inSight(const QObject *field) const { return m_host.inSight(field); }
    static bool isText(const QObject *o);
    static bool isSecret(QObject *field);
    // the last smart change to `doc` is what Undo takes back now: where the caret stood before it, else -1. (Qt's undo leaves
    // the caret in the word that got its small letter back.)
    static int caretBeforeChange(const QTextDocument *doc);
    // suggestions below a word, or a field's menu (Qt Quick; the widget apps have their own menus)
    void showList(QWindow *over, const QRectF &word, const QStringList &choices, int separatorBefore, std::function<void(int)> picked, const QString &title = {});
    ChoicePopover *popover() const { return m_popover; }
    void closePopover();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    explicit Typing(const Host &host, QObject *parent);
    bool press(QWindow *w, QKeyEvent *e);
    bool popoverKey(QKeyEvent *e, bool act);
    void held();
    void pick(int i);
    bool emacs(QWindow *w, QObject *field, QKeyEvent *e);
    void smart(QObject *field, const QString &typed);
    bool replace(QObject *field, int behind);
    void change(QTextDocument *doc, int position, int length, const QString &with, int caret);
    void send(QWindow *w, int key, Qt::KeyboardModifiers mods = {}, const QString &text = {});

    Host m_host;
    QPointer<ChoicePopover> m_popover;
    QPointer<QObject> m_field;                     // the popover's
    std::function<void(int)> m_picked;
    QPointer<QObject> m_last;                      // see textField()
    bool m_bridged = false;
    int m_heldKey = 0;
    QString m_heldText;
    QPointer<QObject> m_heldField;
    bool m_swallow = false;                        // the held key repeats, but its popover is or was there
    QTimer m_hold;
    QString m_killed;
    bool m_killing = false, m_inside = false;
};
