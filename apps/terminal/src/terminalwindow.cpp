#include "terminalwindow.h"

#include "profile.h"
#include "settingswindow.h"
#include "shelf_tokens.h"
#include "splitview.h"
#include "tabbar.h"
#include "terminalview.h"
#include "theme.h"

#include <KWindowEffects>
#include <QAction>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QHBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>

TerminalWindow *TerminalWindow::open(const QString &workDir, const QStringList &command, const QString &profile)
{
    auto *w = new TerminalWindow(workDir, command, profile);
    w->show();   // lays the terminal out, so its real grid is known now
    const TermProfile p = Profile::instance()->profile(profile);
    w->correctGrid(p.columns, p.lines);
    return w;
}

TerminalWindow::TerminalWindow(const QString &workDir, const QStringList &command, const QString &profile)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);   // only possible before the window exists; an opaque profile fills it all the same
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

    buildMenus();
    newTab(workDir, command, profile);
    const TermProfile p = Profile::instance()->profile(profile);
    sizeToGrid(p.columns, p.lines);
    applyProfile();
}

void TerminalWindow::buildMenus()
{
    // Cmd arrives as Meta (keyd passes it through for org-shelf-terminal); Ctrl+Shift is the Linux-terminal
    // equivalent. Plain Ctrl chords always go to the shell (Ctrl+C = SIGINT, Ctrl+W = delete word, ...).
    using QKS = QKeySequence;
    m_menuBar = new QMenuBar(this);
    const auto here = [this] { return current() ? current()->currentDir() : QString(); };
    const auto look = [this] { return current() ? current()->profileName() : QString(); };

    QMenu *shell = m_menuBar->addMenu(tr("Shell"));
    shell->addAction(addShortcut(tr("New Window"), {QKS(Qt::META | Qt::Key_N), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_N)}, [] { TerminalWindow::open(); }));
    m_newWindowMenu = shell->addMenu(tr("New Window with Profile"));
    shell->addAction(addShortcut(tr("New Tab"), {QKS(Qt::META | Qt::Key_T), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_T)}, [this, here, look] { newTab(here(), {}, look()); }));
    m_newTabMenu = shell->addMenu(tr("New Tab with Profile"));
    shell->addSeparator();
    shell->addAction(addShortcut(tr("Split Pane Right"), {QKS(Qt::META | Qt::Key_D), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_D)}, [this] { splitPane(Qt::Horizontal); }));
    shell->addAction(addShortcut(tr("Split Pane Down"), {QKS(Qt::META | Qt::SHIFT | Qt::Key_D), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_E)}, [this] { splitPane(Qt::Vertical); }));
    shell->addSeparator();
    shell->addAction(addShortcut(tr("Close"), {QKS(Qt::META | Qt::Key_W), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_W)}, [this] { closePane(); }));
    shell->addAction(addShortcut(tr("Close Window"), {QKS(Qt::META | Qt::SHIFT | Qt::Key_W)}, [this] { close(); }));

    QMenu *edit = m_menuBar->addMenu(tr("Edit"));
    edit->addAction(addShortcut(tr("Copy"), {QKS(Qt::META | Qt::Key_C), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_C), QKS(Qt::CTRL | Qt::Key_Insert)},
                                [this] { if (auto *v = current()) v->copyClipboard(); }));
    edit->addAction(addShortcut(tr("Paste"), {QKS(Qt::META | Qt::Key_V), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_V), QKS(Qt::SHIFT | Qt::Key_Insert)},
                                [this] { if (auto *v = current()) v->pasteClipboard(); }));
    edit->addSeparator();
    edit->addAction(addShortcut(tr("Clear to Start"), {QKS(Qt::META | Qt::Key_K), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_K)}, [this] { if (auto *v = current()) v->clear(); }));
    edit->addAction(addShortcut(tr("Find\u2026"), {QKS(Qt::META | Qt::Key_F), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_F)}, [this] { if (auto *v = current()) v->toggleShowSearchBar(); }));

    edit->addSeparator();
    edit->addAction(addShortcut(tr("Emoji && Symbols"), {QKS(Qt::META | Qt::CTRL | Qt::Key_Space)}, [] {   // the shell's; its global shortcut comes first
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.shelf.Shell"), QStringLiteral("/Emoji"),
                                                                              QStringLiteral("org.shelf.Emoji"), QStringLiteral("Show")));
    }));

    QMenu *view = m_menuBar->addMenu(tr("View"));
    m_profileMenu = view->addMenu(tr("Profile"));
    view->addSeparator();
    view->addAction(addShortcut(tr("Default Font Size"), {QKS(Qt::META | Qt::Key_0), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_ParenRight)}, [this] { if (auto *v = current()) v->resetZoom(); }));
    view->addAction(addShortcut(tr("Bigger"), {QKS(Qt::META | Qt::Key_Equal), QKS(Qt::META | Qt::Key_Plus), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus)}, [this] { if (auto *v = current()) v->zoomIn(); }));
    view->addAction(addShortcut(tr("Smaller"), {QKS(Qt::META | Qt::Key_Minus), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Underscore)}, [this] { if (auto *v = current()) v->zoomOut(); }));

    QMenu *window = m_menuBar->addMenu(tr("Window"));
    window->addAction(addShortcut(tr("Minimize"), {}, [this] { showMinimized(); }));
    window->addAction(addShortcut(tr("Zoom"), {}, [this] { isMaximized() ? showNormal() : showMaximized(); }));
    window->addSeparator();
    window->addAction(addShortcut(tr("Show Previous Tab"), {QKS(Qt::META | Qt::SHIFT | Qt::Key_BraceLeft), QKS(Qt::META | Qt::SHIFT | Qt::Key_BracketLeft),
                                                            QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Backtab), QKS(Qt::CTRL | Qt::Key_PageUp)},
                                  [this] { if (tabCount() > 1) m_tabBar->setCurrentIndex((currentIndex() + tabCount() - 1) % tabCount()); }));
    window->addAction(addShortcut(tr("Show Next Tab"), {QKS(Qt::META | Qt::SHIFT | Qt::Key_BraceRight), QKS(Qt::META | Qt::SHIFT | Qt::Key_BracketRight),
                                                        QKS(Qt::CTRL | Qt::Key_Tab), QKS(Qt::CTRL | Qt::Key_PageDown)},
                                  [this] { if (tabCount() > 1) m_tabBar->setCurrentIndex((currentIndex() + 1) % tabCount()); }));
    window->addSeparator();
    window->addAction(addShortcut(tr("Select Previous Pane"), {QKS(Qt::META | Qt::Key_BracketLeft), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Left)}, [this] { if (auto *t = currentTab()) t->step(-1); }));
    window->addAction(addShortcut(tr("Select Next Pane"), {QKS(Qt::META | Qt::Key_BracketRight), QKS(Qt::CTRL | Qt::SHIFT | Qt::Key_Right)}, [this] { if (auto *t = currentTab()) t->step(1); }));

    addShortcut(tr("Settings\u2026"), {QKS(Qt::META | Qt::Key_Comma)}, [this] { SettingsWindow::open(this); });   // Shelf's app menu presses it
    for (int n = 1; n <= 9; ++n)
        addShortcut(tr("Select Tab %1").arg(n), {QKS(Qt::META | Qt::Key(Qt::Key_0 + n))},
                    [this, n] { if (n <= tabCount()) m_tabBar->setCurrentIndex(n == 9 ? tabCount() - 1 : n - 1); });
    fillProfileMenus();
    // Shelf's menu bar shows it (AppMenu); without a global menu it would sit inside the window
    if (!m_menuBar->isNativeMenuBar())
        m_menuBar->hide();
}

void TerminalWindow::fillProfileMenus()
{
    for (QMenu *m : {m_newWindowMenu, m_newTabMenu, m_profileMenu})
        m->clear();
    const QString now = Profile::instance()->profile(current() ? current()->profileName() : QString()).name;
    for (const TermProfile &p : Profile::instance()->profiles()) {
        const QString name = p.name;
        const QString text = QString(name).replace(u'&', QStringLiteral("&&"));
        connect(m_newWindowMenu->addAction(text), &QAction::triggered, this, [name] { TerminalWindow::open({}, {}, name); });
        connect(m_newTabMenu->addAction(text), &QAction::triggered, this, [this, name] { newTab(current() ? current()->currentDir() : QString(), {}, name); });
        QAction *a = m_profileMenu->addAction(text);
        a->setCheckable(true);
        a->setChecked(name == now);
        connect(a, &QAction::triggered, this, [this, name] {
            if (TerminalView *v = current())
                v->setProfile(name);
            applyProfile();
        }, Qt::QueuedConnection);   // this menu is filled anew
    }
}

template<typename F>
QAction *TerminalWindow::addShortcut(const QString &name, const QList<QKeySequence> &keys, F &&slot)
{
    auto *a = new QAction(name, this);
    a->setShortcuts(keys);
    a->setShortcutContext(Qt::WindowShortcut);
    connect(a, &QAction::triggered, this, std::forward<F>(slot));
    addAction(a);
    return a;
}

int TerminalWindow::tabCount() const { return m_tabBar->count(); }
int TerminalWindow::currentIndex() const { return m_tabBar->currentIndex(); }

SplitView *TerminalWindow::tabAt(int index) const
{
    return index < 0 || index >= m_tabBar->count() ? nullptr : qobject_cast<SplitView *>(m_tabBar->tabData(index).value<QObject *>());
}

TerminalView *TerminalWindow::current() const
{
    SplitView *t = currentTab();
    return t ? t->current() : nullptr;
}

TerminalView *TerminalWindow::makeView(const QString &workDir, const QStringList &command, const QString &profile)
{
    auto *view = new TerminalView(workDir, command, profile);
    connect(view, &TerminalView::titleInfoChanged, this, &TerminalWindow::updateTitles);
    connect(view, &TerminalView::finished, this, [this, view = QPointer<TerminalView>(view)] { if (view) ended(view); }, Qt::QueuedConnection);
    return view;
}

TerminalView *TerminalWindow::newTab(const QString &workDir, const QStringList &command, const QString &profile)
{
    TerminalView *view = makeView(workDir, command, profile);
    auto *tab = new SplitView(view, m_stack);
    connect(tab, &SplitView::currentChanged, this, [this] {
        updateTitles();
        applyProfile();
    });
    m_stack->addWidget(tab);
    const int index = m_tabBar->addTab(QString());
    m_tabBar->setTabData(index, QVariant::fromValue<QObject *>(tab));
    m_tabBar->addCloseButton(index);
    m_tabBar->setCurrentIndex(index);
    selectTab(index);
    updateTabRow();
    updateTitles();
    return view;
}

TerminalView *TerminalWindow::splitPane(Qt::Orientation direction)
{
    SplitView *tab = currentTab();
    if (!tab || !current())
        return nullptr;
    // the new one starts where this one is, and looks like it. No fastfetch greeting: half a window is too narrow for it
    TerminalView *view = makeView(current()->currentDir(), {QStringLiteral("/usr/bin/env"), QStringLiteral("SHELF_NO_FASTFETCH=1"), Profile::preferredShell(), QStringLiteral("-l")},
                                  current()->profileName());
    tab->split(view, direction);
    updateTitles();
    return view;
}

void TerminalWindow::closePane()
{
    if (TerminalView *v = current())
        ended(v);
}

void TerminalWindow::ended(TerminalView *view)
{
    for (int i = 0; i < m_tabBar->count(); ++i) {
        SplitView *tab = tabAt(i);
        const QList<TerminalView *> all = tab->views();
        if (!all.contains(view))
            continue;
        if (all.size() == 1) {
            closeTab(i);
            return;
        }
        tab->take(view);
        view->deleteLater();
        updateTitles();
        return;
    }
}

void TerminalWindow::closeTab(int index)
{
    SplitView *tab = tabAt(index);
    if (!tab)
        return;
    if (m_tabBar->count() == 1) {
        close();
        return;
    }
    m_tabBar->removeTab(index);
    m_stack->removeWidget(tab);
    tab->deleteLater();
    selectTab(m_tabBar->currentIndex());
    updateTabRow();
    updateTitles();
}

void TerminalWindow::selectTab(int index)
{
    if (SplitView *t = tabAt(index)) {
        m_stack->setCurrentWidget(t);
        if (t->current())
            t->current()->setFocus();
        applyProfile();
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
        if (SplitView *t = tabAt(i); t && t->current())
            m_tabBar->setTabText(i, t->current()->tabTitle());
    if (TerminalView *v = current())
        setWindowTitle(v->fullTitle());
}

void TerminalWindow::applyProfile()
{
    Profile *p = Profile::instance();
    const TermProfile look = p->profile(current() ? current()->profileName() : QString());
    QPalette pal = palette();
    QColor back = look.background;
    back.setAlphaF(look.opacity / 100.0);
    pal.setColor(QPalette::Window, back);
    pal.setColor(QPalette::WindowText, look.text);
    pal.setColor(QPalette::Base, look.background);
    pal.setColor(QPalette::Text, look.text);
    setPalette(pal);
    QPalette plusPal = pal;
    plusPal.setColor(QPalette::Window, p->inactiveTab());
    m_plus->setPalette(plusPal);
    m_tabBar->applyProfile();
    for (int i = 0; i < m_tabBar->count(); ++i)
        if (SplitView *t = tabAt(i))
            for (TerminalView *v : t->views())
                v->applyProfile();
    winId();   // makes the QWindow
    updateBlur();
    shelfui::setDarkTheme(p->dark());
    fillProfileMenus();
    update();
}

// All but the window's rounded corners at the bottom: KWin's blur is a rectangle otherwise.
void TerminalWindow::updateBlur()
{
    const TermProfile look = Profile::instance()->profile(current() ? current()->profileName() : QString());
    const int r = isMaximized() || isFullScreen() ? 0 : qRound(shelf::tokens::windowRadius);
    QRegion region(0, 0, width(), height() - r);
    for (int y = 0; y < r; ++y) {
        const int in = qCeil(r - std::sqrt(r * r - (y + 0.5) * (y + 0.5)));
        region += QRect(in, height() - r + y, width() - 2 * in, 1);
    }
    KWindowEffects::enableBlurBehind(windowHandle(), look.opacity < 100 && look.blur, region);
}

void TerminalWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (windowHandle())
        updateBlur();
}

void TerminalWindow::sizeToGrid(int columns, int lines)
{
    TerminalView *v = current();
    if (!v)
        return;
    // Estimate from Konsole's cell size (the view's sizeHint() is not reliable before it is shown), then
    // correct once the terminal has laid itself out and reports its real grid.
    const QSize cell = Profile::cellSize(Profile::terminalFont(Profile::instance()->profile(v->profileName())));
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
