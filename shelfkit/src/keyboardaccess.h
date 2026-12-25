// Keyboard and screen reader access to everything that can be clicked in a Qt Quick window, without every button having to
// bring its own: what has a TapHandler or a MouseArea for the left button is a control.
//
// - Tab and Shift+Tab go through the controls in sight, with a focus ring; Space clicks the one that has it. A list is one
//   stop: the arrows go through its rows, and through a row of buttons; they move a slider (value, moved()). Controls that
//   take the focus themselves (activeFocusOnTab) and text fields keep their own ways, and so does a window that handles Tab.
//   A view with the keyboard (Finder's files) is one stop: the arrows are for what is in it.
// - While a screen reader runs, each gets a role, a name and a press action unless its QML gives it one (Accessible.*). The
//   name is the text on it, or what its symbol stands for.
//
// Nothing happens before Tab is pressed or a screen reader asks: no timer, no walk through the items.
// Opt out: `property bool keyboardSkip: true` on an item takes it and what is in it out of the Tab order.
#pragma once

#include "shelfkit_export.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QQuickItem;
class QQuickWindow;

class SHELFKIT_EXPORT KeyboardAccess : public QObject
{
    Q_OBJECT
public:
    static void install();   // once per application; providers.cpp does it for every app

    struct Control {
        QPointer<QQuickItem> item;
        QString name;
        bool own = false;    // brings its own focus or text cursor
        bool tab = true;     // a stop for Tab (not in a view that has the keyboard, not with keyboardSkip)
        QPointer<QQuickItem> view = nullptr;   // the list it is a row of
    };
    // what can be clicked right now, in the order of the items (also for the tests)
    static QList<Control> controls(QQuickWindow *window);
    static QString nameOf(QQuickItem *item);
    static void click(QQuickItem *item);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    explicit KeyboardAccess(QObject *parent);
    void prepare(QQuickWindow *window);
    bool arrow(QQuickItem *on, int key);
    void focusMoved(QQuickWindow *window);
    void describe();
    void placeRing();
    static bool marked(const QQuickItem *item);

    QPointer<QQuickItem> m_ring, m_on;
    QHash<QQuickWindow *, QPointer<QQuickItem>> m_before;   // what had the focus before Tab
    QTimer m_soon;
    bool m_clicking = false;
};
