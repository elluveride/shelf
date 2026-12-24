#include "mainwindow.h"

#include "chrome.h"
#include "dialogs.h"
#include "format.h"
#include "processcontrol.h"
#include "summarypanel.h"
#include "tableview.h"
#include "theme.h"
#include "windowshadow.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWindow>

#include <unistd.h>

namespace am {

namespace {
constexpr int kTabs = 5;
constexpr int kResizeMargin = 5;   // px inside the window edge that start a resize

int idx(MainWindow::Tab t) { return int(t); }
} // namespace

MainWindow::MainWindow(Sampler *sampler, QWidget *parent)
    : QWidget(parent)
    , m_sampler(sampler)
    , m_cpuModel(new ProcessModel(ProcessModel::cpuColumns(), this))
    , m_memoryModel(new ProcessModel(ProcessModel::memoryColumns(), this))
    , m_diskModel(new ProcessModel(ProcessModel::diskColumns(), this))
    , m_interfaceModel(new InterfaceModel(this))
{
    setWindowTitle(QStringLiteral("Activity Monitor"));
    setWindowFlag(Qt::FramelessWindowHint);   // the toolbar sits in the title band (unified toolbar)
    setAttribute(Qt::WA_TranslucentBackground);   // rounded corners
    setMinimumSize(qRound(m::windowWidth * 0.6), qRound(m::windowHeight * 0.5));
    // the reference window is 960 x 770 pt; leave room for the Dock on smaller screens
    const QRect screenRect = screen() ? screen()->availableGeometry() : QRect(0, 0, 1440, 900);
    resize(std::min(qRound(m::windowWidth), screenRect.width()), std::min(qRound(m::windowHeight), screenRect.height() * 4 / 5));

    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);
    col->addWidget(buildToolbar());

    m_pages = new QStackedWidget(this);
    m_panels = new QStackedWidget(this);
    using C = ProcessModel::Column;
    const double name = m::columnName, pct = m::columnPercent, time = m::columnTime, thr = m::columnThreads,
                 pid = m::columnPid, bytes = m::columnBytes;
    m_tables = {
        addTable(m_cpuModel, new ProcessFilter(this), {name, pct, time, thr, pid}, m_cpuModel->columnOf(C::Cpu), Qt::DescendingOrder),
        addTable(m_memoryModel, new ProcessFilter(this), {name, bytes, thr, pid}, m_memoryModel->columnOf(C::Memory), Qt::DescendingOrder),
        nullptr,
        addTable(m_diskModel, new ProcessFilter(this), {name, bytes, bytes, pid}, m_diskModel->columnOf(C::BytesWritten), Qt::DescendingOrder),
        addTable(m_interfaceModel, new ProcessFilter(this), {name, bytes, bytes, bytes}, int(InterfaceModel::Column::ReceivedBytes),
                 Qt::DescendingOrder),
    };
    m_pages->insertWidget(idx(Tab::Energy), buildEnergyPage());
    // the interface table has no User column to absorb spare width: let the Interface column take it
    QHeaderView *netHeader = m_tables[idx(Tab::Network)]->header();
    netHeader->setStretchLastSection(false);
    netHeader->setSectionResizeMode(0, QHeaderView::Stretch);
    netHeader->resizeSection(int(InterfaceModel::Column::ReceivedPackets), qRound(bytes));
    for (int i = 0; i < kTabs; ++i) {
        auto *panel = new SummaryPanel(this);
        m_summary << panel;
        m_panels->addWidget(panel);
    }
    m_panels->setFixedHeight(m_summary.first()->sizeHint().height());
    col->addWidget(m_pages, 1);
    col->addWidget(m_panels);

    connect(m_tabs, &SegmentedControl::currentChanged, this, [this](int i) {
        m_pages->setCurrentIndex(i);
        m_panels->setCurrentIndex(i);
        updateActions();
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        for (ProcessFilter *f : m_filters)
            f->setSearch(text);
    });
    connect(m_sampler, &Sampler::updated, this, &MainWindow::refresh);
    connect(Theme::instance(), &Theme::changed, this, &MainWindow::applyTheme);

    // macOS: Cmd-Option-Q quits the selected process, Cmd-I inspects, Cmd-F searches (Cmd = Meta; Ctrl too)
    auto shortcut = [this](QList<QKeySequence> keys, auto fn) {
        for (const QKeySequence &k : keys)
            connect(new QShortcut(k, this), &QShortcut::activated, this, fn);
    };
    shortcut({QKeySequence(Qt::META | Qt::ALT | Qt::Key_Q), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Q)}, [this] { quitSelected(); });
    shortcut({QKeySequence(Qt::META | Qt::Key_I), QKeySequence(Qt::CTRL | Qt::Key_I)}, [this] { inspectSelected(); });
    shortcut({QKeySequence(Qt::META | Qt::Key_F), QKeySequence(Qt::CTRL | Qt::Key_F)}, [this] { m_search->setFocus(); });

    shortcut({QKeySequence(Qt::META | Qt::Key_W), QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence(Qt::META | Qt::Key_Q), QKeySequence(Qt::CTRL | Qt::Key_Q)}, [this] { close(); });
    shortcut({QKeySequence(Qt::META | Qt::Key_4), QKeySequence(Qt::CTRL | Qt::Key_4)}, [this] { showGpuHistory(); });   // macOS: Cmd-4

    qApp->installEventFilter(this);   // window move / resize from any non-interactive spot
    applyTheme();
    m_tabs->setCurrentIndex(idx(Tab::Cpu));   // opens on CPU, as Activity Monitor does
    m_pages->setCurrentIndex(idx(Tab::Cpu));
    m_panels->setCurrentIndex(idx(Tab::Cpu));
    refresh();
}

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
    setFilter(Filter::AllProcesses);
    return m_toolbar;
}

QWidget *MainWindow::buildEnergyPage()
{
    auto *page = new QWidget(this);
    auto *col = new QVBoxLayout(page);
    m_energyLabel = new QLabel(QStringLiteral("Energy Impact is not available.\nLinux exposes no per-process energy data, "
                                              "so Activity Monitor shows none rather than an estimate."),
                               page);
    m_energyLabel->setAlignment(Qt::AlignCenter);
    col->addWidget(m_energyLabel);
    return page;
}

TableView *MainWindow::addTable(QAbstractItemModel *model, ProcessFilter *filter, const QList<double> &widths, int sortColumn,
                                Qt::SortOrder order)
{
    filter->setSourceModel(model);
    m_filters << filter;
    auto *view = new TableView(this);
    view->setModel(filter);
    for (int i = 0; i < widths.size(); ++i)
        view->setColumnWidth(i, qRound(widths[i]));
    view->sortByColumn(sortColumn, order);
    connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::updateActions);
    connect(view, &QAbstractItemView::doubleClicked, this, [this] { inspectSelected(); });
    m_pages->addWidget(view);
    return view;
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
    return m_tables.value(idx(tab));
}

SummaryPanel *MainWindow::summary(Tab tab) const
{
    return m_summary.value(idx(tab));
}

QString MainWindow::subtitle() const
{
    return m_subtitle->text();
}

void MainWindow::setFilter(Filter filter)
{
    m_filter = filter;
    m_subtitle->setText(filter == Filter::MyProcesses ? QStringLiteral("My Processes") : QStringLiteral("All Processes"));
    const std::optional<quint32> uid = filter == Filter::MyProcesses ? std::optional<quint32>(getuid()) : std::nullopt;
    for (ProcessFilter *f : m_filters)
        f->setOnlyUid(uid);
}

bool MainWindow::selectPid(qint64 pid)
{
    QTreeView *view = table(currentTab());
    if (!view)
        return false;
    QAbstractItemModel *model = view->model();
    for (int r = 0; r < model->rowCount(); ++r) {
        const QModelIndex i = model->index(r, 0);
        if (i.data(PidRole).toLongLong() == pid) {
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
    QTreeView *view = table(currentTab());
    if (!view || !view->selectionModel())
        return {};
    const QModelIndexList rows = view->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return {};
    const QVariant pid = rows.first().data(PidRole);
    return pid.isValid() ? std::optional<qint64>(pid.toLongLong()) : std::nullopt;
}

void MainWindow::updateActions()
{
    const bool haveProcess = selectedPid().has_value();
    m_stop->setEnabled(haveProcess);
    m_info->setEnabled(haveProcess);
    m_stop->update();
    m_info->update();
}

// ---------------------------------------------------------------- actions
void MainWindow::quitSelected()
{
    if (const auto pid = selectedPid())
        quitPid(*pid);
}

void MainWindow::quitPid(qint64 pid)
{
    const auto row = m_sampler->process(pid);
    QuitDialog dialog(row ? row->name : QString::number(pid), this);
    runAlert(dialog);
    if (dialog.choice() == QuitDialog::Cancel)
        return;
    QString error;
    if (!quitProcess(pid, dialog.choice() == QuitDialog::ForceQuit ? QuitMode::ForceQuit : QuitMode::Quit, &error)) {
        MessageAlert failed(QStringLiteral("The process \u201C%1\u201D could not be quit.").arg(row ? row->name : QString::number(pid)),
                            error, this);
        failed.setObjectName(QStringLiteral("quitFailedAlert"));
        runAlert(failed);
    }
    m_sampler->sample();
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
    if (!pid)
        return nullptr;
    auto *inspector = new InspectorWindow(m_sampler, *pid, this);
    connect(inspector, &InspectorWindow::quitRequested, this, &MainWindow::quitPid);
    inspector->show();
    return inspector;
}

void MainWindow::showGpuHistory()
{
    if (!m_gpuWindow)
        m_gpuWindow = new GpuHistoryWindow(m_sampler, this);
    m_gpuWindow->show();
    m_gpuWindow->raise();
}

void MainWindow::showViewMenu()
{
    QMenu menu(this);
    menu.setPalette(Theme::instance()->palette());
    menu.setFont(Theme::instance()->font(m::segmentTextSize));
    auto *all = menu.addAction(QStringLiteral("All Processes"), this, [this] { setFilter(Filter::AllProcesses); });
    auto *mine = menu.addAction(QStringLiteral("My Processes"), this, [this] { setFilter(Filter::MyProcesses); });
    all->setCheckable(true);
    mine->setCheckable(true);
    (m_filter == Filter::AllProcesses ? all : mine)->setChecked(true);
    menu.addSeparator();
    const bool haveProcess = selectedPid().has_value();
    menu.addAction(QStringLiteral("Inspect Process"), this, [this] { inspectSelected(); })->setEnabled(haveProcess);
    menu.addAction(QStringLiteral("Quit Process\u2026"), this, [this] { quitSelected(); })->setEnabled(haveProcess);
    menu.addSeparator();
    menu.addAction(QStringLiteral("GPU History"), this, [this] { showGpuHistory(); });
    menu.exec(m_menuGroup->mapToGlobal(QPoint(0, m_menuGroup->height() + 4)));
}

// ---------------------------------------------------------------- data
void MainWindow::refresh()
{
    m_cpuModel->setRows(m_sampler->processes());
    m_memoryModel->setRows(m_sampler->processes());
    m_diskModel->setRows(m_sampler->processes());
    m_interfaceModel->setRows(m_sampler->interfaces());
    refreshSummaries();
    updateActions();
}

void MainWindow::refreshSummaries()
{
    const Colors &c = Theme::instance()->colors();
    const SystemSnapshot &s = m_sampler->system();
    const QString none = QStringLiteral("\u2013");
    using S = Sampler::Series;

    SummaryPanel *cpu = summary(Tab::Cpu);
    cpu->setStats(0, {{QStringLiteral("System:"), s.cpu ? formatPercent(s.cpu->system) : none, c.system},
                      {QStringLiteral("User:"), s.cpu ? formatPercent(s.cpu->user) : none, c.user},
                      {QStringLiteral("Idle:"), s.cpu ? formatPercent(s.cpu->idle) : none}});
    cpu->setGraph(1, QStringLiteral("CPU LOAD"), {{&m_sampler->history(S::CpuSystem), c.system}, {&m_sampler->history(S::CpuUser), c.user}},
                  true, 100.0);
    cpu->setStats(2, {{QStringLiteral("Threads:"), formatCount(quint64(s.threads))},
                      {QStringLiteral("Processes:"), formatCount(quint64(s.processes))}});

    SummaryPanel *mem = summary(Tab::Memory);
    mem->setGraph(0, QStringLiteral("MEMORY PRESSURE"), {{&m_sampler->history(S::MemoryPressure), c.pressure}}, false, 100.0,
                  s.memoryPressure ? QString() : QStringLiteral("Unavailable: the kernel reports no memory pressure (PSI)"));
    const auto &mi = s.memory;
    mem->setStats(1, {{QStringLiteral("Physical Memory:"), mi ? formatBytes(mi->totalBytes) : none},
                      {QStringLiteral("Memory Used:"), mi ? formatBytes(mi->usedBytes()) : none},
                      {QStringLiteral("Cached Files:"), mi ? formatBytes(mi->cachedBytes) : none},
                      {QStringLiteral("Swap Used:"), mi ? formatBytes(mi->swapUsedBytes()) : none}});
    mem->setStats(2, {{QStringLiteral("App Memory:"), mi ? formatBytes(mi->appBytes) : none},
                      {QStringLiteral("Wired Memory:"), mi ? formatBytes(mi->wiredBytes) : none},
                      {QStringLiteral("Compressed:"), mi && mi->haveZswap ? formatBytes(mi->zswapBytes) : none}});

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
    disk->setGraph(1, QStringLiteral("DATA"), {{&m_sampler->history(S::DiskRead), c.dataIn}, {&m_sampler->history(S::DiskWrite), c.dataOut}},
                   false, 0, dOk ? QString() : QStringLiteral("Unavailable: cannot read /proc/diskstats"));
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
    net->setGraph(1, QStringLiteral("DATA"), {{&m_sampler->history(S::NetIn), c.dataIn}, {&m_sampler->history(S::NetOut), c.dataOut}},
                  false, 0, nOk ? QString() : QStringLiteral("Unavailable: cannot read /proc/net/dev"));
    net->setStats(2, {{QStringLiteral("Data received:"), nOk ? formatBytes(s.net.readBytes) : none},
                      {QStringLiteral("Data sent:"), nOk ? formatBytes(s.net.writeBytes) : none},
                      {QStringLiteral("Data received/sec:"), perSecond(s.netRate, &IoRates::readBytesPerSecond, true), c.dataIn},
                      {QStringLiteral("Data sent/sec:"), perSecond(s.netRate, &IoRates::writeBytesPerSecond, true), c.dataOut}});

    summary(Tab::Energy)->setMessage(QStringLiteral("No energy source: battery and per-process power data are unavailable."));
}

// ---------------------------------------------------------------- look
void MainWindow::applyTheme()
{
    Theme *theme = Theme::instance();
    const Colors &c = theme->colors();
    setPalette(theme->palette());
    m_title->setFont(theme->font(m::titleSize, QFont::Bold));
    m_subtitle->setFont(theme->font(m::subtitleSize));
    QPalette titlePal = m_title->palette();
    titlePal.setColor(QPalette::WindowText, flatten(c.label, c.toolbar));
    m_title->setPalette(titlePal);
    QPalette subPal = m_subtitle->palette();
    subPal.setColor(QPalette::WindowText, flatten(c.secondaryLabel, c.toolbar));
    m_subtitle->setPalette(subPal);
    m_energyLabel->setFont(theme->font(m::segmentTextSize));
    m_energyLabel->setPalette(subPal);
    static_cast<SearchField *>(m_search)->applyTheme();
    for (TableView *t : m_tables)
        if (t)
            t->applyTheme();
    refreshSummaries();
    layoutToolbar();
    update();
}

void MainWindow::layoutToolbar()
{
    if (!m_toolbar)
        return;
    const int w = width();
    const int top = qRound(m::capsuleTop), h = qRound(m::capsuleHeight), gap = qRound(m::capsuleGap);
    // right to left: search, segmented control, view menu, stop / info
    const int searchX = w - qRound(m::toolbarRightInset + m::searchWidth);
    m_search->setGeometry(searchX, top, qRound(m::searchWidth), h);
    const int tabsX = searchX - gap - qRound(m::segmentWidth);
    m_tabs->setGeometry(tabsX, top, qRound(m::segmentWidth), h);
    const int menuX = tabsX - gap - qRound(m::menuButtonWidth);
    m_menuGroup->setGeometry(menuX, top, qRound(m::menuButtonWidth), h);
    const int actionsX = menuX - gap - qRound(m::actionGroupWidth);
    m_actions->setGeometry(actionsX, top, qRound(m::actionGroupWidth), h);

    m_lights->move(0, 0);
    const int titleX = qRound(m::titleX);
    const int titleW = std::max(0, actionsX - gap - titleX);
    // labels are placed by baseline (title 13 pt bold, subtitle 11 pt below it)
    const QFontMetrics tm(m_title->font()), sm(m_subtitle->font());
    m_title->setGeometry(titleX, qRound(m::titleBaseline) - tm.ascent(), titleW, tm.height());
    m_subtitle->setGeometry(titleX, qRound(m::subtitleBaseline) - sm.ascent(), titleW, sm.height());
    const bool roomForTitle = titleW > tm.horizontalAdvance(QStringLiteral("Activity"));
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
    if (e->type() == QEvent::ActivationChange || e->type() == QEvent::WindowStateChange) {
        m_lights->update();
        for (TableView *t : m_tables)
            if (t)
                t->viewport()->update();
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
