// One terminal session (a tab): Konsole's terminal KPart (konsolepart) running the user's shell. Works out the
// macOS-style title parts: working directory name, foreground process name and the grid size.
#pragma once

#include <KParts/ReadOnlyPart>

#include <QPointer>
#include <QTimer>
#include <QWidget>

class QKeyEvent;
class TerminalInterface;

class TerminalView : public QWidget
{
    Q_OBJECT
public:
    // command empty = the user's shell (fish preferred). workDir empty = home.
    TerminalView(const QString &workDir, const QStringList &command, const QString &profile = {}, QWidget *parent = nullptr);
    ~TerminalView() override;

    bool isValid() const { return m_part; }
    QString currentDir() const;      // cwd of the foreground process
    QString tabTitle() const;        // "taylor — fish"
    QString fullTitle() const;       // "taylor — fish — 80×24"
    QSize grid() const { return m_grid; }
    int shellPid() const;            // 0 or less: none (any more)
    void applyProfile();
    QString profileName() const { return m_profile; }        // empty = the default one, whichever that is
    void setProfile(const QString &name) { m_profile = name; applyProfile(); }
    QSize chromeSize() const;        // pixels around the character grid (margins, scroll bar)
    QSize displayDelta(int columns, int lines) const;   // size change that gives the display this grid

    // Terminal.app menu commands, forwarded to Konsole's session actions
    void copyClipboard();
    void pasteClipboard();
    void clear();                    // Clear to Start (scrollback + screen)
    void toggleShowSearchBar();
    void zoomIn();
    void zoomOut();
    void resetZoom();

    static QString preferredShell();

Q_SIGNALS:
    void titleInfoChanged();
    void finished();

protected:
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private Q_SLOTS:
    void refresh();
    void overrideShortcut(QKeyEvent *event, bool &override);
    void showContextMenu(const QPoint &pos);

private:
    bool wholeScale() const;         // 100 or 200 %, where cells end on whole pixels
    int foregroundPid() const;
    QSize readGrid() const;
    bool trigger(const char *action, bool needsShell = false);
    void stripPartShortcuts();
    QWidget *display() const;        // Konsole::TerminalDisplay

    QPointer<KParts::ReadOnlyPart> m_part;
    TerminalInterface *m_term = nullptr;
    QTimer m_poll;
    QTimer m_soon;
    QString m_profile, m_applied;
    int m_shell = 0;
    QByteArray m_shellStart;
    QString m_dirName;
    QString m_process;
    QSize m_grid;
};
