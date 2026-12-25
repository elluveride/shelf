#include "widgets.h"
#include <QJSValue>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <climits>

using namespace Qt::StringLiterals;

namespace {

QString defaultFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/widgets.json"_s;
}

struct Kind {
    const char *kind, *name, *description;
    QStringList sizes;
    bool editable = false;   // has an Edit "<name>" sheet (macOS widget configuration)
};

const QList<Kind> &kindList()
{
    // Gallery order = macOS's alphabetical sidebar. Weather = Open-Meteo for a city the user picks (WeatherService).
    static const QList<Kind> k = {
        {"batteries", "Batteries", "Check the battery level of this computer and connected devices.",
         {u"small"_s, u"medium"_s, u"large"_s}},
        {"calendar", "Calendar", "See the month at a glance.", {u"small"_s, u"medium"_s, u"large"_s}},
        {"clock", "Clock", "See the time on an analog clock.", {u"small"_s, u"medium"_s}},
        {"notes", "Notes", "Keep a note on your desktop.", {u"small"_s, u"medium"_s, u"large"_s}, true},
        {"nowplaying", "Now Playing", "See and control what's playing in your music or video app.",
         {u"small"_s, u"medium"_s}},
        {"photos", "Photos", "See a featured photo from your Pictures folder.",
         {u"small"_s, u"medium"_s, u"large"_s, u"xlarge"_s}},
        {"system", "System", "Keep an eye on processor, memory and battery.", {u"small"_s, u"medium"_s}},
        {"weather", "Weather", "See the current weather conditions and forecast for a location.",
         {u"small"_s, u"medium"_s, u"large"_s}, true},
        {"worldclock", "World Clock", "See the time in cities around the world.",
         {u"small"_s, u"medium"_s, u"large"_s}, true},
    };
    return k;
}

const Kind *findKind(const QString &kind)
{
    for (const Kind &k : kindList())
        if (kind == QLatin1String(k.kind))
            return &k;
    return nullptr;
}

} // namespace

WidgetsModel::WidgetsModel(QObject *parent)
    : WidgetsModel(defaultFile(), parent)
{
}

WidgetsModel::WidgetsModel(const QString &file, QObject *parent)
    : QAbstractListModel(parent), m_file(file)
{
    load();
}

WidgetsModel *WidgetsModel::create(QQmlEngine *, QJSEngine *)
{
    static WidgetsModel *instance = new WidgetsModel(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QSize WidgetsModel::cells(const QString &size)
{
    if (size == u"small"_s) return {1, 1};
    if (size == u"medium"_s) return {2, 1};
    if (size == u"large"_s) return {2, 2};
    if (size == u"xlarge"_s) return {4, 2};
    return {};
}

QVariantList WidgetsModel::catalog()
{
    QVariantList out;
    for (const Kind &k : kindList())
        out.append(QVariantMap{{u"kind"_s, QString::fromLatin1(k.kind)}, {u"name"_s, QString::fromLatin1(k.name)},
                               {u"description"_s, QString::fromLatin1(k.description)}, {u"sizes"_s, k.sizes},
                               {u"editable"_s, k.editable}});
    return out;
}

QStringList WidgetsModel::sizesFor(const QString &kind) const
{
    const Kind *k = findKind(kind);
    return k ? k->sizes : QStringList();
}

int WidgetsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant WidgetsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const Widget &w = m_items.at(index.row());
    switch (role) {
    case UidRole: return w.uid;
    case KindRole: return w.kind;
    case SizeRole: return w.size;
    case PlaceRole: return w.place;
    case ColRole: return w.col;
    case RowRole: return w.row;
    case OrderRole: return w.order;
    case ColsRole: return cells(w.size).width();
    case RowsRole: return cells(w.size).height();
    case ConfigRole: return w.config;
    }
    return {};
}

QHash<int, QByteArray> WidgetsModel::roleNames() const
{
    return {{UidRole, "uid"}, {KindRole, "kind"}, {SizeRole, "size"}, {PlaceRole, "place"}, {ColRole, "col"},
            {RowRole, "row"}, {OrderRole, "order"}, {ColsRole, "cols"}, {RowsRole, "rows"}, {ConfigRole, "config"}};
}

void WidgetsModel::setEditing(bool on)
{
    if (on == m_editing)
        return;
    m_editing = on;
    // macOS moves windows away while editing desktop widgets: the shell reveals the desktop on editingChanged
    // (ShellState.setDesktopRevealed). Not KWin's Show Desktop: it hides Shelf's own surfaces too and ends as soon
    // as the gallery maps (kwin/effects/glass/desktopreveal.h).
    Q_EMIT editingChanged();
}

void WidgetsModel::openEditor(const QString &place)
{
    const QString p = place == u"nc"_s ? place : u"desktop"_s;
    if (p != m_editPlace && m_editing) {
        m_editPlace = p;
        Q_EMIT editingChanged();
        return;
    }
    m_editPlace = p;
    setEditing(true);
}

void WidgetsModel::setGridColumns(int c)
{
    c = std::max(c, 4);
    if (c != m_cols) { m_cols = c; Q_EMIT gridChanged(); }
}

void WidgetsModel::setGridRows(int r)
{
    r = std::max(r, 2);
    if (r != m_rows) { m_rows = r; Q_EMIT gridChanged(); }
}

int WidgetsModel::indexOf(int uid) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).uid == uid)
            return i;
    return -1;
}

QRect WidgetsModel::rectOf(const Widget &w) const
{
    return QRect(QPoint(w.col, w.row), cells(w.size));
}

bool WidgetsModel::collides(const QRect &r, int ignoreUid) const
{
    for (const Widget &w : m_items)
        if (w.place == u"desktop"_s && w.uid != ignoreUid && rectOf(w).intersects(r))
            return true;
    return false;
}

QPoint WidgetsModel::freeSpot(int w, int h, int col, int row, int ignoreUid) const
{
    const int maxC = m_cols - w, maxR = m_rows - h;
    if (w <= 0 || h <= 0 || maxC < 0 || maxR < 0)
        return {-1, -1};
    if (col < 0 || row < 0) {   // reading order: rows top to bottom, left to right
        for (int r = 0; r <= maxR; ++r)
            for (int c = 0; c <= maxC; ++c)
                if (!collides(QRect(c, r, w, h), ignoreUid))
                    return {c, r};
        return {-1, -1};
    }
    col = std::clamp(col, 0, maxC);
    row = std::clamp(row, 0, maxR);
    QPoint best(-1, -1);
    int bestD = INT_MAX;
    for (int r = 0; r <= maxR; ++r)
        for (int c = 0; c <= maxC; ++c) {
            const int d = (c - col) * (c - col) + (r - row) * (r - row);
            if (d < bestD && !collides(QRect(c, r, w, h), ignoreUid)) {
                bestD = d;
                best = {c, r};
            }
        }
    return best;
}

void WidgetsModel::renumberNc()
{
    QVector<Widget *> nc;
    for (Widget &w : m_items)
        if (w.place == u"nc"_s)
            nc.append(&w);
    std::stable_sort(nc.begin(), nc.end(), [](Widget *a, Widget *b) { return a->order < b->order; });
    for (int i = 0; i < nc.size(); ++i)
        nc[i]->order = i;
}

int WidgetsModel::add(const QString &kind, const QString &sizeIn, const QString &place, int col, int row)
{
    const Kind *k = findKind(kind);
    if (!k || (place != u"desktop"_s && place != u"nc"_s))
        return -1;
    QString size = sizeIn.isEmpty() ? k->sizes.first() : sizeIn;
    if (!k->sizes.contains(size) || (place == u"nc"_s && size == u"xlarge"_s))
        return -1;
    Widget w;
    w.uid = m_nextUid++;
    w.kind = kind;
    w.size = size;
    w.place = place;
    if (place == u"desktop"_s) {
        const QSize c = cells(size);
        const QPoint p = freeSpot(c.width(), c.height(), col, row);
        if (p.x() < 0)
            return -1;
        w.col = p.x();
        w.row = p.y();
    } else {
        w.order = INT_MAX;   // append
    }
    beginInsertRows({}, int(m_items.size()), int(m_items.size()));
    m_items.append(w);
    renumberNc();
    endInsertRows();
    if (place == u"nc"_s) {
        const QModelIndex i = index(int(m_items.size()) - 1);
        Q_EMIT dataChanged(i, i, {OrderRole});
    }
    touched();
    return w.uid;
}

void WidgetsModel::requestRemove(int uid)
{
    if (indexOf(uid) < 0)
        return;
    QTimer::singleShot(1000, this, [this, uid] { remove(uid); });
    Q_EMIT removeRequested(uid);
}

bool WidgetsModel::remove(int uid)
{
    const int i = indexOf(uid);
    if (i < 0)
        return false;
    if (uid == m_configuring)
        endConfigure();
    beginRemoveRows({}, i, i);
    m_items.removeAt(i);
    renumberNc();
    endRemoveRows();
    if (!m_items.isEmpty())
        Q_EMIT dataChanged(index(0), index(int(m_items.size()) - 1), {OrderRole});
    touched();
    return true;
}

bool WidgetsModel::resize(int uid, const QString &size)
{
    const int i = indexOf(uid);
    if (i < 0)
        return false;
    Widget &w = m_items[i];
    if (w.size == size || !sizesFor(w.kind).contains(size) || (w.place == u"nc"_s && size == u"xlarge"_s))
        return false;
    if (w.place == u"desktop"_s) {
        const QSize c = cells(size);
        const QPoint p = freeSpot(c.width(), c.height(), w.col, w.row, uid);
        if (p.x() < 0)
            return false;
        w.col = p.x();
        w.row = p.y();
    }
    w.size = size;
    Q_EMIT dataChanged(index(i), index(i), {SizeRole, ColRole, RowRole, ColsRole, RowsRole});
    touched();
    return true;
}

bool WidgetsModel::move(int uid, int col, int row)
{
    const int i = indexOf(uid);
    if (i < 0 || m_items.at(i).place != u"desktop"_s)
        return false;
    Widget &w = m_items[i];
    const QSize c = cells(w.size);
    const QPoint p = freeSpot(c.width(), c.height(), col, row, uid);
    if (p.x() < 0 || p == QPoint(w.col, w.row))
        return false;
    w.col = p.x();
    w.row = p.y();
    Q_EMIT dataChanged(index(i), index(i), {ColRole, RowRole});
    touched();
    return true;
}

bool WidgetsModel::reorder(int uid, int toIndex)
{
    const int i = indexOf(uid);
    if (i < 0 || m_items.at(i).place != u"nc"_s)
        return false;
    QVector<int> order;   // uids in NC order
    for (const QVariant &v : ncWidgets())
        order.append(v.toMap().value(u"uid"_s).toInt());
    const int from = int(order.indexOf(uid));
    toIndex = std::clamp(toIndex, 0, int(order.size()) - 1);
    if (from == toIndex)
        return false;
    order.move(from, toIndex);
    for (Widget &w : m_items)
        if (w.place == u"nc"_s)
            w.order = int(order.indexOf(w.uid));
    Q_EMIT dataChanged(index(0), index(int(m_items.size()) - 1), {OrderRole});
    touched();
    return true;
}

QVariantMap WidgetsModel::get(int uid) const
{
    const int i = indexOf(uid);
    if (i < 0)
        return {};
    const Widget &w = m_items.at(i);
    const QSize c = cells(w.size);
    return {{u"uid"_s, w.uid}, {u"kind"_s, w.kind}, {u"size"_s, w.size}, {u"place"_s, w.place}, {u"col"_s, w.col},
            {u"row"_s, w.row}, {u"order"_s, w.order}, {u"cols"_s, c.width()}, {u"rows"_s, c.height()},
            {u"config"_s, w.config}};
}

bool WidgetsModel::setConfig(int uid, const QString &key, const QVariant &jsValue)
{
    // QML hands arrays/objects over as QJSValue (the World Clock's city list): store plain variants so they save
    const QVariant value = jsValue.metaType() == QMetaType::fromType<QJSValue>() ? jsValue.value<QJSValue>().toVariant()
                                                                                : jsValue;
    const int i = indexOf(uid);
    if (i < 0 || key.isEmpty())
        return false;
    Widget &w = m_items[i];
    if (w.config.value(key) == value)
        return false;
    if (value.isNull() || (value.typeId() == QMetaType::QString && value.toString().isEmpty()))
        w.config.remove(key);
    else
        w.config.insert(key, value);
    Q_EMIT dataChanged(index(i), index(i), {ConfigRole});
    touched();
    return true;
}

QVariant WidgetsModel::config(int uid, const QString &key) const
{
    const int i = indexOf(uid);
    return i < 0 ? QVariant() : m_items.at(i).config.value(key);
}

bool WidgetsModel::editable(const QString &kind) const
{
    const Kind *k = findKind(kind);
    return k && k->editable;
}

void WidgetsModel::configure(int uid, qreal x, qreal y)
{
    const int i = indexOf(uid);
    if (i < 0 || !editable(m_items.at(i).kind))
        return;
    m_configureAt = QPointF(x, y);
    m_configuring = uid;
    Q_EMIT configuringChanged();
}

void WidgetsModel::endConfigure()
{
    if (m_configuring < 0)
        return;
    m_configuring = -1;
    Q_EMIT configuringChanged();
}

QVariantList WidgetsModel::ncWidgets() const
{
    QVector<const Widget *> nc;
    for (const Widget &w : m_items)
        if (w.place == u"nc"_s)
            nc.append(&w);
    std::stable_sort(nc.begin(), nc.end(), [](const Widget *a, const Widget *b) { return a->order < b->order; });
    QVariantList out;
    for (const Widget *w : nc)
        out.append(get(w->uid));
    return out;
}

void WidgetsModel::setDefaults()
{
    // Shelf's layout before widget editing existed: calendar + weather, small, side by side on both.
    m_items.clear();
    m_nextUid = 1;
    const auto put = [this](const char *kind, const char *place, int col, int order) {
        Widget w;
        w.uid = m_nextUid++;
        w.kind = QString::fromLatin1(kind);
        w.size = u"small"_s;
        w.place = QString::fromLatin1(place);
        w.col = col;
        w.order = order;
        m_items.append(w);
    };
    put("calendar", "desktop", 0, 0);
    put("weather", "desktop", 1, 0);
    put("calendar", "nc", 0, 0);
    put("weather", "nc", 0, 1);
}

void WidgetsModel::resetToDefaults()
{
    beginResetModel();
    setDefaults();
    endResetModel();
    touched();
}

void WidgetsModel::load()
{
    QFile f(m_file);
    if (!f.open(QIODevice::ReadOnly)) {
        setDefaults();
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    if (!root.contains(u"widgets"_s)) {
        setDefaults();
        return;
    }
    m_items.clear();
    m_nextUid = 1;
    for (const QJsonValue &v : root.value(u"widgets"_s).toArray()) {
        const QJsonObject o = v.toObject();
        const QString kind = o.value(u"kind"_s).toString();
        const Kind *k = findKind(kind);
        if (!k)
            continue;   // a kind this build doesn't know: drop it rather than draw an empty card
        Widget w;
        w.uid = m_nextUid++;
        w.kind = kind;
        w.size = o.value(u"size"_s).toString();
        if (!k->sizes.contains(w.size))
            w.size = k->sizes.first();
        w.place = o.value(u"place"_s).toString() == u"nc"_s ? u"nc"_s : u"desktop"_s;
        if (w.place == u"nc"_s && w.size == u"xlarge"_s)
            w.size = k->sizes.first();
        w.col = std::max(0, o.value(u"col"_s).toInt());
        w.row = std::max(0, o.value(u"row"_s).toInt());
        w.order = o.value(u"order"_s).toInt();
        w.config = o.value(u"config"_s).toObject().toVariantMap();
        if (w.place == u"desktop"_s && collides(rectOf(w), -1))
            continue;   // hand-edited overlap: keep the first
        m_items.append(w);
    }
    renumberNc();
}

void WidgetsModel::save() const
{
    QJsonArray arr;
    for (const Widget &w : m_items) {
        QJsonObject o{{u"kind"_s, w.kind}, {u"size"_s, w.size}, {u"place"_s, w.place}};
        if (w.place == u"desktop"_s) {
            o.insert(u"col"_s, w.col);
            o.insert(u"row"_s, w.row);
        } else {
            o.insert(u"order"_s, w.order);
        }
        if (!w.config.isEmpty())
            o.insert(u"config"_s, QJsonObject::fromVariantMap(w.config));
        arr.append(o);
    }
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile f(m_file);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(QJsonObject{{u"version"_s, 1}, {u"widgets"_s, arr}}).toJson());
    f.commit();
}

void WidgetsModel::touched()
{
    save();
    ++m_revision;
    Q_EMIT changed();
}

// ---------------------------------------------------------------- SystemStats

SystemStats::SystemStats(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &SystemStats::sample);
}

SystemStats::CpuTimes SystemStats::parseCpu(const QByteArray &procStat)
{
    // first line: "cpu  user nice system idle iowait irq softirq steal guest guest_nice"
    CpuTimes t;
    const QByteArray line = procStat.left(procStat.indexOf('\n'));
    const QList<QByteArray> f = line.simplified().split(' ');
    if (f.size() < 5 || f.first() != "cpu")
        return t;
    for (int i = 1; i < f.size() && i <= 8; ++i)   // guest time is already counted in user
        t.total += f.at(i).toULongLong();
    t.idle = f.at(4).toULongLong() + (f.size() > 5 ? f.at(5).toULongLong() : 0);   // idle + iowait
    t.ok = t.total > 0;
    return t;
}

SystemStats::MemInfo SystemStats::parseMem(const QByteArray &procMeminfo)
{
    MemInfo m;
    for (const QByteArray &line : procMeminfo.split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 2)
            continue;
        if (f.first() == "MemTotal:") m.totalKb = f.at(1).toULongLong();
        else if (f.first() == "MemAvailable:") m.availableKb = f.at(1).toULongLong();
    }
    m.ok = m.totalKb > 0 && m.availableKb <= m.totalKb;
    return m;
}

qreal SystemStats::busy(const CpuTimes &a, const CpuTimes &b)
{
    if (!a.ok || !b.ok || b.total <= a.total)
        return 0;
    const qreal dt = qreal(b.total - a.total), di = qreal(b.idle >= a.idle ? b.idle - a.idle : 0);
    return std::clamp(1.0 - di / dt, 0.0, 1.0);
}

static QByteArray readProc(const char *path)
{
    QFile f(QString::fromLatin1(path));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void SystemStats::sample()
{
    const CpuTimes now = parseCpu(readProc("/proc/stat"));
    if (m_last.ok)
        m_cpu = busy(m_last, now);
    m_last = now;
    m_mem = parseMem(readProc("/proc/meminfo"));
    m_load = readProc("/proc/loadavg").split(' ').value(0).toDouble();
    m_uptime = qint64(readProc("/proc/uptime").split(' ').value(0).toDouble());
    // As exact as the widget shows it: a change draws the whole desktop again
    const std::array<qint64, 5> shown{qRound64(m_cpu * 100), qRound64(memory() * 100), qRound64(memUsedGB() * 10), qRound64(m_load * 100), m_uptime / 60};
    if (std::exchange(m_shown, shown) != shown)
        Q_EMIT changed();
}

void SystemStats::acquire()
{
    if (m_users++ == 0) {
        sample();
        m_timer.start();
        QTimer::singleShot(300, this, [this] { if (m_users) sample(); });   // the first is the average since the last look
    }
}

void SystemStats::release()
{
    if (m_users > 0 && --m_users == 0)
        m_timer.stop();
}
