// One terminal session (a tab). Runs the user's shell and works out the macOS-style title parts:
// working directory name, foreground process name and the grid size.
#pragma once

#include <QTimer>
#include <qtermwidget.h>

class TerminalView : public QTermWidget
{
    Q_OBJECT
public:
    // command empty = the user's shell (fish preferred). workDir empty = home.
    TerminalView(const QString &workDir, const QStringList &command, QWidget *parent = nullptr);

    QString currentDir() const;      // cwd of the foreground process
    QString tabTitle() const;        // "tanner — fish"
    QString fullTitle() const;       // "tanner — fish — 80×24"
    void applyProfile();
    void resetZoom();
    QSize chromeSize() const;        // pixels around the character grid (margins, scroll bar)

    static QString preferredShell();

Q_SIGNALS:
    void titleInfoChanged();

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void refresh();
    int foregroundPid() const;
    void showContextMenu(const QPoint &pos);

    QTimer m_poll;
    QTimer m_soon;
    QString m_dirName;
    QString m_process;
    QSize m_grid;
};
