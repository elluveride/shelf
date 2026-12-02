#include "terminalview.h"

#include "profile.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QScrollBar>
#include <QStyle>

#include <pwd.h>
#include <unistd.h>

namespace {
const QString kDash = QStringLiteral(" \u2014 ");   // macOS title separator: spaced em dash
constexpr int kMargin = 4;          // inset of the text grid
constexpr int kScrollBarWidth = 10;
}

QString TerminalView::preferredShell()
{
    // The owner wants fish; otherwise the login shell from $SHELL, then passwd, then sh.
    const QString fish = QStringLiteral("/usr/bin/fish");
    if (QFileInfo(fish).isExecutable())
        return fish;
    const QString env = qEnvironmentVariable("SHELL");
    if (!env.isEmpty() && QFileInfo(env).isExecutable())
        return env;
    if (const passwd *pw = getpwuid(getuid()); pw && pw->pw_shell && *pw->pw_shell)
        return QString::fromLocal8Bit(pw->pw_shell);
    return QStringLiteral("/bin/sh");
}

TerminalView::TerminalView(const QString &workDir, const QStringList &command, QWidget *parent)
    : QTermWidget(0, parent)
{
    QString program;
    QStringList args;
    if (command.isEmpty()) {
        program = preferredShell();
        args = {QStringLiteral("-l")};   // interactive login shell, like Terminal.app; fish reads its own config
    } else if (command.size() == 1 && command.first().contains(u' ')) {
        program = QStringLiteral("/bin/sh");
        args = {QStringLiteral("-c"), command.first()};
    } else {
        program = command.first();
        args = command.mid(1);
    }
    setShellProgram(program);
    setArgs(args);
    // Added on top of the inherited environment.
    setEnvironment({QStringLiteral("TERM=xterm-256color"), QStringLiteral("COLORTERM=truecolor"),
                    QStringLiteral("TERM_PROGRAM=Shelf_Terminal"), QStringLiteral("TERM_PROGRAM_VERSION=" SHELF_VERSION),
                    QStringLiteral("SHELF_TERMINAL=1")});
    setWorkingDirectory(workDir.isEmpty() || !QFileInfo(workDir).isDir() ? QDir::homePath() : workDir);

    setKeyBindings(QStringLiteral("default"));
    setKeyboardCursorShape(KeyboardCursorShape::BlockCursor);
    setBlinkingCursor(false);
    setHistorySize(10000);
    setScrollBarPosition(QTermWidget::ScrollBarRight);
    setMargin(kMargin);
    setBoldIntense(true);
    setTerminalSizeHint(false);   // the size lives in the title bar, as on macOS
    setFlowControlEnabled(false);
    setMotionAfterPasting(2);     // scroll to the end
    setConfirmMultilinePaste(false);   // Terminal.app pastes without asking
    setAutoClose(true);
    setFocusPolicy(Qt::StrongFocus);
    applyProfile();

    m_soon.setSingleShot(true);
    m_soon.setInterval(120);
    connect(&m_soon, &QTimer::timeout, this, &TerminalView::refresh);
    m_poll.setInterval(1000);
    connect(&m_poll, &QTimer::timeout, this, &TerminalView::refresh);
    m_poll.start();
    connect(this, &QTermWidget::titleChanged, &m_soon, qOverload<>(&QTimer::start));
    connect(this, &QTermWidget::receivedData, &m_soon, [this] { if (!m_soon.isActive()) m_soon.start(); });
    connect(this, &QTermWidget::termKeyPressed, &m_soon, [this] { if (!m_soon.isActive()) m_soon.start(); });

    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, &TerminalView::showContextMenu);
    connect(this, &QTermWidget::urlActivated, this, [](const QUrl &url, bool) {
        QProcess::startDetached(QStringLiteral("xdg-open"), {url.toString()});
    });

    // Like macOS' overlay scroller: no handle until there is scrollback.
    if (auto *bar = findChild<QScrollBar *>()) {
        auto idle = [bar] {
            const bool was = bar->property("idle").toBool();
            const bool now = bar->maximum() <= bar->minimum();
            if (was != now || !bar->property("idle").isValid()) {
                bar->setProperty("idle", now);
                bar->style()->unpolish(bar);
                bar->style()->polish(bar);
                bar->update();
            }
        };
        connect(bar, &QScrollBar::rangeChanged, bar, idle);
        idle();
    }

    startShellProgram();
    refresh();
}

QSize TerminalView::chromeSize() const
{
    return QSize(2 * kMargin + kScrollBarWidth + 1, 2 * kMargin + 1);
}

void TerminalView::applyProfile()
{
    Profile *p = Profile::instance();
    setColorScheme(p->colorScheme());
    if (!property("zoomed").toBool())
        setTerminalFont(p->terminalFont());
    // Thin overlay-style scroll bar in the label colours
    QColor handle = p->label();
    handle.setAlphaF(0.35);
    setStyleSheet(QStringLiteral(
        "QScrollBar:vertical { background: %1; width: %3px; margin: 0; border: none; }"
        "QScrollBar::handle:vertical { background: %2; border-radius: 3px; min-height: 24px; margin: 2px 2px 2px 2px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; border: none; background: none; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }"
        "QScrollBar[idle=\"true\"]::handle:vertical { background: transparent; }")
        .arg(p->background().name(), handle.name(QColor::HexArgb)).arg(kScrollBarWidth));
}

void TerminalView::resetZoom()
{
    setProperty("zoomed", false);
    setTerminalFont(Profile::instance()->terminalFont());
}

int TerminalView::foregroundPid() const
{
    auto *self = const_cast<TerminalView *>(this);
    int pid = self->getForegroundProcessId();
    if (pid <= 0)
        pid = self->getShellPID();
    return pid;
}

QString TerminalView::currentDir() const
{
    const int pid = foregroundPid();
    if (pid > 0) {
        const QString cwd = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(pid)).symLinkTarget();
        if (!cwd.isEmpty())
            return cwd;
    }
    return const_cast<TerminalView *>(this)->workingDirectory();
}

void TerminalView::refresh()
{
    QString proc;
    const int pid = foregroundPid();
    if (pid > 0) {
        QFile comm(QStringLiteral("/proc/%1/comm").arg(pid));
        if (comm.open(QIODevice::ReadOnly))
            proc = QString::fromLocal8Bit(comm.readAll()).trimmed();
    }
    if (proc.isEmpty())
        proc = QFileInfo(TerminalView::preferredShell()).fileName();
    const QString dir = currentDir();
    QString dirName = QFileInfo(dir).fileName();
    if (dirName.isEmpty())
        dirName = QStringLiteral("/");
    const QSize grid(screenColumnsCount(), screenLinesCount());
    if (proc == m_process && dirName == m_dirName && grid == m_grid)
        return;
    m_process = proc;
    m_dirName = dirName;
    m_grid = grid;
    Q_EMIT titleInfoChanged();
}

QString TerminalView::tabTitle() const
{
    return m_dirName + kDash + m_process;
}

QString TerminalView::fullTitle() const
{
    return tabTitle() + kDash + QStringLiteral("%1\u00D7%2").arg(m_grid.width()).arg(m_grid.height());
}

void TerminalView::resizeEvent(QResizeEvent *e)
{
    QTermWidget::resizeEvent(e);
    m_soon.start();
}

void TerminalView::showContextMenu(const QPoint &pos)
{
    QMenu menu(this);
    const QList<QAction *> links = filterActions(pos);
    for (QAction *a : links)
        menu.addAction(a);
    if (!links.isEmpty())
        menu.addSeparator();
    QAction *copy = menu.addAction(tr("Copy"), this, &QTermWidget::copyClipboard);
    copy->setEnabled(!selectedText().isEmpty());
    menu.addAction(tr("Paste"), this, &QTermWidget::pasteClipboard);
    menu.addSeparator();
    menu.addAction(tr("Clear to Start"), this, &QTermWidget::clear);
    menu.exec(mapToGlobal(pos));
}
