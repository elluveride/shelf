// A Terminal window: tab bar (only with 2+ tabs) over a stack of terminal sessions. The window title is the
// current tab's "dir — process — cols×rows"; Shelf's KWin decoration centres it in the unified title bar.
#pragma once

#include <QWidget>

class QStackedWidget;
class TabBar;
class GlyphButton;
class SplitView;
class QMenu;
class QMenuBar;
class QAction;
class TerminalView;

class TerminalWindow : public QWidget
{
    Q_OBJECT
public:
    explicit TerminalWindow(const QString &workDir = {}, const QStringList &command = {}, const QString &profile = {});

    static TerminalWindow *open(const QString &workDir = {}, const QStringList &command = {}, const QString &profile = {});

    TerminalView *current() const;                 // the terminal with the keyboard, in the tab in front
    SplitView *currentTab() const { return tabAt(currentIndex()); }
    int tabCount() const;
    TerminalView *newTab(const QString &workDir = {}, const QStringList &command = {}, const QString &profile = {});
    TerminalView *splitPane(Qt::Orientation direction);
    void closePane();                              // Cmd+W: this terminal, then its tab, then the window
    void closeTab(int index);

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    int currentIndex() const;
    SplitView *tabAt(int index) const;
    TerminalView *makeView(const QString &workDir, const QStringList &command, const QString &profile);
    void ended(TerminalView *view);
    void buildMenus();
    void fillProfileMenus();
    void selectTab(int index);
    void updateTitles();
    void updateTabRow();
    void applyProfile();
    void updateBlur();
    void sizeToGrid(int columns, int lines);
    void correctGrid(int columns, int lines);
    template<typename F>
    QAction *addShortcut(const QString &name, const QList<QKeySequence> &keys, F &&slot);

    TabBar *m_tabBar = nullptr;
    QWidget *m_tabRow = nullptr;
    GlyphButton *m_plus = nullptr;
    QStackedWidget *m_stack = nullptr;
    QMenuBar *m_menuBar = nullptr;
    QMenu *m_newWindowMenu = nullptr, *m_newTabMenu = nullptr, *m_profileMenu = nullptr;
};
