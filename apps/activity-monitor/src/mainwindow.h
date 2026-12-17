// The Activity Monitor window: unified toolbar (traffic lights, title + filter subtitle, stop / info / view-menu
// buttons, CPU | Memory | Energy | Disk | Network segmented control, search), the per-tab table and the per-tab
// summary panel at the bottom. Frameless so the toolbar can sit in the title band, as on macOS.
#pragma once

#include "processmodel.h"

#include <QPointer>
#include <QWidget>

#include <optional>

class QLabel;
class QLineEdit;
class QStackedWidget;
class QTreeView;

namespace am {

class AlertDialog;
class GlyphButton;
class GpuHistoryWindow;
class InspectorWindow;
class SegmentedControl;
class SummaryPanel;
class TableView;
class TrafficLights;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    enum class Tab { Cpu, Memory, Energy, Disk, Network };
    enum class Filter { AllProcesses, MyProcesses };

    explicit MainWindow(Sampler *sampler, QWidget *parent = nullptr);

    Tab currentTab() const;
    void setCurrentTab(Tab tab);
    QStringList tabTitles() const;
    QTreeView *table(Tab tab) const;   // nullptr for Energy
    SummaryPanel *summary(Tab tab) const;
    QString subtitle() const;
    void setFilter(Filter filter);

    bool selectPid(qint64 pid);   // in the current tab's table
    std::optional<qint64> selectedPid() const;
    void quitSelected();          // toolbar stop button: confirm, then SIGTERM / SIGKILL
    InspectorWindow *inspectSelected();
    void showGpuHistory();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *buildToolbar();
    QWidget *buildEnergyPage();
    TableView *addTable(QAbstractItemModel *model, ProcessFilter *filter, const QList<double> &widths, int sortColumn,
                        Qt::SortOrder order);
    void layoutToolbar();
    void refresh();
    void refreshSummaries();
    void applyTheme();
    void updateActions();
    void quitPid(qint64 pid);
    // a Golden Gate alert like a sheet: centred under the toolbar, modal; returns the chosen button id
    int runAlert(AlertDialog &dialog);
    void showViewMenu();
    Qt::Edges edgesAt(const QPoint &windowPos) const;

    Sampler *m_sampler;
    Filter m_filter = Filter::AllProcesses;
    ProcessModel *m_cpuModel, *m_memoryModel, *m_diskModel;
    InterfaceModel *m_interfaceModel;
    QList<ProcessFilter *> m_filters;
    QWidget *m_toolbar = nullptr;
    TrafficLights *m_lights = nullptr;
    QLabel *m_title = nullptr, *m_subtitle = nullptr;
    QWidget *m_actions = nullptr, *m_menuGroup = nullptr;
    GlyphButton *m_stop = nullptr, *m_info = nullptr, *m_more = nullptr;
    SegmentedControl *m_tabs = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_energyLabel = nullptr;
    QStackedWidget *m_pages = nullptr, *m_panels = nullptr;
    QList<TableView *> m_tables;   // per Tab; nullptr for Energy
    QList<SummaryPanel *> m_summary;
    QPointer<GpuHistoryWindow> m_gpuWindow;
};

} // namespace am
