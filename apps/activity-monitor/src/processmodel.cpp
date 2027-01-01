#include "processmodel.h"

#include "format.h"

#include <QHash>

#include <algorithm>
#include <unistd.h>

namespace am {

namespace {
constexpr auto kNumeric = Qt::AlignRight | Qt::AlignVCenter;
constexpr auto kText = Qt::AlignLeft | Qt::AlignVCenter;
const QString kNoValue = QStringLiteral("\u2013");   // en dash: no sample yet / not readable
} // namespace

// ---------------------------------------------------------------- ProcessModel
QList<ProcessModel::Column> ProcessModel::cpuColumns()
{
    // macOS has Idle Wake Ups after Threads. Linux counts them for nobody but root (SPEC-activity-monitor.md), so there is no such column
    return {Column::Name, Column::Cpu, Column::CpuTime, Column::Threads, Column::Kind, Column::GpuPercent, Column::GpuTime, Column::Pid};
}

QList<ProcessModel::Column> ProcessModel::memoryColumns()
{
    return {Column::Name, Column::Memory, Column::Threads, Column::Pid, Column::User};   // macOS: Ports too, which are Mach's
}

QList<ProcessModel::Column> ProcessModel::energyColumns()
{
    return {Column::Name, Column::EnergyImpact, Column::PreventingSleep, Column::User};
}

QList<ProcessModel::Column> ProcessModel::diskColumns()
{
    return {Column::Name, Column::BytesWritten, Column::BytesRead, Column::Pid, Column::User};
}

QList<ProcessModel::Column> ProcessModel::all(const QList<Column> &first)
{
    QList<Column> out = first;
    const bool energy = first.contains(Column::EnergyImpact);
    for (const Column c : {Column::Cpu, Column::CpuTime, Column::Threads, Column::Kind, Column::GpuPercent, Column::GpuTime, Column::Pid, Column::User, Column::Memory,
                           Column::PrivateMemory, Column::SharedMemory, Column::Swapped, Column::BytesWritten, Column::BytesRead, Column::PreventingSleep})
        if (!out.contains(c) && (c != Column::PreventingSleep || energy))
            out << c;
    return out;
}

QString ProcessModel::title(Column c)
{
    switch (c) {
    case Column::Name: return QStringLiteral("Process Name");
    case Column::Cpu: return QStringLiteral("% CPU");
    case Column::CpuTime: return QStringLiteral("CPU Time");
    case Column::Threads: return QStringLiteral("Threads");
    case Column::Kind: return QStringLiteral("Kind");
    case Column::GpuPercent: return QStringLiteral("% GPU");
    case Column::GpuTime: return QStringLiteral("GPU Time");
    case Column::Memory: return QStringLiteral("Memory");
    case Column::PrivateMemory: return QStringLiteral("Private Mem");
    case Column::SharedMemory: return QStringLiteral("Shared Mem");
    case Column::Swapped: return QStringLiteral("Swapped");
    case Column::BytesWritten: return QStringLiteral("Bytes Written");
    case Column::BytesRead: return QStringLiteral("Bytes Read");
    case Column::EnergyImpact: return QStringLiteral("Energy Impact");
    case Column::PreventingSleep: return QStringLiteral("Preventing Sleep");
    case Column::Pid: return QStringLiteral("PID");
    case Column::User: return QStringLiteral("User");
    }
    return {};
}

QString ProcessModel::id(Column c)
{
    static const char *const ids[] = {"name", "cpu", "cpuTime", "threads", "kind", "gpu", "gpuTime", "pid", "user", "memory", "private", "shared", "swapped", "written", "read",
                                      "energy", "sleep"};
    return QString::fromLatin1(ids[int(c)]);
}

QString ProcessModel::note(Column c)
{
    switch (c) {
    case Column::Cpu: return QStringLiteral("Of one processor core: a program that keeps two of them busy shows 200");
    case Column::Kind: return QStringLiteral("What the program is made for. Shown for your own processes");
    case Column::GpuPercent:
    case Column::GpuTime: return QStringLiteral("Only some graphics drivers say what each program uses");
    case Column::Memory: return QStringLiteral("Memory in use, with what the process shares with others");
    case Column::Swapped: return QStringLiteral("Memory moved to the disk or compressed");
    case Column::BytesWritten:
    case Column::BytesRead: return QStringLiteral("Since the process started. Shown for your own processes");
    case Column::EnergyImpact: return QStringLiteral("Linux has no energy figures for single processes");
    case Column::PreventingSleep: return QStringLiteral("Programs that asked the system not to sleep");
    default: return {};
    }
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

void ProcessModel::setCountsFromNow(qint64 pid, bool on)
{
    m_from.remove(pid);
    if (on)
        for (const ProcessRow &r : m_rows)
            if (r.pid == pid)
                m_from.insert(pid, r);
    if (!m_rows.empty())
        Q_EMIT dataChanged(index(0, 0), index(int(m_rows.size()) - 1, columnCount() - 1));
}

double ProcessModel::number(const ProcessRow &r, Column c) const
{
    // totals of a process whose deltas are shown count from its mark
    const auto from = m_from.isEmpty() ? m_from.constEnd() : m_from.constFind(r.pid);
    const ProcessRow *base = from != m_from.constEnd() && from->startTicks == r.startTicks ? &*from : nullptr;
    const auto since = [](double now, double then) { return std::max(0.0, now - then); };
    switch (c) {
    case Column::Cpu: return r.cpuPercent;
    case Column::CpuTime: return base ? since(r.cpuSeconds, base->cpuSeconds) : r.cpuSeconds;
    case Column::Threads: return r.threads;
    case Column::GpuPercent: return r.gpu ? r.gpu->percent.value_or(-1) : -1;
    case Column::GpuTime: {
        const double s = r.gpu ? r.gpu->seconds.value_or(-1) : -1;
        return base && base->gpu && s >= 0 ? since(s, base->gpu->seconds.value_or(0)) : s;
    }
    case Column::Memory: return double(r.memoryBytes);
    case Column::PrivateMemory: return double(r.privateBytes);
    case Column::SharedMemory: return double(r.sharedBytes);
    case Column::Swapped: return double(r.swapBytes);
    case Column::BytesWritten: return !r.io ? -1 : base && base->io ? since(double(r.io->writeBytes), double(base->io->writeBytes)) : double(r.io->writeBytes);
    case Column::BytesRead: return !r.io ? -1 : base && base->io ? since(double(r.io->readBytes), double(base->io->readBytes)) : double(r.io->readBytes);
    case Column::Pid: return double(r.pid);
    case Column::PreventingSleep: return m_blockers && m_blockers->blockers().contains(r.pid) ? 1 : 0;
    case Column::EnergyImpact:
    case Column::Name:
    case Column::Kind:
    case Column::User: break;
    }
    return 0;
}

int ProcessModel::compare(const ProcessRow &a, const ProcessRow &b, Column c) const
{
    switch (c) {
    case Column::Name: return a.name.compare(b.name, Qt::CaseInsensitive);
    case Column::Kind: return a.kind.compare(b.kind, Qt::CaseInsensitive);
    case Column::User: return a.user.compare(b.user, Qt::CaseInsensitive);
    default: break;
    }
    const double x = number(a, c), y = number(b, c);
    return x < y ? -1 : x > y ? 1 : 0;
}

QVariant ProcessModel::display(const ProcessRow &r, Column c) const
{
    const double n = isText(c) ? 0 : number(r, c);
    switch (c) {
    case Column::Name: return r.name;
    case Column::User: return r.user;
    case Column::Kind: return r.kind.isEmpty() ? kNoValue : r.kind;
    case Column::Cpu:
    case Column::GpuPercent: return n < 0 ? kNoValue : formatPercentColumn(n);
    case Column::CpuTime:
    case Column::GpuTime: return n < 0 ? kNoValue : formatCpuTime(n);
    case Column::Threads: return QString::number(r.threads);
    case Column::Pid: return QString::number(r.pid);
    case Column::EnergyImpact: return kNoValue;
    case Column::PreventingSleep: return n > 0 ? QStringLiteral("Yes") : m_blockers && m_blockers->known() ? QStringLiteral("No") : kNoValue;
    default: return n < 0 ? kNoValue : formatBytes(quint64(n));
    }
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
        return QVariant::fromValue(Qt::Alignment(isText(c) ? kText : kNumeric));
    case Qt::ToolTipRole:
        if (c == Column::PreventingSleep && m_blockers)
            return m_blockers->blockers().value(r.pid);
        return c == Column::Name ? QVariant(r.name == r.program ? r.name : r.name + QStringLiteral(" (") + r.program + u')') : QVariant();
    case SortRole: return isText(c) || c == Column::Kind ? QVariant(display(r, c).toString().toLower()) : QVariant(number(r, c));
    case PidRole: return r.pid;
    case UidRole: return r.uid;
    case IconRole: return r.app.iconName;
    case AppIdRole: return r.app.appId;
    case IconKindRole: return int(r.app.icon);
    default: return {};
    }
}

QVariant ProcessModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || section < 0 || section >= int(m_columns.size()))
        return {};
    const Column c = m_columns[section];
    if (role == Qt::DisplayRole)   // the Energy tab lists apps
        return c == Column::Name && m_columns.contains(Column::EnergyImpact) ? QStringLiteral("App Name") : title(c);
    if (role == Qt::ToolTipRole)
        return note(c);
    if (role == Qt::TextAlignmentRole)
        return QVariant::fromValue(Qt::Alignment(isText(c) ? kText : kNumeric));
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
    setDynamicSortFilter(false);   // update() does it once for all rows, instead of a search for the place of each
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void ProcessFilter::setSearch(const QString &text)
{
    beginFilterChange();
    m_search = text.trimmed();
    plant();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
    update();
}

void ProcessFilter::setOnlyUid(std::optional<quint32> uid)
{
    beginFilterChange();
    m_uid = uid;
    plant();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
    update();
}

void ProcessFilter::setShow(Show show, const QSet<qint64> &selected)
{
    m_show = show;
    m_selected = selected;
    setOnlyUid(show == Show::Mine ? std::optional<quint32>(getuid()) : std::nullopt);
}

void ProcessFilter::setAppsOnly(bool on)
{
    m_appsOnly = on;
    update();
}

void ProcessFilter::setExpanded(qint64 pid, bool on)
{
    if (on)
        m_collapsed.remove(pid);
    else
        m_collapsed.insert(pid);
    update();
}

void ProcessFilter::update()
{
    plant();
    invalidate();
}

void ProcessFilter::sort(int column, Qt::SortOrder order)
{
    // plant() goes by the new column, which the base class only knows after its own sort
    QSortFilterProxyModel::sort(column, order);
    if (m_show == Show::Tree)
        update();
}

// Children under their parents, brothers in the chosen order. A process whose parent isn't shown stands at the edge.
void ProcessFilter::plant()
{
    m_places.clear();
    const ProcessModel *model = processes();
    if (m_show != Show::Tree || !model)
        return;
    QHash<qint64, int> rows;
    for (int i = 0; i < model->rowCount(); ++i)
        if (matches(model->row(i)))
            rows.insert(model->row(i).pid, i);
    QHash<qint64, std::vector<int>> children;
    std::vector<int> top;
    for (auto it = rows.cbegin(); it != rows.cend(); ++it) {
        const ProcessRow &r = model->row(it.value());
        r.ppid != r.pid && rows.contains(r.ppid) ? children[r.ppid].push_back(it.value()) : top.push_back(it.value());
    }
    const ProcessModel::Column column = model->columns().value(std::max(0, sortColumn()));
    const auto order = [&](std::vector<int> &list) {
        std::ranges::sort(list, [&](int a, int b) {
            const int c = model->compare(model->row(a), model->row(b), column);
            return c ? (sortOrder() == Qt::DescendingOrder ? c > 0 : c < 0) : model->row(a).pid < model->row(b).pid;
        });
    };
    order(top);
    int rank = 0;
    struct Step { int row, depth; bool hidden; };
    std::vector<Step> todo;
    for (auto it = top.rbegin(); it != top.rend(); ++it)
        todo.push_back({*it, 0, false});
    while (!todo.empty()) {
        const Step s = todo.back();
        todo.pop_back();
        const qint64 pid = model->row(s.row).pid;
        const auto kids = children.find(pid);
        m_places.insert(pid, {rank++, s.depth, kids != children.end(), s.hidden});
        if (kids == children.end())
            continue;
        order(*kids);
        for (auto it = kids->rbegin(); it != kids->rend(); ++it)
            todo.push_back({*it, s.depth + 1, s.hidden || m_collapsed.contains(pid)});
    }
}

QVariant ProcessFilter::data(const QModelIndex &index, int role) const
{
    if (role != DepthRole && role != ExpandedRole)
        return QSortFilterProxyModel::data(index, role);
    if (m_show != Show::Tree || index.column() != 0)
        return {};
    const qint64 pid = QSortFilterProxyModel::data(index, PidRole).toLongLong();
    const Place p = m_places.value(pid);
    if (role == DepthRole)
        return p.depth;
    return p.parent ? QVariant(!m_collapsed.contains(pid)) : QVariant();
}

bool ProcessFilter::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const ProcessModel *model = processes();
    if (!model)
        return QSortFilterProxyModel::lessThan(left, right);
    const ProcessRow &a = model->row(left.row()), &b = model->row(right.row());
    if (m_show == Show::Tree) {
        const int x = m_places.value(a.pid).rank, y = m_places.value(b.pid).rank;
        return sortOrder() == Qt::DescendingOrder ? x > y : x < y;   // the tree is in order already; the base class turns it round
    }
    if (const int c = model->compare(a, b, model->columns()[left.column()]))
        return c < 0;
    return sortOrder() == Qt::DescendingOrder ? a.pid > b.pid : a.pid < b.pid;   // equal ones keep their places
}

bool ProcessFilter::matches(const ProcessRow &r) const
{
    if ((m_uid && r.uid != *m_uid) || (m_appsOnly && r.app.icon != ProcessIcon::App))
        return false;
    constexpr quint32 kFirstPerson = 1000, kNobody = 65534;   // below: accounts of the system
    const bool active = r.state == 'R' || r.state == 'D' || r.cpuPercent > 0;
    switch (m_show) {
    case Show::System:
        if (r.uid >= kFirstPerson && r.uid != kNobody)
            return false;
        break;
    case Show::OtherUsers:
        if (r.uid == 0 || r.uid == getuid())
            return false;
        break;
    case Show::Active:
        if (!active)
            return false;
        break;
    case Show::Inactive:
        if (active)
            return false;
        break;
    case Show::Gpu:
        if (!r.gpu || r.gpu->seconds.value_or(0) + r.gpu->percent.value_or(0) <= 0)
            return false;
        break;
    case Show::Windowed:
        if (r.app.icon != ProcessIcon::App)
            return false;
        break;
    case Show::Selected:
        if (!m_selected.contains(r.pid))
            return false;
        break;
    case Show::All:
    case Show::Tree:
    case Show::Mine: break;
    }
    return m_search.isEmpty() || r.name.contains(m_search, Qt::CaseInsensitive) || r.program.contains(m_search, Qt::CaseInsensitive) || QString::number(r.pid) == m_search;
}

bool ProcessFilter::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (const ProcessModel *model = processes()) {
        const ProcessRow &r = model->row(sourceRow);
        if (m_show == Show::Tree) {
            const auto p = m_places.constFind(r.pid);
            return p != m_places.constEnd() && !p->hidden;
        }
        return matches(r);
    }
    return m_search.isEmpty() || sourceModel()->index(sourceRow, 0, sourceParent).data().toString().contains(m_search, Qt::CaseInsensitive);
}

} // namespace am
