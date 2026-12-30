#include "filesaver.h"
#include "cclayout.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRect>
#include <QSize>
#include <QStandardPaths>

#include <algorithm>
#include <climits>

namespace {

struct Control {
    const char *id;
    const char *title;     // tile title
    const char *label;     // gallery caption
    const char *symbol;
    const char *category;
    const char *kind;      // wide | circle | slider | nowplaying | big | battery
    int cols;
    int rows;
};

// Every control here does something when it is clicked (CCControl.qml); nothing is listed for its looks.
// Sizes follow the Golden Gate CC and its controls gallery (27-Golden-Gate-Finder-Control-Center-Edit.png).
const Control kControls[] = {
    {"wifi", "Wi-Fi", "Wi-Fi", "wifi", "Connectivity", "wide", 2, 1},
    {"bluetooth", "Bluetooth", "Bluetooth", "bluetooth", "Connectivity", "wide", 2, 1},
    {"nowplaying", "Now Playing", "Now Playing", "play.fill", "Now Playing", "nowplaying", 2, 2},
    {"nightshift", "Night Shift", "Night Shift", "moon.stars.fill", "Display & Brightness", "circle", 1, 1},
    {"keylight", "Keyboard Brightness", "Keyboard Brightness", "light.max", "Display & Brightness", "circle", 1, 1},   // CCLayout::extras
    {"recording", "Screen Recording", "Screen Recording", "rectangle.inset.filled.badge.record", "Screen Capture", "circle", 1, 1},
    {"darkmode", "Dark Mode", "Dark Mode", "circle.lefthalf.filled", "Display & Brightness", "circle", 1, 1},
    {"hidedock", "Hide Dock", "Automatically Hide Dock", "menubar.dock.rectangle", "Desktop & Finder", "circle", 1, 1},
    {"focus", "Focus", "Focus", "moon.fill", "Focus", "wide", 2, 1},
    {"display", "Display", "Display", "sun.max", "Display & Brightness", "slider", 4, 1},
    {"sound", "Sound", "Sound", "speaker.wave.3.fill", "Sounds", "slider", 4, 1},
    {"tilewindows", "Left & Right", "Tile Windows Left & Right", "rectangle.split.2x1", "Desktop & Finder", "wide", 2, 1},
    {"missioncontrol", "Mission Control", "Mission Control", "rectangle.on.rectangle", "Desktop & Finder", "circle", 1, 1},
    {"showdesktop", "Show Desktop", "Show Desktop", "macwindow.on.rectangle", "Desktop & Finder", "circle", 1, 1},
    {"mute", "Mute", "Mute", "speaker.slash.fill", "Sounds", "circle", 1, 1},
    {"battery", "Battery", "Battery", "battery.100", "Battery", "battery", 2, 1},
    {"screenshot", "Screenshot", "Screenshot", "camera.viewfinder", "Screen Capture", "circle", 1, 1},
    {"lockscreen", "Lock Screen", "Lock Screen", "lock.fill", "Lock Screen", "circle", 1, 1},
    {"switchuser", "Switch User", "Switch User", "person.2.fill", "Lock Screen", "circle", 1, 1},   // offered with a second user only
    {"sleep", "Sleep", "Sleep", "bed.double.fill", "Lock Screen", "circle", 1, 1},
};

// Controls earlier versions offered that did nothing here (no AirDrop, Stage Manager or screen mirroring on Linux). A saved
// layout gets the control that took their place; other unknown ids are dropped.
const struct { const char *old; const char *now; } kReplaced[] = {
    {"airdrop", "tilewindows"}, {"stagemanager", "nightshift"}, {"mirroring", "recording"},
};

const QLatin1String kExtras[] = {QLatin1String("keylight")};

struct Category {
    const char *name;
    const char *symbol;
    const char *color;   // a Tokens.accentPresets key
};

// Gallery sidebar, in the ref's order
const Category kCategories[] = {
    {"All Controls", "square.grid.2x2.fill", ""},
    {"Battery", "battery.100", "green"},
    {"Connectivity", "wifi", "blue"},
    {"Desktop & Finder", "menubar.dock.rectangle", "graphite"},
    {"Display & Brightness", "sun.max", "blue"},
    {"Focus", "moon.fill", "purple"},
    {"Lock Screen", "lock.fill", "graphite"},
    {"Now Playing", "waveform", "pink"},
    {"Screen Capture", "camera.viewfinder", "graphite"},
    {"Sounds", "speaker.wave.3.fill", "red"},
};

const Control *findControl(const QString &id)
{
    for (const Control &c : kControls)
        if (id == QLatin1String(c.id))
            return &c;
    return nullptr;
}

QString defaultFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/controlcenter.json");
}

} // namespace

CCLayout::CCLayout(QObject *parent)
    : CCLayout(defaultFile(), parent)
{
}

CCLayout::CCLayout(const QString &file, QObject *parent)
    : QObject(parent), m_file(file)
{
    if (!load()) {
        m_items = defaultLayout();
        m_untouched = true;
    }
    sortItems();
}

CCLayout *CCLayout::create(QQmlEngine *, QJSEngine *)
{
    return new CCLayout(nullptr);
}

QVector<CCLayout::Item> CCLayout::defaultLayout()
{
    // 27-Golden-Gate-Finder-Control-Center.png, with controls that exist here where it has AirDrop, Stage Manager and
    // Screen Mirroring
    return {{QStringLiteral("wifi"), 0, 0},         {QStringLiteral("nowplaying"), 2, 0},
            {QStringLiteral("bluetooth"), 0, 1},    {QStringLiteral("tilewindows"), 0, 2},
            {QStringLiteral("nightshift"), 2, 2},   {QStringLiteral("recording"), 3, 2},
            {QStringLiteral("darkmode"), 0, 3},     {QStringLiteral("hidedock"), 1, 3},
            {QStringLiteral("focus"), 2, 3},        {QStringLiteral("display"), 0, 4},
            {QStringLiteral("sound"), 0, 5}};
}

QVector<CCLayout::Item> CCLayout::defaultLayout(const QStringList &without) const
{
    const QVector<Item> all = defaultLayout();
    QStringList ids;
    for (const Item &it : all)
        if (!without.contains(it.id))
            ids << it.id;
    if (ids.size() == all.size())
        return all;
    QVector<Item> out;
    for (const QVariant &v : pack(ids, m_columns)) {
        const QVariantMap m = v.toMap();
        out.append({m.value(QStringLiteral("id")).toString(), m.value(QStringLiteral("col")).toInt(), m.value(QStringLiteral("row")).toInt()});
    }
    return out;
}

void CCLayout::setAbsent(const QStringList &ids)
{
    if (ids == m_absent)
        return;
    m_absent = ids;
    if (m_untouched && !m_editing)
        applyDefault();
    Q_EMIT itemsChanged();
}

void CCLayout::setExtras(const QStringList &ids)
{
    if (ids == m_extras)
        return;
    m_extras = ids;
    if (m_untouched && !m_editing)
        applyDefault();
    Q_EMIT itemsChanged();
}

bool CCLayout::possible(const QString &id) const
{
    return std::find(std::begin(kExtras), std::end(kExtras), id) == std::end(kExtras) || m_extras.contains(id);
}

void CCLayout::applyDefault()
{
    m_items = defaultLayout(m_absent);
    for (const QString &id : std::as_const(m_extras))   // in the first gap, or a row of its own
        if (const QPoint p = nearestFree(id, 0, 0); p.x() >= 0)
            m_items.append({id, p.x(), p.y()});
    sortItems();
}

QVariantMap CCLayout::info(const QString &id)
{
    const Control *c = findControl(id);
    if (!c)
        return {};
    return {{QStringLiteral("id"), QString::fromLatin1(c->id)},
            {QStringLiteral("title"), QString::fromUtf8(c->title)},
            {QStringLiteral("label"), QString::fromUtf8(c->label)},
            {QStringLiteral("symbol"), QString::fromLatin1(c->symbol)},
            {QStringLiteral("category"), QString::fromUtf8(c->category)},
            {QStringLiteral("kind"), QString::fromLatin1(c->kind)},
            {QStringLiteral("cols"), c->cols},
            {QStringLiteral("rows"), c->rows}};
}

QVariantList CCLayout::catalog()
{
    QVariantList out;
    for (const Control &c : kControls)
        out.append(info(QString::fromLatin1(c.id)));
    return out;
}

QVariantList CCLayout::categories()
{
    QVariantList out;
    for (const Category &c : kCategories)
        out.append(QVariantMap{{QStringLiteral("name"), QString::fromUtf8(c.name)},
                               {QStringLiteral("symbol"), QString::fromLatin1(c.symbol)},
                               {QStringLiteral("color"), QString::fromLatin1(c.color)}});
    return out;
}

QStringList CCLayout::suggestions()
{
    return {QStringLiteral("tilewindows"), QStringLiteral("nightshift"), QStringLiteral("missioncontrol"), QStringLiteral("showdesktop"),
            QStringLiteral("recording"),   QStringLiteral("screenshot"), QStringLiteral("lockscreen"),     QStringLiteral("mute")};
}

QStringList CCLayout::inCategory(const QString &category)
{
    QStringList out;
    for (const Control &c : kControls)
        if (category == QString::fromUtf8(c.category))
            out.append(QString::fromLatin1(c.id));
    return out;
}

QVariantList CCLayout::pack(const QStringList &ids, int columns)
{
    QVariantList out;
    QVector<QRect> used;
    for (const QString &id : ids) {
        const QSize s = sizeOf(id);
        if (!s.isValid() || s.width() > columns)
            continue;
        for (int r = 0;; ++r) {
            bool placed = false;
            for (int c = 0; c + s.width() <= columns && !placed; ++c) {
                const QRect rect(c, r, s.width(), s.height());
                if (std::none_of(used.cbegin(), used.cend(), [&](const QRect &u) { return u.intersects(rect); })) {
                    used.append(rect);
                    out.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("col"), c}, {QStringLiteral("row"), r},
                                           {QStringLiteral("cols"), s.width()}, {QStringLiteral("rows"), s.height()}});
                    placed = true;
                }
            }
            if (placed)
                break;
        }
    }
    return out;
}

QSize CCLayout::sizeOf(const QString &id)
{
    const Control *c = findControl(id);
    return c ? QSize(c->cols, c->rows) : QSize();
}

QVariantList CCLayout::items() const
{
    QVariantList out;
    for (const Item &it : m_items) {
        if (!possible(it.id))
            continue;   // its place is kept
        const QSize s = sizeOf(it.id);
        out.append(QVariantMap{{QStringLiteral("id"), it.id}, {QStringLiteral("col"), it.col}, {QStringLiteral("row"), it.row},
                               {QStringLiteral("cols"), s.width()}, {QStringLiteral("rows"), s.height()}});
    }
    return out;
}

int CCLayout::usedRows() const
{
    int rows = 0;
    for (const Item &it : m_items)
        if (possible(it.id))
            rows = std::max(rows, it.row + sizeOf(it.id).height());
    return rows;
}

void CCLayout::setColumns(int c)
{
    if (c < 1 || c == m_columns)
        return;
    m_columns = c;
    Q_EMIT itemsChanged();
}

void CCLayout::setEditing(bool on)
{
    if (on == m_editing)
        return;
    m_editing = on;
    Q_EMIT editingChanged();
}

bool CCLayout::contains(const QString &id) const
{
    return std::any_of(m_items.cbegin(), m_items.cend(), [&](const Item &it) { return it.id == id; });
}

bool CCLayout::fits(const QString &id, int col, int row, const QString &ignore, const QString &ignore2) const
{
    const QSize s = sizeOf(id);
    if (!s.isValid() || col < 0 || row < 0 || col + s.width() > m_columns || row + s.height() > MaxRows)
        return false;
    const QRect r(col, row, s.width(), s.height());
    for (const Item &it : m_items) {
        if (it.id == ignore || (!ignore2.isEmpty() && it.id == ignore2))
            continue;
        if (r.intersects(QRect(QPoint(it.col, it.row), sizeOf(it.id))))
            return false;
    }
    return true;
}

bool CCLayout::canPlace(const QString &id, int col, int row) const
{
    return fits(id, col, row, id);
}

QVariantList CCLayout::freeCells(int rows) const
{
    QVariantList out;
    for (int r = 0; r < std::min(rows, int(MaxRows)); ++r)
        for (int c = 0; c < m_columns; ++c) {
            bool used = false;
            for (const Item &it : m_items)
                used = used || QRect(QPoint(it.col, it.row), sizeOf(it.id)).contains(c, r);
            if (!used)
                out.append(QVariantMap{{QStringLiteral("col"), c}, {QStringLiteral("row"), r}});
        }
    return out;
}

QPoint CCLayout::nearestFree(const QString &id, int col, int row) const
{
    const QSize s = sizeOf(id);
    if (!s.isValid())
        return {-1, -1};
    col = std::clamp(col, 0, std::max(0, m_columns - s.width()));
    row = std::clamp(row, 0, int(MaxRows) - s.height());
    QPoint best(-1, -1);
    int bestD = INT_MAX;
    for (int r = 0; r + s.height() <= MaxRows; ++r)
        for (int c = 0; c + s.width() <= m_columns; ++c) {
            if (!fits(id, c, r, id))
                continue;
            // rows weigh a little more than columns: a drop stays on its row when it can
            const int d = 2 * (c - col) * (c - col) + 3 * (r - row) * (r - row);
            if (d < bestD) {
                bestD = d;
                best = QPoint(c, r);
            }
        }
    return best;
}

bool CCLayout::move(const QString &id, int col, int row)
{
    auto it = std::find_if(m_items.begin(), m_items.end(), [&](const Item &i) { return i.id == id; });
    if (it == m_items.end())
        return false;
    const QSize s = sizeOf(id);
    col = std::clamp(col, 0, std::max(0, m_columns - s.width()));
    row = std::clamp(row, 0, int(MaxRows) - s.height());
    if (it->col == col && it->row == row)
        return false;
    // dropped exactly onto a tile of the same size: swap the two
    for (Item &o : m_items) {
        if (o.id != id && o.col == col && o.row == row && sizeOf(o.id) == s) {
            const QPoint from(it->col, it->row);
            o.col = from.x();
            o.row = from.y();
            it->col = col;
            it->row = row;
            commit();
            return true;
        }
    }
    const QPoint p = fits(id, col, row, id) ? QPoint(col, row) : nearestFree(id, col, row);
    if (p.x() < 0 || (p.x() == it->col && p.y() == it->row))
        return false;
    it->col = p.x();
    it->row = p.y();
    commit();
    return true;
}

bool CCLayout::add(const QString &id, int col, int row)
{
    if (!findControl(id) || contains(id))
        return false;
    QPoint p(-1, -1);
    if (col < 0) {
        const QSize s = sizeOf(id);
        for (int r = 0; r + s.height() <= MaxRows && p.x() < 0; ++r)
            for (int c = 0; c + s.width() <= m_columns; ++c)
                if (fits(id, c, r, id)) {
                    p = QPoint(c, r);
                    break;
                }
    } else {
        p = nearestFree(id, col, row);
    }
    if (p.x() < 0)
        return false;
    m_items.append({id, p.x(), p.y()});
    commit();
    return true;
}

bool CCLayout::remove(const QString &id)
{
    const auto n = m_items.removeIf([&](const Item &it) { return it.id == id; });
    if (!n)
        return false;
    commit();
    return true;
}

void CCLayout::reset()
{
    applyDefault();
    commit();
}

void CCLayout::sortItems()
{
    std::stable_sort(m_items.begin(), m_items.end(),
                     [](const Item &a, const Item &b) { return a.row != b.row ? a.row < b.row : a.col < b.col; });
}

void CCLayout::commit()
{
    m_untouched = false;
    sortItems();
    save();
    Q_EMIT itemsChanged();
}

bool CCLayout::load()
{
    QFile f(m_file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonArray arr = doc.object().value(QStringLiteral("items")).toArray();
    m_items.clear();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        QString id = o.value(QStringLiteral("id")).toString();
        for (const auto &r : kReplaced)
            if (id == QLatin1String(r.old))
                id = QLatin1String(r.now);
        const int c = o.value(QStringLiteral("col")).toInt(-1), r = o.value(QStringLiteral("row")).toInt(-1);
        // unknown ids, duplicates and overlapping/out-of-grid entries are dropped, the rest kept
        if (!findControl(id) || contains(id) || !fits(id, c, r, {}))
            continue;
        m_items.append({id, c, r});
    }
    return true;   // an empty list is a valid (user-emptied) layout
}

void CCLayout::save() const
{
    QJsonArray arr;
    for (const Item &it : m_items)
        arr.append(QJsonObject{{QStringLiteral("id"), it.id}, {QStringLiteral("col"), it.col}, {QStringLiteral("row"), it.row}});
    FileSaver::write(m_file, QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("items"), arr}}).toJson());
}
