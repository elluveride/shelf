// Table models for the process list (one ProcessModel per tab, each with its tab's columns) and the network
// interface list, plus the proxy that sorts on raw values and applies the search field / "My Processes" filter.
#pragma once

#include "sampler.h"

#include <QAbstractTableModel>
#include <QList>
#include <QSortFilterProxyModel>

#include <optional>

namespace am {

enum Role { SortRole = Qt::UserRole + 1, PidRole, UidRole };

class ProcessModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum class Column { Name, Cpu, CpuTime, Threads, Memory, BytesWritten, BytesRead, Pid, User };

    static QList<Column> cpuColumns();
    static QList<Column> memoryColumns();
    static QList<Column> diskColumns();
    static QString title(Column c);

    explicit ProcessModel(QList<Column> columns, QObject *parent = nullptr);

    // Updates in place by PID (rows of exited processes are removed, new ones appended) so selection and
    // scroll position survive a refresh.
    void setRows(const std::vector<ProcessRow> &rows);
    const QList<Column> &columns() const { return m_columns; }
    int columnOf(Column c) const { return int(m_columns.indexOf(c)); }

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QVariant display(const ProcessRow &r, Column c) const;
    QVariant sortValue(const ProcessRow &r, Column c) const;

    QList<Column> m_columns;
    std::vector<ProcessRow> m_rows;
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
    explicit ProcessFilter(QObject *parent = nullptr);
    void setSearch(const QString &text);              // matches the name column, or a PID typed in full
    void setOnlyUid(std::optional<quint32> uid);       // "My Processes"

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_search;
    std::optional<quint32> m_uid;
};

} // namespace am
