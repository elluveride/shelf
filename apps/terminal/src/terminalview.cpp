#include "terminalview.h"

#include "profile.h"

#include <KActionCollection>
#include <KParts/PartLoader>
#include <KParts/ReadOnlyPart>
#include <KPluginMetaData>
#include <kde_terminal_interface.h>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMenu>
#include <QScrollBar>
#include <QStyle>
#include <QVBoxLayout>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <cmath>

namespace {
const QString kDash = QStringLiteral(" \u2014 ");   // macOS title separator: spaced em dash

QList<KActionCollection *> collections(KParts::ReadOnlyPart *part)
{
    QList<KActionCollection *> out;
    if (!part)
        return out;
    out << part->actionCollection();
    for (KXMLGUIClient *c : part->childClients())
        out << c->actionCollection();
    return out;
}
}

QString TerminalView::preferredShell()
{
    return Profile::preferredShell();
}

TerminalView::TerminalView(const QString &workDir, const QStringList &command, const QString &profile, QWidget *parent)
    : QWidget(parent)
    , m_profile(profile)
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);

    const KPluginMetaData md(QStringLiteral("kf6/parts/konsolepart"));
    auto loaded = KParts::PartLoader::instantiatePart<KParts::ReadOnlyPart>(md, this, this);
    m_part = loaded.plugin;
    m_term = m_part ? qobject_cast<TerminalInterface *>(m_part) : nullptr;
    if (!m_part || !m_term) {
        qWarning("shelf-terminal: cannot load Konsole's terminal part (install konsole): %s", qPrintable(loaded.errorText));
        return;
    }
    box->addWidget(m_part->widget());
    // The part deletes itself when the shell exits.
    connect(m_part, &QObject::destroyed, this, &TerminalView::finished);

    // Shelf's profile (Profile::konsoleProfile) by absolute path, before anything runs.
    if (QWidget *d = display())
        d->installEventFilter(this);
    m_applied = Profile::instance()->konsoleProfile(m_profile, wholeScale());
    m_term->setCurrentProfile(m_applied);
    stripPartShortcuts();
    connect(m_part, SIGNAL(overrideShortcut(QKeyEvent *, bool &)), this, SLOT(overrideShortcut(QKeyEvent *, bool &)));
    if (QWidget *d = display()) {
        setFocusProxy(d);
        // Konsole's own context menu needs a KXMLGUI factory (absent in a plain window): show Terminal's.
        connect(d, SIGNAL(configureRequest(QPoint)), this, SLOT(showContextMenu(QPoint)));
    }

    const QString dir = workDir.isEmpty() || !QFileInfo(workDir).isDir() ? QDir::homePath() : workDir;
    if (command.isEmpty()) {
        m_term->showShellInDir(dir);
    } else {
        // startProgram() can't take a directory: a tiny sh trampoline cds there, then execs the command.
        // Konsole treats arguments[0] as argv[0] (Session::run drops it), so it must be the program name.
        QStringList args{QStringLiteral("/bin/sh"), QStringLiteral("-c"), QStringLiteral("cd -- \"$1\" 2>/dev/null; shift; exec \"$@\""),
                         QStringLiteral("sh"), dir};
        if (command.size() == 1 && command.first().contains(u' '))
            args << QStringLiteral("/bin/sh") << QStringLiteral("-c") << command.first();
        else
            args << command;
        m_term->startProgram(QStringLiteral("/bin/sh"), args);
    }
    applyProfile();

    m_soon.setSingleShot(true);
    m_soon.setInterval(120);
    connect(&m_soon, &QTimer::timeout, this, &TerminalView::refresh);
    m_poll.setInterval(1000);
    connect(&m_poll, &QTimer::timeout, this, &TerminalView::refresh);
    m_poll.start();
    connect(m_part, &KParts::Part::setWindowCaption, &m_soon, qOverload<>(&QTimer::start));
    connect(m_part, SIGNAL(currentDirectoryChanged(QString)), &m_soon, SLOT(start()));

    // Like macOS' overlay scroller: no handle until there is scrollback.
    if (auto *bar = m_part->widget()->findChild<QScrollBar *>()) {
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
    refresh();
}

TerminalView::~TerminalView()
{
    if (m_part) {
        disconnect(m_part, nullptr, this, nullptr);
        delete m_part.data();
    }
}

QWidget *TerminalView::display() const
{
    if (!m_part)
        return nullptr;
    for (QWidget *w : m_part->widget()->findChildren<QWidget *>())
        if (qstrcmp(w->metaObject()->className(), "Konsole::TerminalDisplay") == 0)
            return w;
    return nullptr;
}

void TerminalView::stripPartShortcuts()
{
    // Konsole's actions carry Konsole's shortcuts (Ctrl+Shift+T, Ctrl+(, ...). Terminal's shortcuts live on the
    // window; leaving both would make Qt report them as ambiguous and do nothing.
    for (KActionCollection *c : collections(m_part))
        for (QAction *a : c->actions())
            a->setShortcuts(QList<QKeySequence>());
}

void TerminalView::overrideShortcut(QKeyEvent *event, bool &override)
{
    // Konsole hands every key to the shell; let the window's own shortcuts through (Cmd/Ctrl+Shift chords).
    const QKeySequence seq(event->keyCombination());
    for (QAction *a : window()->actions())
        if (a->isEnabled() && a->shortcuts().contains(seq)) {
            override = false;
            return;
        }
}

bool TerminalView::wholeScale() const
{
    const qreal s = devicePixelRatioF();
    return std::abs(s - std::round(s)) < 0.01;
}

bool TerminalView::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::FontChange) {
        // a profile without smooth lines turns off smooth text as well: only the lines were meant
        auto *d = static_cast<QWidget *>(o);
        if (QFont f = d->font(); f.styleStrategy() & QFont::NoAntialias) {
            f.setStyleStrategy(QFont::PreferAntialias);
            d->setFont(f);
            return true;   // that one has been told already
        }
    } else if (e->type() == QEvent::DevicePixelRatioChange && m_part && m_term && m_applied != Profile::instance()->konsoleProfile(m_profile, wholeScale())) {
        QTimer::singleShot(0, this, [this] {   // onto a display with another scale; Bigger and Smaller stay
            const qreal was = display() ? display()->font().pointSizeF() : 0;
            applyProfile();
            for (int n = 0; was > 0 && display() && n < 60 && std::abs(display()->font().pointSizeF() - was) >= 0.5; ++n)
                display()->font().pointSizeF() < was ? zoomIn() : zoomOut();
        });
    }
    return QWidget::eventFilter(o, e);
}

bool TerminalView::trigger(const char *name)
{
    for (KActionCollection *c : collections(m_part))
        if (QAction *a = c->action(QLatin1String(name))) {
            if (a->isEnabled())
                a->trigger();
            return true;
        }
    return false;
}

void TerminalView::copyClipboard() { trigger("edit_copy"); }
void TerminalView::pasteClipboard() { trigger("edit_paste"); }
void TerminalView::clear() { trigger("clear-history-and-reset"); }
void TerminalView::toggleShowSearchBar() { trigger("edit_find"); }
void TerminalView::zoomIn() { trigger("enlarge-font"); }
void TerminalView::zoomOut() { trigger("shrink-font"); }
void TerminalView::resetZoom() { trigger("reset-font-size"); }

QSize TerminalView::chromeSize() const
{
    QSize bar(Profile::kScrollBarWidth, 0);
    if (m_part)
        if (auto *sb = m_part->widget()->findChild<QScrollBar *>())
            bar = QSize(sb->sizeHint().width(), 0);
    return QSize(2 * Profile::kMargin + bar.width(), 2 * Profile::kMargin);
}

QSize TerminalView::displayDelta(int columns, int lines) const
{
    QWidget *d = display();
    if (!d || !d->isVisible())
        return {};
    // Konsole's TerminalDisplay::calcGeometry: contentsRect minus TerminalMargin on each side minus the scroll bar,
    // divided by the cell (TerminalFont: 'M' advance x line height; LineSpacing is 0 in Shelf's profile).
    const QFontMetrics fm(d->font());
    const QSize cell(qMax(1, fm.horizontalAdvance(QLatin1Char('M'))), qMax(1, fm.height()));
    int bar = 0;
    if (auto *sb = d->findChild<QScrollBar *>(); sb && !sb->isHidden())
        bar = sb->width();
    const QRect cr = d->contentsRect();
    const int needW = 2 * Profile::kMargin + bar + columns * cell.width();
    const int needH = 2 * Profile::kMargin + lines * cell.height();
    // only whole-cell differences matter: a few spare pixels don't change the grid
    const int haveW = cr.width(), haveH = cr.height();
    const int dw = (haveW - 2 * Profile::kMargin - bar) / cell.width() == columns ? 0 : needW - haveW;
    const int dh = (haveH - 2 * Profile::kMargin) / cell.height() == lines ? 0 : needH - haveH;
    return QSize(dw, dh);
}

void TerminalView::applyProfile()
{
    if (!m_part)
        return;
    Profile *p = Profile::instance();
    const TermProfile look = p->profile(m_profile);
    if (const QString path = p->konsoleProfile(m_profile, wholeScale()); path != m_applied) {   // the same again would undo Bigger/Smaller
        m_applied = path;
        m_term->setCurrentProfile(path);
    }
    stripPartShortcuts();
    // Thin overlay-style scroll bar in the label colours
    QColor handle = look.text;
    handle.setAlphaF(0.35);
    m_part->widget()->setStyleSheet(QStringLiteral(
        "QScrollBar:vertical { background: %1; width: %3px; margin: 0; border: none; }"
        "QScrollBar::handle:vertical { background: %2; border-radius: 3px; min-height: 24px; margin: 2px 2px 2px 2px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; border: none; background: none; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }"
        "QScrollBar[idle=\"true\"]::handle:vertical { background: transparent; }")
        .arg(look.background.name(), handle.name(QColor::HexArgb)).arg(Profile::kScrollBarWidth));
}

int TerminalView::shellPid() const
{
    return m_term && m_part ? m_term->terminalProcessId() : -1;
}

int TerminalView::foregroundPid() const
{
    int pid = m_term && m_part ? m_term->foregroundProcessId() : -1;
    if (pid <= 0)
        pid = shellPid();
    return pid;
}

QSize TerminalView::readGrid() const
{
    // The pty's window size is the grid Konsole laid out (it resizes the pty on every relayout).
    const int pid = shellPid();
    if (pid <= 0)
        return {};
    const QByteArray tty = QFileInfo(QStringLiteral("/proc/%1/fd/0").arg(pid)).symLinkTarget().toLocal8Bit();
    if (!tty.startsWith("/dev/pts/"))
        return {};
    const int fd = ::open(tty.constData(), O_RDONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return {};
    winsize ws{};
    const bool ok = ::ioctl(fd, TIOCGWINSZ, &ws) == 0;
    ::close(fd);
    return ok && ws.ws_col > 0 ? QSize(ws.ws_col, ws.ws_row) : QSize();
}

QString TerminalView::currentDir() const
{
    const int pid = foregroundPid();
    if (pid > 0) {
        const QString cwd = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(pid)).symLinkTarget();
        if (!cwd.isEmpty())
            return cwd;
    }
    if (m_term && m_part) {
        const QString d = m_term->currentWorkingDirectory();
        if (!d.isEmpty())
            return d;
    }
    return QDir::homePath();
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
    QSize grid = readGrid();
    if (!grid.isValid())
        grid = m_grid;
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
    QWidget::resizeEvent(e);
    m_soon.start();
}

void TerminalView::showContextMenu(const QPoint &pos)
{
    QWidget *d = display();
    QMenu menu(this);
    QAction *copy = menu.addAction(tr("Copy"), this, &TerminalView::copyClipboard);
    bool canCopy = false;
    for (KActionCollection *c : collections(m_part))
        if (QAction *a = c->action(QStringLiteral("edit_copy")))
            canCopy = a->isEnabled();
    copy->setEnabled(canCopy);
    menu.addAction(tr("Paste"), this, &TerminalView::pasteClipboard);
    menu.addSeparator();
    menu.addAction(tr("Clear to Start"), this, &TerminalView::clear);
    menu.exec((d ? d : this)->mapToGlobal(pos));
}
