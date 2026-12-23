// What a tab holds: one terminal, or several side by side and above each other (a tree of splitters).
#pragma once

#include <QList>
#include <QPointer>
#include <QSplitter>
#include <QWidget>

class TerminalView;

class SplitView : public QWidget
{
    Q_OBJECT
public:
    explicit SplitView(TerminalView *first, QWidget *parent = nullptr);

    TerminalView *current() const { return m_current; }
    QList<TerminalView *> views() const;           // left to right, top to bottom
    void setCurrent(TerminalView *view);
    // puts `added` to the right of (Qt::Horizontal) or below the current one; both get half of its room
    void split(TerminalView *added, Qt::Orientation direction);
    void take(TerminalView *view);                 // out of the tree; its neighbours get the room. Not the last one
    void step(int by);                             // the next or previous one gets the keyboard

Q_SIGNALS:
    void currentChanged();

protected:
    void focusInEvent(QFocusEvent *) override;

private:
    QSplitter *m_root;
    QPointer<TerminalView> m_current;
};
