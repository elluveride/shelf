#include "processmodel.h"

#include "format.h"

#include <QHash>

namespace am {

namespace {
constexpr auto kNumeric = Qt::AlignRight | Qt::AlignVCenter;
constexpr auto kText = Qt::AlignLeft | Qt::AlignVCenter;
const QString kNoValue = QStringLiteral("\u2013");   // en dash: no sample yet / not readable
} // namespace

// ---------------------------------------------------------------- ProcessModel
QList<ProcessModel::Column> ProcessModel::cpuColumns()
{
    // macOS also shows Idle Wake Ups, Kind, % GPU and GPU Time: Linux /proc has no honest source for them
    return {Column::Name, Column::Cpu, Column::CpuTime, Column::Threads, Column::Pid, Column::User};
}

QList<ProcessModel::Column> ProcessModel::memoryColumns()
{
    return {Column::Name, Column::Memory, Column::Threads, Column::Pid, Column::User};
}

QList<ProcessModel::Column> ProcessModel::diskColumns()
{
    return {Column::Name, Column::BytesWritten, Column::BytesRead, Column::Pid, Column::User};
}

QString ProcessModel::title(Column c)
{
    switch (c) {
    case Column::Name: return QStringLiteral("Process Name");
    case Column::Cpu: return QStringLiteral("% CPU");
    case Column::CpuTime: return QStringLiteral("CPU Time");
    case Column::Threads: return QStringLiteral("Threads");
    case Column::Memory: return QStringLiteral("Memory");
    case Column::BytesWritten: return QStringLiteral("Bytes Written");
    case Column::BytesRead: return QStringLiteral("Bytes Read");
    case Column::Pid: return QStringLiteral("PID");
    case Column::User: return QStringLiteral("User");
    }
    return {};
}

ProcessModel::ProcessModel(QList<Column> columns, QObject *parent)
    : QAbstractTableModel(parent)
    , m_columns(std::move(columns))
{
}

void ProcessModel::setRows(const std::vector<ProcessRow> &rows)
{
    QHash<qint64, const ProcessRow *> incoming;
    for (const auto &r : rows)
        incoming.insert(r.pid, &r);

    // 1. drop exited processes (from the back so row numbers stay valid)
    for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
        if (incoming.contains(m_rows[size_t(i)].pid))
            continue;
        beginRemoveRows({}, i, i);
        m_rows.erase(m_rows.begin() + i);
        endRemoveRows();
    }
    // 2. refresh the survivors in place
    QHash<qint64, int> known;
    for (int i = 0; i < int(m_rows.size()); ++i) {
        m_rows[size_t(i)] = *incoming.value(m_rows[size_t(i)].pid);
        known.insert(m_rows[size_t(i)].pid, i);
    }
    if (!m_rows.empty())
        Q_EMIT dataChanged(index(0, 0), index(int(m_rows.size()) - 1, columnCount() - 1));
    // 3. append new processes
    std::vector<ProcessRow> added;
    for (const auto &r : rows)
        if (!known.contains(r.pid))
            added.push_back(r);
    if (!added.empty()) {
        beginInsertRows({}, int(m_rows.size()), int(m_rows.size() + added.size()) - 1);
        m_rows.insert(m_rows.end(), added.begin(), added.end());
        endInsertRows();
    }
}

int ProcessModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

int ProcessModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_columns.size());
}

QVariant ProcessModel::display(const ProcessRow &r, Column c) const
{
    switch (c) {
    case Column::Name: return r.name;
    case Column::Cpu: return r.cpuPercent < 0 ? kNoValue : formatPercentColumn(r.cpuPercent);
    case Column::CpuTime: return formatCpuTime(r.cpuSeconds);
    case Column::Threads: return QString::number(r.threads);
    case Column::Memory: return formatBytes(r.memoryBytes);
    case Column::BytesWritten: return r.io ? formatBytes(r.io->writeBytes) : kNoValue;
    case Column::BytesRead: return r.io ? formatBytes(r.io->readBytes) : kNoValue;
    case Column::Pid: return QString::number(r.pid);
    case Column::User: return r.user;
    }
    return {};
}

QVariant ProcessModel::sortValue(const ProcessRow &r, Column c) const
{
    switch (c) {
    case Column::Name: return r.name.toLower();
    case Column::Cpu: return r.cpuPercent;
    case Column::CpuTime: return r.cpuSeconds;
    case Column::Threads: return r.threads;
    case Column::Memory: return qulonglong(r.memoryBytes);
    case Column::BytesWritten: return r.io ? double(r.io->writeBytes) : -1.0;
    case Column::BytesRead: return r.io ? double(r.io->readBytes) : -1.0;
    case Column::Pid: return r.pid;
    case Column::User: return r.user.toLower();
    }
    return {};
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= int(m_rows.size()) || index.column() >= int(m_columns.size()))
        return {};
    const ProcessRow &r = m_rows[size_t(index.row())];
    const Column c = m_columns[index.column()];
    switch (role) {
    case Qt::DisplayRole: return display(r, c);
    case Qt::TextAlignmentRole:
        return QVariant::fromValue(Qt::Alignment(c == Column::Name || c == Column::User ? kText : kNumeric));
    case Qt::ToolTipRole: return c == Column::Name ? QVariant(r.name) : QVariant();
    case SortRole: return sortValue(r, c);
    case PidRole: return r.pid;
    case UidRole: return r.uid;
    default: return {};
    }
}

QVariant ProcessModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || section < 0 || section >= int(m_columns.size()))
        return {};
    const Column c = m_columns[section];
    if (role == Qt::DisplayRole)
        return title(c);
    if (role == Qt::TextAlignmentRole)
        return QVariant::fromValue(Qt::Alignment(c == Column::Name || c == Column::User ? kText : kNumeric));
    return {};
}

// ---------------------------------------------------------------- InterfaceModel
InterfaceModel::InterfaceModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void InterfaceModel::setRows(const std::vector<InterfaceRow> &rows)
{
    // interfaces rarely change: refresh in place when the set is the same, reset otherwise
    bool same = rows.size() == m_rows.size();
    for (size_t i = 0; same && i < rows.size(); ++i)
        same = rows[i].name == m_rows[i].name;
    if (same) {
        m_rows = rows;
        if (!m_rows.empty())
            Q_EMIT dataChanged(index(0, 0), index(int(m_rows.size()) - 1, columnCount() - 1));
        return;
    }
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

int InterfaceModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

int InterfaceModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 5;
}

QVariant InterfaceModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= int(m_rows.size()))
        return {};
    const InterfaceRow &r = m_rows[size_t(index.row())];
    const auto c = Column(index.column());
    if (role == Qt::TextAlignmentRole)
        return QVariant::fromValue(Qt::Alignment(c == Column::Name ? kText : kNumeric));
    if (role != Qt::DisplayRole && role != SortRole)
        return {};
    const bool sort = role == SortRole;
    switch (c) {
    case Column::Name: return r.name;
    case Column::SentBytes: return sort ? QVariant(qulonglong(r.totals.writeBytes)) : QVariant(formatBytes(r.totals.writeBytes));
    case Column::ReceivedBytes: return sort ? QVariant(qulonglong(r.totals.readBytes)) : QVariant(formatBytes(r.totals.readBytes));
    case Column::SentPackets: return sort ? QVariant(qulonglong(r.totals.writeOps)) : QVariant(formatCount(r.totals.writeOps));
    case Column::ReceivedPackets: return sort ? QVariant(qulonglong(r.totals.readOps)) : QVariant(formatCount(r.totals.readOps));
    }
    return {};
}

QVariant InterfaceModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return {};
    if (role == Qt::TextAlignmentRole)
        return QVariant::fromValue(Qt::Alignment(section == 0 ? kText : kNumeric));
    if (role != Qt::DisplayRole)
        return {};
    static const char *const titles[] = {"Interface", "Sent Bytes", "Rcvd Bytes", "Sent Packets", "Rcvd Packets"};
    return section >= 0 && section < 5 ? QString::fromLatin1(titles[section]) : QString();
}

// ---------------------------------------------------------------- ProcessFilter
ProcessFilter::ProcessFilter(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setSortRole(SortRole);
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void ProcessFilter::setSearch(const QString &text)
{
    beginFilterChange();
    m_search = text.trimmed();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

void ProcessFilter::setOnlyUid(std::optional<quint32> uid)
{
    beginFilterChange();
    m_uid = uid;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

bool ProcessFilter::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex first = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_uid) {
        const QVariant uid = first.data(UidRole);
        if (uid.isValid() && uid.toUInt() != *m_uid)
            return false;
    }
    if (m_search.isEmpty())
        return true;
    if (first.data(Qt::DisplayRole).toString().contains(m_search, Qt::CaseInsensitive))
        return true;
    const QVariant pid = first.data(PidRole);
    return pid.isValid() && QString::number(pid.toLongLong()) == m_search;
}

} // namespace am
