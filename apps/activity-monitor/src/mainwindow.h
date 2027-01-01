// The Activity Monitor window: unified toolbar (traffic lights, title + filter subtitle, stop / info / view-menu
// buttons, CPU | Memory | Energy | Disk | Network segmented control, search), the per-tab table and the per-tab
// summary panel at the bottom; the menus of Shelf's menu bar. Frameless so the toolbar can sit in the title band, as on macOS.
#pragma once

#include "dockicon.h"
#include "dockmenu.h"
#include "power.h"
#include "processmodel.h"

#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>

class QActionGroup;
class QLabel;
class QLineEdit;
class QMenu;
class QMenuBar;
class QSettings;
class QStackedWidget;
class QTreeView;

namespace am {

class AlertDialog;
class GlyphButton;
class InspectorWindow;
class SampleWindow;
class SegmentedControl;
class SummaryPanel;
class TableView;
class TrafficLights;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    enum class Tab { Cpu, Memory, Energy, Disk, Network };
    using Show = ProcessFilter::Show;

    explicit MainWindow(Sampler *sampler, QWidget *parent = nullptr);
    ~MainWindow() override;

    Tab currentTab() const;
    void setCurrentTab(Tab tab);
    QStringList tabTitles() const;
    QTreeView *table(Tab tab) const;
    SummaryPanel *summary(Tab tab) const;
    QString subtitle() const;
    void setShow(Show show);
    Show show_() const { return m_show; }
    QStringList shownColumns(Tab tab) const;   // titles, from left to right
    void setColumnShown(Tab tab, const QString &id, bool on);
    QMenuBar *menuBar() const { return m_menuBar; }
    void setDockIcon(DockIcon::Mode mode);
    DockMenu *dockMenu() const { return m_dockMenu; }

    bool selectPid(qint64 pid);   // in the current tab's table
    std::optional<qint64> selectedPid() const;   // empty also when several are selected
    void quitSelected();          // toolbar stop button: confirm, then SIGTERM / SIGKILL
    void signalSelected();
    InspectorWindow *inspectSelected();
    InspectorWindow *inspect(qint64 pid);
    SampleWindow *samplePid(qint64 pid);   // nullptr: it has quit
    void showCpuUsage();
    void showCpuHistory();
    void showGpuHistory();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void changeEvent(QEvent *) override;
    void closeEvent(QCloseEvent *) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Table {
        TableView *view = nullptr;
        ProcessFilter *filter = nullptr;
        ProcessModel *model = nullptr;   // nullptr: the interfaces
        QStringList ids;                 // of the columns, for the settings file
    };
    QWidget *buildToolbar();
    void buildMenus();
    void addTable(Tab tab, QAbstractItemModel *model, const QStringList &ids, int shown, const QList<double> &widths, int sortColumn, Qt::SortOrder order);
    void layoutToolbar();
    void refresh();
    void refreshTable();       // only the tab that is seen
    void refreshSummaries();
    void applyTheme();
    void updateActions();
    void fillColumns(QMenu *menu);
    void copyRows();
    void setUpdateInterval(int seconds);
    void openMonitor(QPointer<QWidget> &window, const std::function<QWidget *()> &make);
    void keepMonitorsOnTop();
    // a Golden Gate alert like a sheet: centred under the toolbar, modal; returns the chosen button id
    int runAlert(AlertDialog &dialog);
    void quitPid(qint64 pid);
    void signalFailed(const QString &name, const QString &what, const QString &why);
    void showViewMenu();
    void restoreTable(Tab tab);
    void saveLater();
    void save();
    Qt::Edges edgesAt(const QPoint &windowPos) const;
    const Table &current() const { return m_tables[int(currentTab())]; }

    Sampler *m_sampler;
    std::unique_ptr<QSettings> m_settings;
    QTimer m_saveSoon;
    bool m_built = false;
    Show m_show = Show::Mine;
    InterfaceModel *m_interfaceModel;
    SleepBlockers m_blockers;
    DockIcon *m_dockIcon;
    DockMenu *m_dockMenu = nullptr;
    Table m_tables[5];
    QMenuBar *m_menuBar = nullptr;
    QMenu *m_columnsMenu = nullptr;
    QActionGroup *m_showActions = nullptr, *m_intervalActions = nullptr, *m_dockActions = nullptr;
    QAction *m_inspectAction = nullptr, *m_quitAction = nullptr, *m_signalAction = nullptr, *m_sampleAction = nullptr, *m_deltasAction = nullptr, *m_onTopAction = nullptr;
    QList<QAction *> m_processOnly;   // filters that say nothing about network interfaces
    QWidget *m_toolbar = nullptr;
    TrafficLights *m_lights = nullptr;
    QLabel *m_title = nullptr, *m_subtitle = nullptr;
    QWidget *m_actions = nullptr, *m_menuGroup = nullptr;
    GlyphButton *m_stop = nullptr, *m_info = nullptr, *m_more = nullptr;
    SegmentedControl *m_tabs = nullptr;
    QLineEdit *m_search = nullptr;
    QStackedWidget *m_pages = nullptr, *m_panels = nullptr;
    QList<SummaryPanel *> m_summary;
    bool m_diskData = false, m_netData = false;   // what the graphs show: IO or Data, Packets or Data
    QPointer<QWidget> m_cpuUsage, m_cpuHistory, m_gpuHistory;
};

} // namespace am
