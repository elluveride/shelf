#include "mainwindow.h"

#include "chrome.h"
#include "cpuwindows.h"
#include "dialogs.h"
#include "format.h"
#include "ontop.h"
#include "processcontrol.h"
#include "samplewindow.h"
#include "summarypanel.h"
#include "tableview.h"
#include "theme.h"
#include "widgetmenu.h"
#include "windowshadow.h"

#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace am {

namespace {
constexpr int kTabs = 5;
constexpr int kResizeMargin = 5;   // px inside the window edge that start a resize
const char *const kTabIds[kTabs] = {"cpu", "memory", "energy", "disk", "network"};
const QStringList kMonitorTitles{QStringLiteral("CPU Usage"), QStringLiteral("CPU History"), QStringLiteral("GPU History")};

int idx(MainWindow::Tab t) { return int(t); }

struct ShowEntry { ProcessFilter::Show show; const char *id, *text; };
// View menu, in macOS's order. Missing: Applications in last 12 hours and Processes, by GPU - nothing on Linux keeps such a record
const ShowEntry kShow[] = {
    {ProcessFilter::Show::All, "all", "All Processes"},
    {ProcessFilter::Show::Tree, "tree", "All Processes, Hierarchically"},
    {ProcessFilter::Show::Mine, "mine", "My Processes"},
    {ProcessFilter::Show::System, "system", "System Processes"},
    {ProcessFilter::Show::OtherUsers, "others", "Other Users\u2019 Processes"},
    {ProcessFilter::Show::Active, "active", "Active Processes"},
    {ProcessFilter::Show::Inactive, "inactive", "Inactive Processes"},
    {ProcessFilter::Show::Gpu, "gpu", "GPU Processes"},
    {ProcessFilter::Show::Windowed, "windowed", "Windowed Processes"},
    {ProcessFilter::Show::Selected, "selected", "Selected Processes"},
};
const ShowEntry &entryOf(ProcessFilter::Show show) { return *std::ranges::find(kShow, show, &ShowEntry::show); }

double widthOf(ProcessModel::Column c)
{
    using C = ProcessModel::Column;
    switch (c) {
    case C::Name: return m::columnName;
    case C::Cpu:
    case C::GpuPercent: return m::columnPercent;
    case C::CpuTime: return m::columnTime;
    case C::GpuTime: return m::columnGpuTime;
    case C::Threads: return m::columnThreads;
    case C::Kind: return m::columnKind;
    case C::Pid: return m::columnPid;
    case C::User: return m::columnUser;
    default: return m::columnBytes;
    }
}
} // namespace

MainWindow::MainWindow(Sampler *sampler, QWidget *parent)
    : QWidget(parent)
    , m_sampler(sampler)
    , m_settings(std::make_unique<QSettings>(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/activity-monitor.conf"), QSettings::IniFormat))
    , m_interfaceModel(new InterfaceModel(this))
    , m_dockIcon(new DockIcon(sampler, this))
{
    setWindowTitle(QStringLiteral("Activity Monitor"));
    setWindowFlag(Qt::FramelessWindowHint);   // the toolbar sits in the title band (unified toolbar)
    setAttribute(Qt::WA_TranslucentBackground);   // rounded corners
    setMinimumSize(qRound(m::minWidth), qRound(m::windowHeight * 0.5));
    // the reference window is 960 x 770 pt; leave room for the Dock on smaller screens
    const QRect screenRect = screen() ? screen()->availableGeometry() : QRect(0, 0, 1440, 900);
    resize(std::min(qRound(m::windowWidth), screenRect.width()), std::min(qRound(m::windowHeight), screenRect.height() * 9 / 10));

    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);
    col->addWidget(buildToolbar());

    m_pages = new QStackedWidget(this);
    m_panels = new QStackedWidget(this);
    using C = ProcessModel::Column;
    const auto processes = [this](Tab tab, const QList<C> &first, C sort, Qt::SortOrder order) {
        const QList<C> all = ProcessModel::all(first);
        QStringList ids;
        QList<double> widths;
        for (const C c : all) {
            ids << ProcessModel::id(c);
            widths << widthOf(c);
        }
        auto *model = new ProcessModel(all, this);
        m_tables[idx(tab)].model = model;
        addTable(tab, model, ids, int(first.size()), widths, int(all.indexOf(sort)), order);
    };
    processes(Tab::Cpu, ProcessModel::cpuColumns(), C::Cpu, Qt::DescendingOrder);
    processes(Tab::Memory, ProcessModel::memoryColumns(), C::Memory, Qt::DescendingOrder);
    processes(Tab::Energy, ProcessModel::energyColumns(), C::Name, Qt::AscendingOrder);   // there is no number to sort by
    processes(Tab::Disk, ProcessModel::diskColumns(), C::BytesWritten, Qt::DescendingOrder);
    addTable(Tab::Network, m_interfaceModel, {QStringLiteral("name"), QStringLiteral("sent"), QStringLiteral("received"), QStringLiteral("packetsOut"), QStringLiteral("packetsIn")}, 5,
             {m::columnName, m::columnBytes, m::columnBytes, m::columnBytes, m::columnBytes}, int(InterfaceModel::Column::ReceivedBytes), Qt::DescendingOrder);
    m_tables[idx(Tab::Energy)].filter->setAppsOnly(true);
    m_tables[idx(Tab::Energy)].model->setBlockers(&m_blockers);
    m_tables[idx(Tab::Network)].view->setAccessibleName(QStringLiteral("Network interfaces"));
    for (int i = 0; i < kTabs; ++i) {
        auto *panel = new SummaryPanel(this);
        m_summary << panel;
        m_panels->addWidget(panel);
    }
    m_panels->setFixedHeight(m_summary.first()->sizeHint().height());
    col->addWidget(m_pages, 1);
    col->addWidget(m_panels);

    m_diskData = m_settings->value(QStringLiteral("View/diskGraph")) == QStringLiteral("data");
    m_netData = m_settings->value(QStringLiteral("View/networkGraph")) == QStringLiteral("data");
    connect(summary(Tab::Disk), &SummaryPanel::chosen, this, [this](int, int i) {
        m_diskData = i == 1;
        refreshSummaries();
        saveLater();
    });
    connect(summary(Tab::Network), &SummaryPanel::chosen, this, [this](int, int i) {
        m_netData = i == 1;
        refreshSummaries();
        saveLater();
    });

    buildMenus();
    connect(m_tabs, &SegmentedControl::currentChanged, this, [this](int i) {
        m_pages->setCurrentIndex(i);
        m_panels->setCurrentIndex(i);
        if (!m_tabs->hasFocus())   // not while the arrow keys go through the tabs
            current().view->setFocus();
        refreshTable();
        fillColumns(m_columnsMenu);
        updateActions();
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        for (const Table &t : m_tables)
            t.filter->setSearch(text);
    });
    connect(m_sampler, &Sampler::updated, this, &MainWindow::refresh);
    connect(&m_blockers, &SleepBlockers::changed, this, &MainWindow::refreshTable);
    connect(Theme::instance(), &Theme::changed, this, &MainWindow::applyTheme);
    m_saveSoon.setSingleShot(true);
    m_saveSoon.setInterval(1000);
    connect(&m_saveSoon, &QTimer::timeout, this, &MainWindow::save);

    qApp->installEventFilter(this);   // window move / resize from any non-interactive spot
    for (int i = 0; i < kTabs; ++i)
        restoreTable(Tab(i));
    applyTheme();
    m_tabs->setCurrentIndex(idx(Tab::Cpu));   // opens on CPU, as Activity Monitor does
    m_pages->setCurrentIndex(idx(Tab::Cpu));
    m_panels->setCurrentIndex(idx(Tab::Cpu));

    Show show = Show::Mine;   // macOS's default
    for (const ShowEntry &e : kShow)
        if (m_settings->value(QStringLiteral("View/show")).toString() == QLatin1StringView(e.id) && e.show != Show::Selected)
            show = e.show;
    setShow(show);
    const int seconds = m_settings->value(QStringLiteral("View/updateSeconds"), 5).toInt();
    setUpdateInterval(seconds == 1 || seconds == 2 ? seconds : 5);
    setDockIcon(DockIcon::Mode(std::clamp(m_settings->value(QStringLiteral("View/dockIcon"), 0).toInt(), 0, int(DockIcon::Disk))));
    fillColumns(m_columnsMenu);
    refresh();
    current().view->setFocus();
    m_built = true;
}

MainWindow::~MainWindow() = default;

// ---------------------------------------------------------------- construction
QWidget *MainWindow::buildToolbar()
{
    m_toolbar = new QWidget(this);
    m_toolbar->setFixedHeight(int(shelf::tokens::titleBandToolbar));
    m_lights = new TrafficLights(m_toolbar);

    m_title = new QLabel(QStringLiteral("Activity Monitor"), m_toolbar);
    m_subtitle = new QLabel(m_toolbar);
    for (QLabel *l : {m_title, m_subtitle})
        l->setAttribute(Qt::WA_TransparentForMouseEvents);

    m_actions = new CapsuleGroup(m_toolbar);
    auto *actionsRow = new QHBoxLayout(m_actions);
    actionsRow->setContentsMargins(0, 0, 0, 0);
    actionsRow->setSpacing(0);
    m_stop = new GlyphButton(GlyphButton::Stop, QStringLiteral("Stop: quit the selected process"), m_actions);
    m_info = new GlyphButton(GlyphButton::Info, QStringLiteral("Inspect the selected process"), m_actions);
    actionsRow->addWidget(m_stop);
    actionsRow->addWidget(m_info);
    connect(m_stop, &QAbstractButton::clicked, this, [this] { quitSelected(); });
    connect(m_info, &QAbstractButton::clicked, this, [this] { inspectSelected(); });

    m_menuGroup = new CapsuleGroup(m_toolbar);
    auto *menuRow = new QHBoxLayout(m_menuGroup);
    menuRow->setContentsMargins(0, 0, 0, 0);
    m_more = new GlyphButton(GlyphButton::More, QStringLiteral("View options"), m_menuGroup);
    menuRow->addWidget(m_more);
    connect(m_more, &QAbstractButton::clicked, this, &MainWindow::showViewMenu);

    // plain labels: no '&' mnemonics (QTabWidget turned "CPU & Memory" into "CPU _Memory")
    m_tabs = new SegmentedControl({QStringLiteral("CPU"), QStringLiteral("Memory"), QStringLiteral("Energy"), QStringLiteral("Disk"),
                                   QStringLiteral("Network")},
                                  m_toolbar);
    m_search = new SearchField(m_toolbar);
    return m_toolbar;
}

void MainWindow::addTable(Tab tab, QAbstractItemModel *model, const QStringList &ids, int shown, const QList<double> &widths, int sortColumn,
                          Qt::SortOrder order)
{
    Table &t = m_tables[idx(tab)];
    t.ids = ids;
    t.filter = new ProcessFilter(this);
    t.filter->setSourceModel(model);
    t.view = new TableView(this);
    t.view->setModel(t.filter);
    for (int i = 0; i < widths.size(); ++i) {
        t.view->setColumnWidth(i, qRound(widths[i]));
        t.view->setColumnShown(i, i < shown);
    }
    t.view->sortByColumn(sortColumn, order);
    connect(t.view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::updateActions);
    connect(t.view, &QAbstractItemView::doubleClicked, this, [this] { inspectSelected(); });
    connect(t.view, &TableView::expandToggled, this, [filter = t.filter](const QModelIndex &i, bool on) { filter->setExpanded(i.data(PidRole).toLongLong(), on); });
    QHeaderView *h = t.view->header();
    connect(h, &QHeaderView::sortIndicatorChanged, this, &MainWindow::saveLater);
    connect(h, &QHeaderView::sectionMoved, this, &MainWindow::saveLater);
    connect(h, &QHeaderView::sectionResized, this, &MainWindow::saveLater);
    connect(h, &QWidget::customContextMenuRequested, this, [this, h](const QPoint &at) {
        QMenu *menu = newMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        fillColumns(menu);
        menu->popup(h->mapToGlobal(at));
    });
    m_pages->addWidget(t.view);
}

void MainWindow::buildMenus()
{
    // keyd sends the common Cmd chords as Ctrl, others arrive as Meta. The first one is what the menu shows
    using Keys = QList<QKeySequence>;
    m_menuBar = new QMenuBar(this);
    const auto add = [this](QMenu *m, const QString &text, const Keys &keys, auto &&slot) {
        QAction *a = m->addAction(text);
        a->setShortcuts(keys);
        a->setShortcutVisibleInContextMenu(false);   // the toolbar's menu, as on macOS; the menu bar shows them
        connect(a, &QAction::triggered, this, slot);
        addAction(a);   // shortcuts work while the menu bar is Shelf's
        return a;
    };

    QMenu *file = m_menuBar->addMenu(QStringLiteral("File"));
    add(file, QStringLiteral("Close Window"), {Qt::CTRL | Qt::Key_W, Qt::META | Qt::Key_W}, [this] { close(); });

    QMenu *edit = m_menuBar->addMenu(QStringLiteral("Edit"));
    const auto typing = [this] { return m_search->hasFocus(); };   // else the commands are for the table
    add(edit, QStringLiteral("Undo"), {Qt::CTRL | Qt::Key_Z}, [this] { m_search->undo(); });
    add(edit, QStringLiteral("Redo"), {Qt::CTRL | Qt::SHIFT | Qt::Key_Z}, [this] { m_search->redo(); });
    edit->addSeparator();
    add(edit, QStringLiteral("Cut"), {Qt::CTRL | Qt::Key_X}, [this] { m_search->cut(); });
    add(edit, QStringLiteral("Copy"), {Qt::CTRL | Qt::Key_C}, [this, typing] { typing() ? m_search->copy() : copyRows(); });
    add(edit, QStringLiteral("Paste"), {Qt::CTRL | Qt::Key_V}, [this] { m_search->paste(); });
    add(edit, QStringLiteral("Select All"), {Qt::CTRL | Qt::Key_A}, [this, typing] { typing() ? m_search->selectAll() : current().view->selectAll(); });
    edit->addSeparator();
    add(edit, QStringLiteral("Find"), {Qt::CTRL | Qt::Key_F, Qt::META | Qt::Key_F}, [this] { m_search->setFocus(); });
    edit->addSeparator();
    add(edit, QStringLiteral("Emoji && Symbols"), {}, [this] {   // the shell's; its shortcut is global
        m_search->setFocus();
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.shelf.Shell"), QStringLiteral("/Emoji"),
                                                                              QStringLiteral("org.shelf.Emoji"), QStringLiteral("Show")));
    });

    QMenu *view = m_menuBar->addMenu(QStringLiteral("View"));
    m_columnsMenu = view->addMenu(QStringLiteral("Columns"));
    const auto choice = [this](QMenu *m, QActionGroup *group, const QString &text, int value) {
        QAction *a = m->addAction(text);
        a->setCheckable(true);
        a->setData(value);
        group->addAction(a);
        return a;
    };
    QMenu *dock = view->addMenu(QStringLiteral("Dock Icon"));
    m_dockActions = new QActionGroup(this);
    for (const auto &[mode, text] : {std::pair{DockIcon::CpuUsage, QStringLiteral("Show CPU Usage")}, {DockIcon::CpuHistory, QStringLiteral("Show CPU History")},
                                     {DockIcon::Network, QStringLiteral("Show Network Usage")}, {DockIcon::Disk, QStringLiteral("Show Disk Activity")}})
        choice(dock, m_dockActions, text, mode);
    dock->addSeparator();
    choice(dock, m_dockActions, QStringLiteral("Show Application Icon"), DockIcon::Application);
    connect(m_dockActions, &QActionGroup::triggered, this, [this](QAction *a) { setDockIcon(DockIcon::Mode(a->data().toInt())); });
    QMenu *often = view->addMenu(QStringLiteral("Update Frequency"));
    m_intervalActions = new QActionGroup(this);
    choice(often, m_intervalActions, QStringLiteral("Very often (1 sec)"), 1);
    choice(often, m_intervalActions, QStringLiteral("Often (2 sec)"), 2);
    choice(often, m_intervalActions, QStringLiteral("Normally (5 sec)"), 5);
    connect(m_intervalActions, &QActionGroup::triggered, this, [this](QAction *a) { setUpdateInterval(a->data().toInt()); });
    view->addSeparator();
    m_showActions = new QActionGroup(this);
    for (const ShowEntry &e : kShow)
        m_processOnly << choice(view, m_showActions, QString::fromUtf8(e.text), int(e.show));
    connect(m_showActions, &QActionGroup::triggered, this, [this](QAction *a) { setShow(Show(a->data().toInt())); });
    view->addSeparator();
    add(view, QStringLiteral("Filter Processes"), {Qt::CTRL | Qt::ALT | Qt::Key_F, Qt::META | Qt::ALT | Qt::Key_F}, [this] { m_search->setFocus(); });
    m_inspectAction = add(view, QStringLiteral("Inspect Process"), {Qt::CTRL | Qt::Key_I, Qt::META | Qt::Key_I}, [this] { inspectSelected(); });
    m_quitAction = add(view, QStringLiteral("Quit Process\u2026"), {Qt::CTRL | Qt::ALT | Qt::Key_Q, Qt::META | Qt::ALT | Qt::Key_Q}, [this] { quitSelected(); });
    m_sampleAction = add(view, QStringLiteral("Sample Process"), {Qt::CTRL | Qt::ALT | Qt::Key_S, Qt::META | Qt::ALT | Qt::Key_S}, [this] {
        if (const auto pid = selectedPid())
            samplePid(*pid);
    });
    m_signalAction = add(view, QStringLiteral("Send Signal to Process\u2026"), {}, [this] { signalSelected(); });
    m_deltasAction = add(view, QStringLiteral("Show Deltas for Process"), {Qt::CTRL | Qt::ALT | Qt::Key_J, Qt::META | Qt::ALT | Qt::Key_J}, [this] {
        if (const auto pid = selectedPid()) {
            const bool on = !current().model->countsFromNow(*pid);
            for (const Table &t : m_tables)
                if (t.model) {
                    t.model->setRows(m_sampler->processes());
                    t.model->setCountsFromNow(*pid, on);
                }
            refreshTable();
            updateActions();
        }
    });
    m_deltasAction->setCheckable(true);
    view->addSeparator();
    add(view, QStringLiteral("Clear CPU History"), {Qt::CTRL | Qt::Key_K, Qt::META | Qt::Key_K}, [this] {
        m_sampler->clearCpuHistory();
        refreshSummaries();
        if (m_cpuHistory)
            for (QWidget *w : m_cpuHistory->findChildren<QWidget *>())
                w->update();
    });

    QMenu *window = m_menuBar->addMenu(QStringLiteral("Window"));
    add(window, QStringLiteral("Minimize"), {}, [this] { showMinimized(); });
    add(window, QStringLiteral("Zoom"), {}, [this] { isMaximized() ? showNormal() : showMaximized(); });
    window->addSeparator();
    add(window, QStringLiteral("Activity Monitor"), {Qt::CTRL | Qt::Key_1, Qt::META | Qt::Key_1}, [this] {
        setWindowState(windowState() & ~Qt::WindowMinimized);
        raise();
        activateWindow();
    });
    QList<QAction *> monitors;
    monitors << add(window, kMonitorTitles[0], {Qt::CTRL | Qt::Key_2, Qt::META | Qt::Key_2}, [this] { showCpuUsage(); });
    monitors << add(window, kMonitorTitles[1], {Qt::CTRL | Qt::Key_3, Qt::META | Qt::Key_3}, [this] { showCpuHistory(); });
    monitors << add(window, kMonitorTitles[2], {Qt::CTRL | Qt::Key_4, Qt::META | Qt::Key_4}, [this] { showGpuHistory(); });
    m_dockMenu = new DockMenu({{QStringLiteral("Monitors"), monitors}, {QStringLiteral("Dock Icon"), dock->actions()}}, this);
    window->addSeparator();
    m_onTopAction = add(window, QStringLiteral("Keep CPU Windows on Top"), {}, [this] {
        keepMonitorsOnTop();
        saveLater();
    });
    m_onTopAction->setCheckable(true);
    m_onTopAction->setChecked(m_settings->value(QStringLiteral("View/cpuWindowsOnTop"), true).toBool());
    window->addSeparator();
    add(window, QStringLiteral("Bring All to Front"), {}, [this] {
        for (const auto &w : {m_cpuUsage, m_cpuHistory, m_gpuHistory})
            if (w)
                w->raise();
        raise();
    });

    auto *quit = new QAction(this);   // Shelf's app menu presses it
    quit->setShortcuts(Keys{Qt::CTRL | Qt::Key_Q, Qt::META | Qt::Key_Q});
    connect(quit, &QAction::triggered, qApp, [] { QApplication::closeAllWindows(); });
    addAction(quit);
    // Shelf's menu bar shows it; without a global menu it would sit inside the window
    if (!m_menuBar->isNativeMenuBar())
        m_menuBar->hide();
}

// The menu of View > Columns and of a click with the right button on the header
void MainWindow::fillColumns(QMenu *menu)
{
    menu->clear();
    const Tab tab = currentTab();
    const Table &t = m_tables[idx(tab)];
    for (int i = 1; i < t.ids.size(); ++i) {   // the name is always there
        QAction *a = menu->addAction(t.filter->headerData(i, Qt::Horizontal).toString());
        a->setCheckable(true);
        a->setChecked(!t.view->isColumnHidden(i));
        // queued: this menu is filled anew
        connect(a, &QAction::triggered, this, [this, tab, id = t.ids[i]](bool on) { setColumnShown(tab, id, on); }, Qt::QueuedConnection);
    }
    if (tab == Tab::Cpu) {
        menu->addSeparator();
        menu->addAction(QStringLiteral("Idle Wake Ups (not available on Linux)"))->setEnabled(false);
    }
}

// ---------------------------------------------------------------- state
MainWindow::Tab MainWindow::currentTab() const
{
    return Tab(m_tabs->currentIndex());
}

void MainWindow::setCurrentTab(Tab tab)
{
    m_tabs->setCurrentIndex(idx(tab));
}

QStringList MainWindow::tabTitles() const
{
    return m_tabs->labels();
}

QTreeView *MainWindow::table(Tab tab) const
{
    return m_tables[idx(tab)].view;
}

SummaryPanel *MainWindow::summary(Tab tab) const
{
    return m_summary.value(idx(tab));
}

QString MainWindow::subtitle() const
{
    return m_subtitle->text();
}

QStringList MainWindow::shownColumns(Tab tab) const
{
    QStringList out;
    const Table &t = m_tables[idx(tab)];
    const QHeaderView *h = t.view->header();
    for (int v = 0; v < h->count(); ++v)
        if (!h->isSectionHidden(h->logicalIndex(v)))
            out << t.filter->headerData(h->logicalIndex(v), Qt::Horizontal).toString();
    return out;
}

void MainWindow::setColumnShown(Tab tab, const QString &id, bool on)
{
    const int i = int(m_tables[idx(tab)].ids.indexOf(id));
    if (i <= 0)
        return;
    m_tables[idx(tab)].view->setColumnShown(i, on);
    fillColumns(m_columnsMenu);
    refresh();
    saveLater();
}

void MainWindow::setShow(Show show)
{
    m_show = show;
    QSet<qint64> selected;
    if (show == Show::Selected)
        for (const QModelIndex &i : current().view->selectionModel()->selectedRows())
            selected.insert(i.data(PidRole).toLongLong());
    for (const Table &t : m_tables)
        t.filter->setShow(t.model ? show : Show::All, selected);
    m_subtitle->setText(QString::fromUtf8(entryOf(show).text));
    for (QAction *a : m_showActions->actions())
        a->setChecked(a->data().toInt() == int(show));
    updateActions();
    saveLater();
}

void MainWindow::setUpdateInterval(int seconds)
{
    m_sampler->setInterval(seconds * 1000);
    for (QAction *a : m_intervalActions->actions())
        a->setChecked(a->data().toInt() == seconds);
    saveLater();
}

void MainWindow::setDockIcon(DockIcon::Mode mode)
{
    m_dockIcon->setMode(mode);
    for (QAction *a : m_dockActions->actions())
        a->setChecked(a->data().toInt() == int(mode));
    m_dockMenu->send();
    saveLater();
}

// ---- the settings file: what is shown, and each table's columns from left to right with their widths
void MainWindow::restoreTable(Tab tab)
{
    const Table &t = m_tables[idx(tab)];
    const QString key = QString::fromLatin1(kTabIds[idx(tab)]);
    QHeaderView *h = t.view->header();
    const QStringList columns = m_settings->value(QStringLiteral("Columns/") + key).toStringList();   // "cpu:92"
    if (columns.value(0).section(u':', 0, 0) == u"name") {
        int place = 1;
        for (int i = 1; i < t.ids.size(); ++i)
            t.view->setColumnShown(i, false);
        for (const QString &c : columns.mid(1)) {
            const int i = int(t.ids.indexOf(c.section(u':', 0, 0)));
            if (i <= 0 || !h->isSectionHidden(i))
                continue;
            h->resizeSection(i, std::clamp(c.section(u':', 1, 1).toInt(), h->minimumSectionSize(), 600));
            t.view->setColumnShown(i, true);
            h->moveSection(h->visualIndex(i), place++);
        }
    }
    const QStringList sort = m_settings->value(QStringLiteral("Sort/") + key).toStringList();   // "cpu", "down"
    if (const int i = int(t.ids.indexOf(sort.value(0))); i >= 0 && sort.size() == 2)
        t.view->sortByColumn(i, sort[1] == u"down" ? Qt::DescendingOrder : Qt::AscendingOrder);
}

void MainWindow::saveLater()
{
    if (m_built)
        m_saveSoon.start();
}

void MainWindow::save()
{
    m_saveSoon.stop();
    for (int i = 0; i < kTabs; ++i) {
        const Table &t = m_tables[i];
        const QHeaderView *h = t.view->header();
        QStringList columns;
        for (int v = 0; v < h->count(); ++v)
            if (const int l = h->logicalIndex(v); !h->isSectionHidden(l))
                columns << t.ids[l] + u':' + QString::number(h->sectionSize(l));
        const QString key = QString::fromLatin1(kTabIds[i]);
        m_settings->setValue(QStringLiteral("Columns/") + key, columns);
        m_settings->setValue(QStringLiteral("Sort/") + key,
                             QStringList{t.ids.value(h->sortIndicatorSection()), h->sortIndicatorOrder() == Qt::DescendingOrder ? QStringLiteral("down") : QStringLiteral("up")});
    }
    if (m_show != Show::Selected)   // that one ends with the window
        m_settings->setValue(QStringLiteral("View/show"), QString::fromLatin1(entryOf(m_show).id));
    m_settings->setValue(QStringLiteral("View/updateSeconds"), m_sampler->interval() / 1000);
    m_settings->setValue(QStringLiteral("View/dockIcon"), int(m_dockIcon->mode()));
    m_settings->setValue(QStringLiteral("View/diskGraph"), m_diskData ? QStringLiteral("data") : QStringLiteral("io"));
    m_settings->setValue(QStringLiteral("View/networkGraph"), m_netData ? QStringLiteral("data") : QStringLiteral("packets"));
    m_settings->setValue(QStringLiteral("View/cpuWindowsOnTop"), m_onTopAction->isChecked());
    m_settings->sync();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_saveSoon.isActive())
        save();
    for (const auto &w : {m_cpuUsage, m_cpuHistory, m_gpuHistory})   // their window is gone: so is the app
        if (w)
            w->close();
    QWidget::closeEvent(e);
}

bool MainWindow::selectPid(qint64 pid)
{
    QTreeView *view = current().view;
    QAbstractItemModel *model = view->model();
    for (int r = 0; r < model->rowCount(); ++r) {
        const QModelIndex i = model->index(r, 0);
        if (const QVariant p = i.data(PidRole); p.isValid() && p.toLongLong() == pid) {
            view->setCurrentIndex(i);
            view->selectionModel()->select(i, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            view->scrollTo(i);
            return true;
        }
    }
    return false;
}

std::optional<qint64> MainWindow::selectedPid() const
{
    const QModelIndexList rows = current().view->selectionModel()->selectedRows();
    if (rows.size() != 1)
        return {};
    const QVariant pid = rows.first().data(PidRole);
    return pid.isValid() ? std::optional<qint64>(pid.toLongLong()) : std::nullopt;
}

void MainWindow::updateActions()
{
    const auto pid = selectedPid();
    for (QWidget *w : {static_cast<QWidget *>(m_stop), static_cast<QWidget *>(m_info)})
        w->setEnabled(pid.has_value());
    for (QAction *a : {m_inspectAction, m_quitAction, m_signalAction, m_sampleAction, m_deltasAction})
        a->setEnabled(pid.has_value());
    m_deltasAction->setChecked(pid && current().model && current().model->countsFromNow(*pid));
    const bool processes = current().model;
    for (QAction *a : std::as_const(m_processOnly)) {
        const auto show = Show(a->data().toInt());
        a->setEnabled(processes && (show != Show::Gpu || m_sampler->system().gpuPerProcess)
                      && (show != Show::Selected || m_show == show || !current().view->selectionModel()->selectedRows().isEmpty()));
    }
    // "My Processes" would be wrong over a list of network interfaces
    m_subtitle->setText(processes ? QString::fromUtf8(entryOf(m_show).text) : QStringLiteral("Network Interfaces"));
}

// ---------------------------------------------------------------- actions
void MainWindow::copyRows()
{
    const Table &t = current();
    QModelIndexList rows = t.view->selectionModel()->selectedRows();
    std::ranges::sort(rows, {}, &QModelIndex::row);
    const QHeaderView *h = t.view->header();
    QStringList lines;
    for (const QModelIndex &r : std::as_const(rows)) {
        QStringList cells;
        for (int v = 0; v < h->count(); ++v)
            if (!h->isSectionHidden(h->logicalIndex(v)))
                cells << r.siblingAtColumn(h->logicalIndex(v)).data().toString();
        lines << cells.join(u'\t');
    }
    if (!lines.isEmpty())
        QApplication::clipboard()->setText(lines.join(u'\n'));
}

void MainWindow::quitSelected()
{
    if (const auto pid = selectedPid())
        quitPid(*pid);
}

void MainWindow::quitPid(qint64 pid)
{
    const auto row = m_sampler->process(pid);
    if (!row)   // gone: whoever has this pid next isn't meant
        return;
    const QString name = row->name;
    QuitDialog dialog(name, this);
    runAlert(dialog);
    if (dialog.choice() == QuitDialog::Cancel)
        return;
    QString error;
    if (!quitProcess(pid, dialog.choice() == QuitDialog::ForceQuit ? QuitMode::ForceQuit : QuitMode::Quit, &error, row->startTicks))
        signalFailed(name, QStringLiteral("could not be quit"), error);
    m_sampler->sample();
}

void MainWindow::signalSelected()
{
    const auto pid = selectedPid();
    const auto row = pid ? m_sampler->process(*pid) : std::nullopt;
    if (!row)
        return;
    SignalDialog dialog(row->name, this);
    runAlert(dialog);
    const auto signal = dialog.chosenSignal();
    if (!signal)
        return;
    QString error;
    if (!sendSignal(*pid, *signal, row->startTicks, &error))
        signalFailed(row->name, QStringLiteral("could not be sent the signal"), error);
    m_sampler->sample();
}

void MainWindow::signalFailed(const QString &name, const QString &what, const QString &why)
{
    MessageAlert failed(QStringLiteral("The process \u201C%1\u201D %2.").arg(name, what), why, this);
    failed.setObjectName(QStringLiteral("quitFailedAlert"));
    runAlert(failed);
}

int MainWindow::runAlert(AlertDialog &dialog)
{
    dialog.winId();
    installWindowShadow(dialog.windowHandle(), shelf::tokens::windowRadius);
    // shown like a sheet: centred under the toolbar
    dialog.move(mapToGlobal(QPoint((width() - dialog.width()) / 2, m_toolbar->height() + int(m::headerHeight))));
    dialog.exec();
    return dialog.choice();
}

InspectorWindow *MainWindow::inspectSelected()
{
    const auto pid = selectedPid();
    return pid ? inspect(*pid) : nullptr;
}

InspectorWindow *MainWindow::inspect(qint64 pid)
{
    auto *inspector = new InspectorWindow(m_sampler, pid, this);
    connect(inspector, &InspectorWindow::quitRequested, this, &MainWindow::quitPid);
    connect(inspector, &InspectorWindow::inspectRequested, this, &MainWindow::inspect);
    connect(inspector, &InspectorWindow::sampleRequested, this, &MainWindow::samplePid);
    inspector->show();
    return inspector;
}

SampleWindow *MainWindow::samplePid(qint64 pid)
{
    const auto row = m_sampler->process(pid);
    if (!row)
        return nullptr;
    auto *sample = new SampleWindow(row->name, pid, row->startTicks, this);
    sample->show();
    return sample;
}

void MainWindow::openMonitor(QPointer<QWidget> &window, const std::function<QWidget *()> &make)
{
    if (!window)
        window = make();
    window->show();
    window->raise();
    window->activateWindow();
    if (m_onTopAction->isChecked())
        QTimer::singleShot(400, this, &MainWindow::keepMonitorsOnTop);   // KWin has to know it first
}

void MainWindow::showCpuUsage() { openMonitor(m_cpuUsage, [this] { return new CpuUsageWindow(m_sampler, this); }); }
void MainWindow::showCpuHistory() { openMonitor(m_cpuHistory, [this] { return new CpuHistoryWindow(m_sampler, this); }); }
void MainWindow::showGpuHistory() { openMonitor(m_gpuHistory, [this] { return new GpuHistoryWindow(m_sampler, this); }); }
void MainWindow::keepMonitorsOnTop() { keepOnTop(kMonitorTitles, m_onTopAction->isChecked()); }

// The toolbar's button: what macOS has there are reports for Apple; here it's the part of the View menu that is used most
void MainWindow::showViewMenu()
{
    QMenu *menu = newMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (QAction *a : std::as_const(m_processOnly))
        menu->addAction(a);
    menu->addSeparator();
    menu->addActions({m_inspectAction, m_sampleAction, m_quitAction, m_signalAction});
    menu->popup(m_menuGroup->mapToGlobal(QPoint(0, m_menuGroup->height() + 4)));
}

// ---------------------------------------------------------------- data
void MainWindow::refresh()
{
    bool gpu = m_show == Show::Gpu;
    if (const Table &t = current(); t.model)
        for (const auto c : {ProcessModel::Column::GpuPercent, ProcessModel::Column::GpuTime})
            gpu = gpu || !t.view->isColumnHidden(t.model->columnOf(c));
    m_sampler->wantGpuUse(gpu);
    if (currentTab() == Tab::Energy)
        m_blockers.ask();
    refreshTable();
    refreshSummaries();
    m_dockIcon->refresh();
    updateActions();
}

void MainWindow::refreshTable()
{
    const Table &t = current();
    t.model ? t.model->setRows(m_sampler->processes()) : m_interfaceModel->setRows(m_sampler->interfaces());
    t.filter->update();
}

void MainWindow::refreshSummaries()
{
    const Colors &c = Theme::instance()->colors();
    const SystemSnapshot &s = m_sampler->system();
    const QString none = QStringLiteral("\u2013");
    using S = Sampler::Series;
    const auto h = [this](S series) { return &m_sampler->history(series); };

    SummaryPanel *cpu = summary(Tab::Cpu);
    cpu->setStats(0, {{QStringLiteral("System:"), s.cpu ? formatPercent(s.cpu->system) : none, c.system},
                      {QStringLiteral("User:"), s.cpu ? formatPercent(s.cpu->user) : none, c.user},
                      {QStringLiteral("Idle:"), s.cpu ? formatPercent(s.cpu->idle) : none}});
    cpu->setGraph(1, QStringLiteral("CPU LOAD"), {{h(S::CpuSystem), c.system}, {h(S::CpuUser), c.user}}, GraphShape::Stacked, 100.0);
    cpu->setStats(2, {{QStringLiteral("Threads:"), formatCount(quint64(s.threads))}, {QStringLiteral("Processes:"), formatCount(quint64(s.processes))}},
                  SummaryPanel::Rows::LinedToTheEnd);

    SummaryPanel *mem = summary(Tab::Memory);
    mem->setGraph(0, QStringLiteral("MEMORY PRESSURE"), {{h(S::MemoryPressure), c.pressure, h(S::MemoryLevel), {c.pressure, c.pressureWarning, c.pressureCritical}}},
                  GraphShape::Single, 100.0);
    const auto &mi = s.memory;
    mem->setStats(1, {{QStringLiteral("Physical Memory:"), mi ? formatBytes(mi->totalBytes) : none},
                      {QStringLiteral("Memory Used:"), mi ? formatBytes(mi->usedBytes()) : none},
                      {QStringLiteral("Cached Files:"), mi ? formatBytes(mi->cachedBytes) : none},
                      {QStringLiteral("Swap Used:"), mi ? formatBytes(mi->swapUsedBytes()) : none}});
    mem->setStats(2, {{QStringLiteral("App Memory:"), mi ? formatBytes(mi->appBytes) : none},
                      {QStringLiteral("Wired Memory:"), mi ? formatBytes(mi->wiredBytes) : none},
                      {QStringLiteral("Compressed:"), mi && mi->haveZswap ? formatBytes(mi->zswapBytes) : none}}, SummaryPanel::Rows::Loose);
    mem->setNotch(true);

    auto perSecond = [&none](const std::optional<IoRates> &r, double IoRates::*field, bool bytes) {
        if (!r)
            return none;
        return bytes ? formatRate((*r).*field) : formatCount(quint64(std::llround((*r).*field)));
    };
    SummaryPanel *disk = summary(Tab::Disk);
    const bool dOk = s.diskAvailable;
    disk->setStats(0, {{QStringLiteral("Reads in:"), dOk ? formatCount(s.disk.readOps) : none},
                       {QStringLiteral("Writes out:"), dOk ? formatCount(s.disk.writeOps) : none},
                       {QStringLiteral("Reads in/sec:"), perSecond(s.diskRate, &IoRates::readOpsPerSecond, false), c.dataIn},
                       {QStringLiteral("Writes out/sec:"), perSecond(s.diskRate, &IoRates::writeOpsPerSecond, false), c.dataOut}});
    disk->setGraph(1, m_diskData ? QStringLiteral("DATA") : QStringLiteral("IO"),
                   {{h(m_diskData ? S::DiskRead : S::DiskReadOps), c.dataIn}, {h(m_diskData ? S::DiskWrite : S::DiskWriteOps), c.dataOut}}, GraphShape::Mirrored, 0,
                   dOk ? QString() : QStringLiteral("Unavailable: cannot read /proc/diskstats"));
    disk->setChoices(1, {QStringLiteral("IO"), QStringLiteral("Data")}, m_diskData);
    disk->setStats(2, {{QStringLiteral("Data read:"), dOk ? formatBytes(s.disk.readBytes) : none},
                       {QStringLiteral("Data written:"), dOk ? formatBytes(s.disk.writeBytes) : none},
                       {QStringLiteral("Data read/sec:"), perSecond(s.diskRate, &IoRates::readBytesPerSecond, true), c.dataIn},
                       {QStringLiteral("Data written/sec:"), perSecond(s.diskRate, &IoRates::writeBytesPerSecond, true), c.dataOut}});

    SummaryPanel *net = summary(Tab::Network);
    const bool nOk = s.netAvailable;
    net->setStats(0, {{QStringLiteral("Packets in:"), nOk ? formatCount(s.net.readOps) : none},
                      {QStringLiteral("Packets out:"), nOk ? formatCount(s.net.writeOps) : none},
                      {QStringLiteral("Packets in/sec:"), perSecond(s.netRate, &IoRates::readOpsPerSecond, false), c.dataIn},
                      {QStringLiteral("Packets out/sec:"), perSecond(s.netRate, &IoRates::writeOpsPerSecond, false), c.dataOut}});
    net->setGraph(1, m_netData ? QStringLiteral("DATA") : QStringLiteral("PACKETS"),
                  {{h(m_netData ? S::NetIn : S::NetInOps), c.dataIn}, {h(m_netData ? S::NetOut : S::NetOutOps), c.dataOut}}, GraphShape::Mirrored, 0,
                  nOk ? QString() : QStringLiteral("Unavailable: cannot read /proc/net/dev"));
    net->setChoices(1, {QStringLiteral("Packets"), QStringLiteral("Data")}, m_netData);
    net->setStats(2, {{QStringLiteral("Data received:"), nOk ? formatBytes(s.net.readBytes) : none},
                      {QStringLiteral("Data sent:"), nOk ? formatBytes(s.net.writeBytes) : none},
                      {QStringLiteral("Data received/sec:"), perSecond(s.netRate, &IoRates::readBytesPerSecond, true), c.dataIn},
                      {QStringLiteral("Data sent/sec:"), perSecond(s.netRate, &IoRates::writeBytesPerSecond, true), c.dataOut}});

    SummaryPanel *energy = summary(Tab::Energy);
    const QString noEnergy = QStringLiteral("Not available: Linux has no energy figures for single processes, so none are shown.");
    if (const auto &b = s.battery) {
        energy->setMessage({}, {});
        energy->setGraph(0, QStringLiteral("ENERGY IMPACT"), {}, GraphShape::Single, 100, QStringLiteral("Not available on Linux"));
        QList<Stat> rows{{QStringLiteral("Remaining charge:"), QStringLiteral("%1%").arg(qRound(b->percent))}};
        if (b->state == Battery::Full)
            rows << Stat{QStringLiteral("Battery Is Charged"), {}};
        else if (b->state == Battery::Idle)
            rows << Stat{QStringLiteral("Battery Is Not Charging"), {}};
        else
            rows << Stat{b->state == Battery::Charging ? QStringLiteral("Time until full:") : QStringLiteral("Time remaining:"), b->hours ? formatDuration(*b->hours) : none};
        energy->setStats(1, rows);
        energy->setGraph(2, QStringLiteral("BATTERY"), {{h(S::BatteryCharge), c.pressure}}, GraphShape::Single, 100);
    } else {
        energy->setMessage(QStringLiteral("ENERGY IMPACT"), noEnergy);
    }
}

// ---------------------------------------------------------------- look
void MainWindow::applyTheme()
{
    Theme *theme = Theme::instance();
    const Colors &c = theme->colors();
    setPalette(theme->palette());
    m_title->setFont(theme->font(m::titleSize, QFont::Bold));
    m_subtitle->setFont(theme->font(m::subtitleSize));
    const bool front = isActiveWindow();
    const auto ink = [](QLabel *l, const QColor &colour) {
        QPalette p = l->palette();
        p.setColor(QPalette::WindowText, colour);
        l->setPalette(p);
    };
    ink(m_title, front ? c.title : flatten(c.textInactive, c.toolbar));
    ink(m_subtitle, front ? c.subtitle : flatten(c.textInactive, c.toolbar));
    static_cast<SearchField *>(m_search)->applyTheme();
    for (const Table &t : m_tables)
        t.view->applyTheme();
    refreshSummaries();
    layoutToolbar();
    update();
}

// Measured at 960 and at 1360 pt: of what is over the 960, a quarter goes to the left of the buttons, a good third between the tabs and the
// search field, and the rest makes that field longer. Narrower than 960 the field gives way first, then the tabs, then the title.
void MainWindow::layoutToolbar()
{
    if (!m_toolbar)
        return;
    const int top = qRound(m::capsuleTop), h = qRound(m::capsuleHeight);
    const qreal gap = m::capsuleGap, spare = std::max(0.0, width() - m::windowWidth);
    qreal tight = std::max(0.0, m::windowWidth - width());
    const auto give = [&tight](qreal most) {
        const qreal g = std::min(tight, std::max(0.0, most));
        tight -= g;
        return g;
    };
    const qreal searchW = m::searchWidth + spare * 0.36 - give(m::searchWidth - m::searchMinWidth);
    const qreal tabsW = m::segmentWidth - give(m::segmentWidth - m::segmentMinWidth);
    const qreal actionsX = m::actionsX + spare * 0.26 - give(m::actionsX - m::titleX);
    const qreal menuX = actionsX + m::actionGroupWidth + gap, tabsX = menuX + m::menuButtonWidth + gap;
    m_actions->setGeometry(qRound(actionsX), top, qRound(m::actionGroupWidth), h);
    m_menuGroup->setGeometry(qRound(menuX), top, qRound(m::menuButtonWidth), h);
    m_tabs->setGeometry(qRound(tabsX), top, qRound(tabsW), h);
    const int right = width() - qRound(m::toolbarRightInset);
    m_search->setGeometry(right - qRound(searchW), top, qRound(searchW), h);

    m_lights->move(0, 0);
    const int titleX = qRound(m::titleX);
    const int titleW = std::max(0, qRound(actionsX - gap) - titleX);
    // labels are placed by baseline (title 13 pt bold, subtitle 11 pt below it)
    const QFontMetrics tm(m_title->font()), sm(m_subtitle->font());
    m_title->setGeometry(titleX, qRound(m::titleBaseline) - tm.ascent(), titleW, tm.height());
    m_subtitle->setGeometry(titleX, qRound(m::subtitleBaseline) - sm.ascent(), titleW, sm.height());
    const bool roomForTitle = titleW >= tm.horizontalAdvance(m_title->text());
    m_title->setVisible(roomForTitle);
    m_subtitle->setVisible(roomForTitle);
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    layoutToolbar();
}

void MainWindow::changeEvent(QEvent *e)
{
    if (m_built && (e->type() == QEvent::ActivationChange || e->type() == QEvent::WindowStateChange)) {
        applyTheme();   // the toolbar of a window behind others is grey
        for (QWidget *w : m_toolbar->findChildren<QWidget *>())
            w->update();
    }
    QWidget::changeEvent(e);
}

void MainWindow::paintEvent(QPaintEvent *)
{
    const Colors &c = Theme::instance()->colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool square = isMaximized() || isFullScreen();
    const qreal r = square ? 0 : shelf::tokens::windowRadius;
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath shape;
    shape.addRoundedRect(box, r, r);
    p.fillPath(shape, c.content);
    p.save();
    p.setClipPath(shape);
    p.fillRect(QRectF(0, 0, width(), m_toolbar->height()), c.toolbar);
    p.restore();
    if (!square) {
        // window outline + (dark mode) inner highlight, like shelf-decoration
        p.setPen(QPen(c.windowOutline, shelf::tokens::windowOutlineOuter * 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, r, r);
        if (c.windowHighlight.alpha() > 0) {
            p.setPen(QPen(c.windowHighlight, shelf::tokens::windowOutlineInnerHighlight));
            p.drawRoundedRect(box.adjusted(1, 1, -1, -1), r - 1, r - 1);
        }
    }
}

// ---------------------------------------------------------------- frameless window move / resize
Qt::Edges MainWindow::edgesAt(const QPoint &pos) const
{
    Qt::Edges e;
    if (isMaximized() || isFullScreen())
        return e;
    if (pos.x() < kResizeMargin)
        e |= Qt::LeftEdge;
    if (pos.x() >= width() - kResizeMargin)
        e |= Qt::RightEdge;
    if (pos.y() < kResizeMargin)
        e |= Qt::TopEdge;
    if (pos.y() >= height() - kResizeMargin)
        e |= Qt::BottomEdge;
    return e;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    const auto type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick)
        return QWidget::eventFilter(watched, event);
    auto *w = qobject_cast<QWidget *>(watched);
    auto *me = static_cast<QMouseEvent *>(event);
    if (!w || w->window() != this || me->button() != Qt::LeftButton || !windowHandle())
        return QWidget::eventFilter(watched, event);
    const QPoint pos = mapFromGlobal(me->globalPosition().toPoint());
    if (type == QEvent::MouseButtonPress) {
        if (const Qt::Edges edges = edgesAt(pos)) {
            windowHandle()->startSystemResize(edges);
            return true;
        }
    }
    // empty toolbar space (the toolbar itself or its non-interactive labels) drags / zooms the window
    if (w == m_toolbar || w == this || w == m_title || w == m_subtitle) {
        if (pos.y() < m_toolbar->height()) {
            if (type == QEvent::MouseButtonDblClick)
                isMaximized() ? showNormal() : showMaximized();
            else
                windowHandle()->startSystemMove();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace am
