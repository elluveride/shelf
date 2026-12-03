#include "terminalwindow.h"

#include "profile.h"
#include "tabbar.h"
#include "terminalview.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
constexpr int kColumns = 80;   // Basic profile window size
constexpr int kLines = 24;
}

TerminalWindow *TerminalWindow::open(const QString &workDir, const QStringList &command)
{
    auto *w = new TerminalWindow(workDir, command);
    w->show();   // lays the terminal out, so its real grid is known now
    w->correctGrid(kColumns, kLines);
    return w;
}

TerminalWindow::TerminalWindow(const QString &workDir, const QStringList &command)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAutoFillBackground(true);

    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);

    m_tabRow = new QWidget(this);
    auto *row = new QHBoxLayout(m_tabRow);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    m_tabBar = new TabBar(m_tabRow);
    m_plus = new GlyphButton(GlyphButton::Plus, m_tabRow);
    m_plus->setFixedWidth(m_tabBar->height());
    m_plus->setFixedHeight(m_tabBar->height());
    m_plus->setAutoFillBackground(true);
    row->addWidget(m_tabBar, 1);
    row->addWidget(m_plus);
    m_tabRow->hide();
    col->addWidget(m_tabRow);

    m_stack = new QStackedWidget(this);
    col->addWidget(m_stack, 1);

    connect(m_tabBar, &QTabBar::currentChanged, this, &TerminalWindow::selectTab);
    connect(m_tabBar, &TabBar::closeClicked, this, &TerminalWindow::closeTab);
    connect(m_plus, &QAbstractButton::clicked, this, [this] { newTab(current() ? current()->currentDir() : QString()); });
    connect(Profile::instance(), &Profile::changed, this, &TerminalWindow::applyProfile);

    // Cmd arrives as Meta (keyd passes it through for org-shelf-terminal); Ctrl+Shift is the Linux-terminal
    // equivalent. Plain Ctrl chords always go to the shell (Ctrl+C = SIGINT, Ctrl+W = delete word, ...).
    using QKS = QKeySequence;
    addShortcut(tr("New Window"), {QKS(Qt::META | Qt::Key_N), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_N)}, [] { TerminalWindow::open(); });
    addShortcut(tr("New Tab"), {QKS(Qt::META | Qt::Key_T), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_T)},
                [this] { newTab(current() ? current()->currentDir() : QString()); });
    addShortcut(tr("Close Tab"), {QKS(Qt::META | Qt::Key_W), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_W)},
                [this] { closeTab(m_tabBar->currentIndex()); });
    addShortcut(tr("Copy"), {QKS(Qt::META | Qt::Key_C), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_C), QKS(Qt::CTRL | Qt::Key_Insert)},
                [this] { if (auto *v = current()) v->copyClipboard(); });
    addShortcut(tr("Paste"), {QKS(Qt::META | Qt::Key_V), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_V), QKS(Qt::SHIFT | Qt::Key_Insert)},
                [this] { if (auto *v = current()) v->pasteClipboard(); });
    addShortcut(tr("Clear to Start"), {QKS(Qt::META | Qt::Key_K), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_K)},
                [this] { if (auto *v = current()) v->clear(); });
    addShortcut(tr("Find"), {QKS(Qt::META | Qt::Key_F), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_F)},
                [this] { if (auto *v = current()) v->toggleShowSearchBar(); });
    addShortcut(tr("Bigger"), {QKS(Qt::META | Qt::Key_Equal), QKS(Qt::META | Qt::Key_Plus), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus)},
                [this] { if (auto *v = current()) v->zoomIn(); });
    addShortcut(tr("Smaller"), {QKS(Qt::META | Qt::Key_Minus), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Underscore)},
                [this] { if (auto *v = current()) v->zoomOut(); });
    addShortcut(tr("Default Font Size"), {QKS(Qt::META | Qt::Key_0), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_ParenRight)},
                [this] { if (auto *v = current()) v->resetZoom(); });
    addShortcut(tr("Show Next Tab"), {QKS(Qt::META | Qt::SHIFT | Qt::Key_BraceRight), QKS(Qt::META | Qt::SHIFT | Qt::Key_BracketRight),
                                       QKS(Qt::CTRL | Qt::Key_Tab), QKS(Qt::CTRL | Qt::Key_PageDown)},
                [this] { if (m_tabBar->count() > 1) m_tabBar->setCurrentIndex((m_tabBar->currentIndex() + 1) % m_tabBar->count()); });
    addShortcut(tr("Show Previous Tab"), {QKS(Qt::META | Qt::SHIFT | Qt::Key_BraceLeft), QKS(Qt::META | Qt::SHIFT | Qt::Key_BracketLeft),
                                           QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Backtab), QKS(Qt::CTRL | Qt::Key_PageUp)},
                [this] { if (m_tabBar->count() > 1) m_tabBar->setCurrentIndex((m_tabBar->currentIndex() + m_tabBar->count() - 1) % m_tabBar->count()); });
    for (int n = 1; n <= 9; ++n)
        addShortcut(tr("Select Tab %1").arg(n), {QKS(Qt::META | Qt::Key(Qt::Key_0 + n))},
                    [this, n] { if (n <= m_tabBar->count()) m_tabBar->setCurrentIndex(n == 9 ? m_tabBar->count() - 1 : n - 1); });

    applyProfile();
    newTab(workDir, command);
    sizeToGrid(kColumns, kLines);
}

template<typename F>
void TerminalWindow::addShortcut(const QString &name, const QList<QKeySequence> &keys, F &&slot)
{
    auto *a = new QAction(name, this);
    a->setShortcuts(keys);
    a->setShortcutContext(Qt::WindowShortcut);
    connect(a, &QAction::triggered, this, std::forward<F>(slot));
    addAction(a);
}

TerminalView *TerminalWindow::viewAt(int index) const
{
    return index < 0 || index >= m_tabBar->count() ? nullptr : qobject_cast<TerminalView *>(m_tabBar->tabData(index).value<QObject *>());
}

int TerminalWindow::indexOf(TerminalView *view) const
{
    for (int i = 0; i < m_tabBar->count(); ++i)
        if (viewAt(i) == view)
            return i;
    return -1;
}

TerminalView *TerminalWindow::current() const
{
    return viewAt(m_tabBar->currentIndex());
}

TerminalView *TerminalWindow::newTab(const QString &workDir, const QStringList &command)
{
    auto *view = new TerminalView(workDir, command, m_stack);
    m_stack->addWidget(view);
    const int index = m_tabBar->addTab(QString());
    m_tabBar->setTabData(index, QVariant::fromValue<QObject *>(view));
    m_tabBar->addCloseButton(index);
    connect(view, &TerminalView::titleInfoChanged, this, &TerminalWindow::updateTitles);
    connect(view, &TerminalView::finished, this, [this, view] { closeTab(indexOf(view)); }, Qt::QueuedConnection);
    m_tabBar->setCurrentIndex(index);
    selectTab(index);
    updateTabRow();
    updateTitles();
    return view;
}

void TerminalWindow::closeTab(int index)
{
    TerminalView *view = viewAt(index);
    if (!view)
        return;
    if (m_tabBar->count() == 1) {
        close();
        return;
    }
    m_tabBar->removeTab(index);
    m_stack->removeWidget(view);
    view->deleteLater();
    selectTab(m_tabBar->currentIndex());
    updateTabRow();
    updateTitles();
}

void TerminalWindow::selectTab(int index)
{
    if (TerminalView *v = viewAt(index)) {
        m_stack->setCurrentWidget(v);
        v->setFocus();
    }
    updateTitles();
}

void TerminalWindow::updateTabRow()
{
    m_tabRow->setVisible(m_tabBar->count() > 1);
}

void TerminalWindow::updateTitles()
{
    for (int i = 0; i < m_tabBar->count(); ++i)
        if (TerminalView *v = viewAt(i))
            m_tabBar->setTabText(i, v->tabTitle());
    if (TerminalView *v = current())
        setWindowTitle(v->fullTitle());
}

void TerminalWindow::applyProfile()
{
    Profile *p = Profile::instance();
    QPalette pal = palette();
    pal.setColor(QPalette::Window, p->background());
    pal.setColor(QPalette::WindowText, p->label());
    pal.setColor(QPalette::Base, p->background());
    pal.setColor(QPalette::Text, p->label());
    setPalette(pal);
    QPalette plusPal = pal;
    plusPal.setColor(QPalette::Window, p->inactiveTab());
    m_plus->setPalette(plusPal);
    m_tabBar->applyProfile();
    for (int i = 0; i < m_tabBar->count(); ++i)
        if (TerminalView *v = viewAt(i))
            v->applyProfile();
    update();
}

void TerminalWindow::sizeToGrid(int columns, int lines)
{
    TerminalView *v = current();
    if (!v)
        return;
    // Estimate from Konsole's cell size (the view's sizeHint() is not reliable before it is shown), then
    // correct once the terminal has laid itself out and reports its real grid.
    const QSize cell = Profile::cellSize(Profile::instance()->terminalFont());
    const QSize chrome = v->chromeSize();
    const int tabs = m_tabRow->isVisibleTo(this) ? m_tabRow->sizeHint().height() : 0;
    resize(columns * cell.width() + chrome.width(), lines * cell.height() + chrome.height() + tabs);
    // Resize in whole cells where the windowing system honours increments (X11; Wayland has no such hint).
    setSizeIncrement(cell);
    setBaseSize(chrome.width(), chrome.height() + tabs);
}

void TerminalWindow::correctGrid(int columns, int lines)
{
    TerminalView *v = current();
    if (!v)
        return;
    // Once the view is laid out, compare Konsole's display with the size its grid needs (same formula as
    // TerminalDisplay::calcGeometry) and fix the window by the difference. Deterministic and idempotent, unlike
    // reading the pty size, which still holds Konsole's provisional pre-layout grid for a while.
    auto fix = [this, columns, lines] {
        if (TerminalView *v = current()) {
            const QSize d = v->displayDelta(columns, lines);
            if (!d.isNull())
                resize(size() + d);
        }
    };
    QTimer::singleShot(0, this, fix);
    QTimer::singleShot(300, this, fix);
}
