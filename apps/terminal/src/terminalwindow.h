// A Terminal window: tab bar (only with 2+ tabs) over a stack of terminal sessions. The window title is the
// current tab's "dir — process — cols×rows"; Shelf's KWin decoration centres it in the unified title bar.
#pragma once

#include <QWidget>

class QStackedWidget;
class TabBar;
class GlyphButton;
class TerminalView;

class TerminalWindow : public QWidget
{
    Q_OBJECT
public:
    explicit TerminalWindow(const QString &workDir = {}, const QStringList &command = {});

    static TerminalWindow *open(const QString &workDir = {}, const QStringList &command = {});

    TerminalView *current() const;
    TerminalView *newTab(const QString &workDir = {}, const QStringList &command = {});
    void closeTab(int index);

private:
    TerminalView *viewAt(int index) const;
    int indexOf(TerminalView *view) const;
    void selectTab(int index);
    void updateTitles();
    void updateTabRow();
    void applyProfile();
    void sizeToGrid(int columns, int lines);
    void correctGrid(int columns, int lines);
    template<typename F>
    void addShortcut(const QString &name, const QList<QKeySequence> &keys, F &&slot);

    TabBar *m_tabBar = nullptr;
    QWidget *m_tabRow = nullptr;
    GlyphButton *m_plus = nullptr;
    QStackedWidget *m_stack = nullptr;
};
