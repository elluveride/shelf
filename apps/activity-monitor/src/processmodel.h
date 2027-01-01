// Table models for the process list (one ProcessModel per tab, each with its tab's columns) and the network
// interface list, plus the proxy that sorts on raw values and applies the search field / "My Processes" filter.
#pragma once

#include "sampler.h"

#include <QAbstractTableModel>
#include <QList>
#include <QSet>
#include <QSortFilterProxyModel>

#include <optional>

namespace am {

enum Role { SortRole = Qt::UserRole + 1, PidRole, UidRole, IconRole, IconKindRole, AppIdRole, DepthRole, ExpandedRole };   // ExpandedRole: invalid = no children

class ProcessModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum class Column { Name, Cpu, CpuTime, Threads, Kind, GpuPercent, GpuTime, Pid, User, Memory, PrivateMemory, SharedMemory, Swapped, BytesWritten, BytesRead,
                        EnergyImpact, PreventingSleep };

    // what each tab shows at first; all(...) adds what else can be chosen
    static QList<Column> cpuColumns();
    static QList<Column> memoryColumns();
    static QList<Column> energyColumns();
    static QList<Column> diskColumns();
    static QList<Column> all(const QList<Column> &first);
    static QString title(Column c);
    static QString note(Column c);          // tool tip of the header: what the number is when the title doesn't say it all
    static QString id(Column c);            // for the settings file
    static bool isText(Column c) { return c == Column::Name || c == Column::User; }

    explicit ProcessModel(QList<Column> columns, QObject *parent = nullptr);

    // Updates in place by PID (rows of exited processes are removed, new ones appended) so selection and
    // scroll position survive a refresh.
    void setRows(const std::vector<ProcessRow> &rows);
    const ProcessRow &row(int i) const { return m_rows[size_t(i)]; }
    const QList<Column> &columns() const { return m_columns; }
    int columnOf(Column c) const { return int(m_columns.indexOf(c)); }

    void setBlockers(const SleepBlockers *b) { m_blockers = b; }
    // View > Show Deltas for Process: its totals count from now on
    void setCountsFromNow(qint64 pid, bool on);
    bool countsFromNow(qint64 pid) const { return m_from.contains(pid); }

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    // what a column sorts by: a number, or for the text columns nothing and compare() goes by the text
    double number(const ProcessRow &r, Column c) const;
    int compare(const ProcessRow &a, const ProcessRow &b, Column c) const;

private:
    QVariant display(const ProcessRow &r, Column c) const;

    QList<Column> m_columns;
    std::vector<ProcessRow> m_rows;
    QHash<qint64, ProcessRow> m_from;
    const SleepBlockers *m_blockers = nullptr;
};

// Network tab: Linux has no per-process network counters in /proc, so the table lists interfaces.
class InterfaceModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum class Column { Name, SentBytes, ReceivedBytes, SentPackets, ReceivedPackets };

    explicit InterfaceModel(QObject *parent = nullptr);
    void setRows(const std::vector<InterfaceRow> &rows);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    std::vector<InterfaceRow> m_rows;
};

class ProcessFilter : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    enum class Show { All, Tree, Mine, System, OtherUsers, Active, Inactive, Gpu, Windowed, Selected };   // View menu

    explicit ProcessFilter(QObject *parent = nullptr);
    void setSearch(const QString &text);              // matches the name column, or a PID typed in full
    void setOnlyUid(std::optional<quint32> uid);      // "My Processes" of somebody
    void setShow(Show show, const QSet<qint64> &selected = {});
    Show show() const { return m_show; }
    void setAppsOnly(bool on);                        // Energy lists apps
    void setExpanded(qint64 pid, bool on);            // Show::Tree
    void update();                                    // after the source got new numbers: one pass for filter and order

    QVariant data(const QModelIndex &index, int role) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    struct Place { int rank = 0, depth = 0; bool parent = false, hidden = false; };
    bool matches(const ProcessRow &r) const;
    void plant();   // the tree's order
    const ProcessModel *processes() const { return qobject_cast<const ProcessModel *>(sourceModel()); }

    QString m_search;
    std::optional<quint32> m_uid;
    Show m_show = Show::All;
    bool m_appsOnly = false;
    QSet<qint64> m_selected, m_collapsed;
    QHash<qint64, Place> m_places;
};

} // namespace am
