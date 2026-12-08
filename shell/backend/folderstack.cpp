#include "folderstack.h"

#include <QCollator>
#include <QDesktopServices>
#include <QDir>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QSet>
#include <QUrl>
#include <algorithm>

static QString defaultFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf");
}

FolderStack::FolderStack(QObject *parent) : FolderStack(defaultFile(), parent) { }

FolderStack::FolderStack(const QString &settingsFile, QObject *parent)
    : QAbstractListModel(parent), m_s(settingsFile, QSettings::IniFormat)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, &FolderStack::reload);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
}

int FolderStack::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_items.size(); }

QVariant FolderStack::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const Item &it = m_items.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return it.name;
    case FilePathRole: return it.path;
    case UrlRole: return QUrl::fromLocalFile(it.path);
    case IconNameRole: return it.icon;
    case IsDirRole: return it.dir;
    case IsImageRole: return it.image;
    case DateRole: return m_sort == u"modified" ? it.modified : m_sort == u"created" ? it.created : it.added;
    case KindRole: return it.kind;
    }
    return {};
}

QHash<int, QByteArray> FolderStack::roleNames() const
{
    return {{NameRole, "name"}, {FilePathRole, "filePath"}, {UrlRole, "url"}, {IconNameRole, "iconName"},
            {IsDirRole, "isDir"}, {IsImageRole, "isImage"}, {DateRole, "date"}, {KindRole, "kind"}};
}

void FolderStack::setStackId(const QString &id)
{
    if (id == m_id)
        return;
    m_id = id;
    loadOptions();
    Q_EMIT stackIdChanged();
}

static QString resolve(const QString &p)
{
    if (p == u"downloads") return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (p == u"documents") return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (p == u"desktop") return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (p.startsWith(u"~/")) return QDir::homePath() + p.mid(1);
    return p;
}

void FolderStack::setPath(const QString &p)
{
    const QString r = resolve(p);
    if (r == m_path)
        return;
    if (!m_watch.directories().isEmpty())
        m_watch.removePaths(m_watch.directories());
    m_path = r;
    m_loaded = false;
    if (QFileInfo(r).isDir())
        m_watch.addPath(r);
    Q_EMIT pathChanged();
    reload();
}

QString FolderStack::title() const { return QFileInfo(m_path).fileName(); }

void FolderStack::loadOptions()
{
    if (m_id.isEmpty())
        return;
    const QString g = QStringLiteral("Stacks/") + m_id + u'/';
    // macOS defaults for Downloads: Date Added, Stack, Automatic
    m_sort = m_s.value(g + QStringLiteral("sort"), QStringLiteral("added")).toString();
    m_display = m_s.value(g + QStringLiteral("display"), QStringLiteral("stack")).toString();
    m_view = m_s.value(g + QStringLiteral("view"), QStringLiteral("automatic")).toString();
    sortItems();
    Q_EMIT optionsChanged();
}

void FolderStack::reloadOptions()
{
    if (m_id.isEmpty())
        return;
    m_s.sync();
    const QString g = QStringLiteral("Stacks/") + m_id + u'/';
    const QString sort = m_s.value(g + QStringLiteral("sort"), QStringLiteral("added")).toString();
    const QString display = m_s.value(g + QStringLiteral("display"), QStringLiteral("stack")).toString();
    const QString view = m_s.value(g + QStringLiteral("view"), QStringLiteral("automatic")).toString();
    if (sort == m_sort && display == m_display && view == m_view)
        return;
    beginResetModel();
    loadOptions();
    endResetModel();
}

void FolderStack::saveOption(const QString &key, const QString &value)
{
    if (!m_id.isEmpty()) {
        m_s.setValue(QStringLiteral("Stacks/") + m_id + u'/' + key, value);
        m_s.sync();
    }
}

void FolderStack::setSortBy(const QString &s)
{
    static const QStringList ok{QStringLiteral("name"), QStringLiteral("added"), QStringLiteral("modified"),
                                QStringLiteral("created"), QStringLiteral("kind")};
    if (s == m_sort || !ok.contains(s))
        return;
    m_sort = s;
    saveOption(QStringLiteral("sort"), s);
    beginResetModel();
    sortItems();
    endResetModel();
    Q_EMIT optionsChanged();
}

void FolderStack::setDisplayAs(const QString &d)
{
    if (d == m_display || (d != u"stack" && d != u"folder"))
        return;
    m_display = d;
    saveOption(QStringLiteral("display"), d);
    Q_EMIT optionsChanged();
}

void FolderStack::setViewAs(const QString &v)
{
    static const QStringList ok{QStringLiteral("automatic"), QStringLiteral("fan"), QStringLiteral("grid"), QStringLiteral("list")};
    if (v == m_view || !ok.contains(v))
        return;
    m_view = v;
    saveOption(QStringLiteral("view"), v);
    Q_EMIT optionsChanged();
}

QString FolderStack::effectiveView() const
{
    if (m_view != u"automatic")
        return m_view;
    return m_items.size() <= FanLimit ? QStringLiteral("fan") : QStringLiteral("grid");
}

void FolderStack::reload()
{
    static QMimeDatabase mimes;
    QList<Item> items;
    const QFileInfoList list = QDir(m_path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::NoSort);
    for (const QFileInfo &fi : list) {
        if (fi.fileName().endsWith(u".part") || fi.fileName().endsWith(u".crdownload"))
            continue;   // in-progress downloads (Firefox/Chromium) appear when they finish, as on macOS
        Item it;
        it.name = fi.fileName();
        it.path = fi.absoluteFilePath();
        it.dir = fi.isDir();
        const QMimeType mt = mimes.mimeTypeForFile(fi, QMimeDatabase::MatchExtension);
        it.icon = it.dir ? QStringLiteral("folder") : mt.iconName();
        it.kind = it.dir ? QStringLiteral("Folder") : mt.comment();
        it.image = !it.dir && mt.name().startsWith(u"image/");
        it.modified = fi.lastModified();
        it.added = fi.metadataChangeTime();
        it.created = fi.birthTime().isValid() ? fi.birthTime() : fi.lastModified();
        items << it;
    }
    const int before = m_items.size();
    QSet<QString> old;
    for (const Item &it : std::as_const(m_items))
        old.insert(it.path);
    QStringList arrived;
    if (m_loaded)
        for (const Item &it : std::as_const(items))
            if (!old.contains(it.path))
                arrived << it.path;
    m_loaded = true;
    beginResetModel();
    m_items = items;
    sortItems();
    endResetModel();
    if (before != m_items.size())
        Q_EMIT countChanged();
    Q_EMIT optionsChanged();   // effectiveView depends on the count
    for (const QString &p : std::as_const(arrived))
        Q_EMIT itemArrived(p);
}

void FolderStack::sortItems()
{
    QCollator coll;
    coll.setNumericMode(true);
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    auto byName = [&](const Item &a, const Item &b) { return coll.compare(a.name, b.name) < 0; };
    // newest first for the date sorts (that item sits nearest the Dock in a fan and top-left in a grid)
    if (m_sort == u"name")
        std::stable_sort(m_items.begin(), m_items.end(), byName);
    else if (m_sort == u"kind")
        std::stable_sort(m_items.begin(), m_items.end(), [&](const Item &a, const Item &b) {
            if (a.dir != b.dir) return a.dir;
            const int k = coll.compare(a.kind, b.kind);
            return k ? k < 0 : byName(a, b);
        });
    else {
        auto key = [this](const Item &i) { return m_sort == u"modified" ? i.modified : m_sort == u"created" ? i.created : i.added; };
        std::stable_sort(m_items.begin(), m_items.end(), [&](const Item &a, const Item &b) { return key(a) > key(b); });
    }
}

QVariantMap FolderStack::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_items.size())
        return m;
    const auto names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        m.insert(QString::fromUtf8(it.value()), data(index(row), it.key()));
    return m;
}

void FolderStack::open(int row) const
{
    if (row >= 0 && row < m_items.size())
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_items.at(row).path));
}

void FolderStack::reveal(int row) const
{
    if (row < 0 || row >= m_items.size())
        return;
    // Shelf's Finder shows the item selected; otherwise org.freedesktop.FileManager1 ShowItems via gdbus
    if (!QStandardPaths::findExecutable(QStringLiteral("shelf-finder")).isEmpty()
        && QProcess::startDetached(QStringLiteral("shelf-finder"), {QStringLiteral("--select"), QUrl::fromLocalFile(m_items.at(row).path).toString()}))
        return;
    QProcess::startDetached(QStringLiteral("gdbus"), {QStringLiteral("call"), QStringLiteral("--session"),
        QStringLiteral("--dest"), QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("--object-path"),
        QStringLiteral("/org/freedesktop/FileManager1"), QStringLiteral("--method"),
        QStringLiteral("org.freedesktop.FileManager1.ShowItems"),
        QStringLiteral("['") + QUrl::fromLocalFile(m_items.at(row).path).toString() + QStringLiteral("']"), QStringLiteral("")});
}

void FolderStack::openFolder() const
{
    if (!QStandardPaths::findExecutable(QStringLiteral("shelf-finder")).isEmpty()
        && QProcess::startDetached(QStringLiteral("shelf-finder"), {QUrl::fromLocalFile(m_path).toString()}))
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_path));
}
