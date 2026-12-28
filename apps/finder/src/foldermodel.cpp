#include "foldermodel.h"
#include "icons.h"
#include "apps.h"
#include "finderutil.h"

#include <KCoreDirLister>
#include <KDirWatch>
#include <QFileInfo>
#include <QTimer>
#include <KIO/ListJob>
#include <QDir>
#include <QCollator>
#include <QDateTime>
#include <QMimeDatabase>
#include <QUrlQuery>
#include <algorithm>
#include <atomic>
#include <fts.h>
#include <functional>
#include <QFile>
#include <QMutex>
#include <QSet>
#include <QThreadPool>

static QCollator &collator()
{
    static QCollator c = FinderUtil::nameCollator();
    return c;
}

AppsModel *FolderModel::apps()
{
    static AppsModel *m = new AppsModel;
    return m;
}

FolderModel::FolderModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_flush.setSingleShot(true);
    m_flush.setInterval(120);
    connect(&m_flush, &QTimer::timeout, this, &FolderModel::flushPending);
    m_resortSizes.setSingleShot(true);
    m_resortSizes.setInterval(700);
    connect(&m_resortSizes, &QTimer::timeout, this, &FolderModel::resort);
    // every structural change (and refreshItems' in-place swaps) invalidates the url -> row index
    const auto inval = [this] { invalidateIndex(); };
    connect(this, &QAbstractItemModel::modelReset, this, inval);
    connect(this, &QAbstractItemModel::rowsInserted, this, inval);
    connect(this, &QAbstractItemModel::rowsRemoved, this, inval);
    connect(this, &QAbstractItemModel::rowsMoved, this, inval);
    connect(this, &QAbstractItemModel::layoutChanged, this, inval);
    connect(this, &QAbstractItemModel::dataChanged, this, inval);
}

FolderModel::~FolderModel()
{
    for (auto *j : std::as_const(m_childJobs))
        j->kill();
    stopAddingUp();
    delete m_lister;
}

const QStringList &FolderModel::tagsOf(const Entry &e) const
{
    if (!e.tags)
        e.tags = e.item.isNull() ? QStringList() : FinderUtil::readTags(e.item.mostLocalUrl().toLocalFile());
    return *e.tags;
}

void FolderModel::refreshTags()
{
    if (m_rows.isEmpty())
        return;
    for (Entry &e : m_rows)
        e.tags.reset();
    Q_EMIT dataChanged(index(0), index(int(m_rows.size()) - 1), {TagsRole});
    if (m_sortRole == u"tags" || m_groupBy == u"tags")
        resort();
}

qint64 FolderModel::sizeOf(const Entry &e) const
{
    if (e.item.isNull())
        return -1;
    return e.item.isDir() ? m_sizes.value(e.item.localPath(), -1) : qint64(e.item.size());
}

FinderUtil::Group FolderModel::groupOf(const Entry &e) const
{
    if (m_groupBy.isEmpty())
        return {};
    const bool app = !e.appId.isEmpty();
    if (m_groupBy == u"name")
        return FinderUtil::nameGroup(e.name);
    if (m_groupBy == u"kind")
        return FinderUtil::kindGroup(app ? QStringLiteral("application/x-desktop") : e.item.currentMimeType().name(), !app && e.item.isDir());
    if (m_groupBy == u"size")
        return FinderUtil::sizeGroup(sizeOf(e));
    if (m_groupBy == u"tags")
        return FinderUtil::tagGroup(tagsOf(e));
    return FinderUtil::dateGroup(app ? QDateTime() : e.item.time(m_groupBy == u"created" ? KFileItem::CreationTime : KFileItem::ModificationTime));
}

QVariantList FolderModel::groups() const
{
    QVariantList out;
    int first = 0;
    for (int i = 1; i <= m_rows.size(); ++i) {
        if (i < m_rows.size() && m_rows.at(i).group == m_rows.at(first).group)
            continue;
        out.append(QVariantMap{{QStringLiteral("title"), m_rows.at(first).group.title}, {QStringLiteral("first"), first}, {QStringLiteral("count"), i - first}});
        first = i;
    }
    return out;
}

void FolderModel::setGroupBy(const QString &g)
{
    if (g == m_groupBy)
        return;
    m_groupBy = g;
    Q_EMIT sortChanged();
    resort();
}

// ---------------------------------------------------------------- folder sizes
// One thread adds up folder after folder; links aren't followed and other file systems (a mounted drive, the network)
// aren't entered. The run outlives the model if need be: `model` is taken away under the lock.
struct FolderModel::SizeRun {
    QMutex lock;
    FolderModel *model = nullptr;
    std::atomic_bool stop = false;
};

static qint64 addUpFolder(const QByteArray &path, const std::atomic_bool &stop)
{
    char *paths[] = {const_cast<char *>(path.constData()), nullptr};
    FTS *tree = fts_open(paths, FTS_PHYSICAL | FTS_XDEV | FTS_NOCHDIR, nullptr);
    if (!tree)
        return -1;
    qint64 sum = 0;
    QSet<QPair<dev_t, ino_t>> twice;   // hard links count once
    while (FTSENT *e = fts_read(tree)) {
        if (stop) {
            sum = -1;
            break;
        }
        if (e->fts_info != FTS_F && e->fts_info != FTS_SL && e->fts_info != FTS_SLNONE)
            continue;
        if (e->fts_statp->st_nlink > 1) {
            const QPair<dev_t, ino_t> id{e->fts_statp->st_dev, e->fts_statp->st_ino};
            if (twice.contains(id))
                continue;
            twice.insert(id);
        }
        sum += e->fts_statp->st_size;
    }
    fts_close(tree);
    return sum;
}

void FolderModel::stopAddingUp()
{
    if (!m_sizeRun)
        return;
    m_sizeRun->stop = true;
    QMutexLocker l(&m_sizeRun->lock);
    m_sizeRun->model = nullptr;
    l.unlock();
    m_sizeRun.reset();
}

void FolderModel::addUp(const QList<Entry> &entries)
{
    if (!m_folderSizes)
        return;
    QStringList folders;
    for (const Entry &e : entries)
        if (!e.item.isNull() && e.item.isDir() && !e.item.isLink() && e.item.isLocalFile() && !e.item.isSlow())
            folders.append(e.item.localPath());
    if (folders.isEmpty())
        return;
    if (!m_sizeRun) {
        m_sizeRun = std::make_shared<SizeRun>();
        m_sizeRun->model = this;
    }
    static QThreadPool pool;
    pool.setMaxThreadCount(2);
    pool.setThreadPriority(QThread::LowPriority);
    pool.start([run = m_sizeRun, folders] {
        for (const QString &path : folders) {
            const qint64 bytes = addUpFolder(QFile::encodeName(path), run->stop);
            QMutexLocker l(&run->lock);
            if (!run->model)
                return;
            if (bytes >= 0)
                QMetaObject::invokeMethod(run->model, [run, path, bytes] { if (!run->stop) run->model->sizeArrived(path, bytes); }, Qt::QueuedConnection);
        }
    });
}

void FolderModel::sizeArrived(const QString &path, qint64 bytes)
{
    if (m_sizes.value(path, -1) == bytes)
        return;
    m_sizes.insert(path, bytes);
    if (const int row = indexOfUrl(QUrl::fromLocalFile(path).toString()); row >= 0)
        Q_EMIT dataChanged(index(row), index(row), {SizeRole, SizeTextRole});
    if ((m_sortRole == u"size" || m_groupBy == u"size") && !m_resortSizes.isActive())
        m_resortSizes.start();
}

void FolderModel::setFolderSizes(bool on)
{
    if (on == m_folderSizes)
        return;
    m_folderSizes = on;
    Q_EMIT folderSizesChanged();
    stopAddingUp();
    m_sizes.clear();
    if (on)
        addUp(m_rows);
    if (m_rows.isEmpty())
        return;
    Q_EMIT dataChanged(index(0), index(int(m_rows.size()) - 1), {SizeRole, SizeTextRole});
    if (m_sortRole == u"size" || m_groupBy == u"size")
        resort();
}

int FolderModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return {{NameRole, "name"}, {UrlRole, "url"}, {PathRole, "path"}, {IsDirRole, "isDir"}, {SizeRole, "size"},
            {SizeTextRole, "sizeText"}, {ModifiedRole, "modified"}, {ModifiedTextRole, "modifiedText"},
            {KindRole, "kind"}, {MimeRole, "mime"}, {IconNameRole, "iconName"}, {ThumbableRole, "thumbable"},
            {DepthRole, "depth"}, {ExpandedRole, "expanded"}, {AppIdRole, "appId"}, {AppIconRole, "appIcon"}, {IsLinkRole, "isLink"},
            {HiddenRole, "hidden"}, {TagsRole, "tags"}, {GroupRole, "group"}, {ExtensionRole, "extension"}, {TargetUrlRole, "targetUrl"}};
}

static bool thumbable(const QString &mime)
{
    return mime.startsWith(u"image/") || mime == u"application/pdf" || mime.startsWith(u"video/")
        || mime == u"application/epub+zip" || mime.startsWith(u"application/vnd.comicbook") || mime == u"application/x-krita";
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Entry &e = m_rows.at(index.row());
    const KFileItem &it = e.item;
    const bool app = !e.appId.isEmpty();
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return e.name;
    case UrlRole:
        return app ? QStringLiteral("applications:/") + e.appId : it.url().toString();
    case TargetUrlRole:   // where the item really lives (search results, recents, trash: the local file)
        return app ? QString() : it.mostLocalUrl().toString();
    case PathRole:
        return app ? QString() : it.mostLocalUrl().toLocalFile();
    case IsDirRole:
        return !app && it.isDir();
    case SizeRole:
        return sizeOf(e);
    case SizeTextRole: {
        const qint64 bytes = sizeOf(e);
        return bytes < 0 ? QStringLiteral("--") : FinderUtil::formatSize(bytes);
    }
    case TagsRole:
        return tagsOf(e);
    case GroupRole:
        return e.group.title;
    case ModifiedRole:
        return app ? QDateTime() : it.time(KFileItem::ModificationTime);
    case ModifiedTextRole:
        return app ? QStringLiteral("--") : FinderUtil::formatDate(it.time(KFileItem::ModificationTime));
    case KindRole:
        if (app)
            return QStringLiteral("Application");
        if (e.kind.isEmpty())
            e.kind = it.isDir() ? QStringLiteral("Folder") : it.mimeComment();
        return e.kind;
    case MimeRole:
        return app ? QStringLiteral("application/x-desktop") : it.mimetype();
    case IconNameRole:
        return app ? e.appIcon : it.iconName();
    case ThumbableRole:
        return !app && !it.isDir() && thumbable(it.mimetype());
    case DepthRole:
        return e.depth;
    case ExpandedRole:
        return e.expanded;
    case AppIdRole:
        return e.appId;
    case AppIconRole:
        // a launcher (.desktop file) shows its app's icon
        if (e.appIcon.isEmpty() && !app && e.name.endsWith(u".desktop") && !it.isDir() && it.isLocalFile())
            e.appIcon = ShelfKit::Icons::forDesktopFile(it.localPath());
        return e.appIcon;
    case IsLinkRole:
        return !app && it.isLink();
    case HiddenRole:
        return !app && it.isHidden();
    case ExtensionRole: {
        const qsizetype dot = e.name.lastIndexOf(u'.');
        return dot > 0 && !(!app && it.isDir()) ? e.name.mid(dot + 1) : QString();
    }
    }
    return {};
}

QVariantMap FolderModel::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_rows.size())
        return m;
    const QModelIndex i = index(row);
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        m.insert(QString::fromLatin1(it.value()), data(i, it.key()));
    m.insert(QStringLiteral("row"), row);
    return m;
}

QString FolderModel::urlOf(const Entry &e) const
{
    return !e.appId.isEmpty() ? QStringLiteral("applications:/") + e.appId : e.item.url().toString();
}

int FolderModel::indexOfUrl(const QString &url) const
{
    if (!m_indexValid) {
        m_index.clear();
        m_index.reserve(m_rows.size());
        for (int i = 0; i < m_rows.size(); ++i)
            m_index.insert(urlOf(m_rows.at(i)), i);
        m_indexValid = true;
    }
    const auto it = m_index.constFind(url);
    if (it != m_index.cend())
        return it.value();
    // not a canonical spelling (e.g. an unencoded path from QML): compare as URLs
    const QUrl u(url);
    const QString canon = u.toString();
    if (canon != url) {
        const auto again = m_index.constFind(canon);
        if (again != m_index.cend())
            return again.value();
    }
    return -1;
}

QString FolderModel::urlAt(int row) const
{
    return row >= 0 && row < m_rows.size() ? urlOf(m_rows.at(row)) : QString();
}

QStringList FolderModel::urlsInRange(int from, int to) const
{
    QStringList out;
    const int a = std::max(0, std::min(from, to));
    const int b = std::min(int(m_rows.size()) - 1, std::max(from, to));
    out.reserve(std::max(0, b - a + 1));
    for (int i = a; i <= b; ++i)
        out.append(urlOf(m_rows.at(i)));
    return out;
}

bool FolderModel::isDirAt(int row) const
{
    return row >= 0 && row < m_rows.size() && m_rows.at(row).appId.isEmpty() && m_rows.at(row).item.isDir();
}

int FolderModel::findPrefix(const QString &prefix, int from) const
{
    const int n = int(m_rows.size());
    if (prefix.isEmpty() || n == 0)
        return -1;
    from = std::clamp(from, 0, n - 1);
    for (int k = 0; k < n; ++k) {
        const int i = (from + k) % n;
        if (m_rows.at(i).name.startsWith(prefix, Qt::CaseInsensitive))
            return i;
    }
    return -1;
}

QString FolderModel::dragUris(const QStringList &urls) const
{
    QStringList out;
    out.reserve(urls.size());
    for (const QString &u : urls) {
        const int r = indexOfUrl(u);
        if (r >= 0 && m_rows.at(r).appId.isEmpty())
            out.append(m_rows.at(r).item.mostLocalUrl().toString());
        else
            out.append(u);
    }
    return out.join(QStringLiteral("\r\n"));
}

QStringList FolderModel::localUrlsInRange(int from, int to) const
{
    QStringList out;
    for (int r = std::max(0, std::min(from, to)); r <= std::max(from, to) && r < m_rows.size(); ++r)
        out.append(m_rows.at(r).appId.isEmpty() ? m_rows.at(r).item.mostLocalUrl().toString() : urlAt(r));
    return out;
}

int FolderModel::indexOfName(const QString &name) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).depth == 0 && m_rows.at(i).name == name)
            return i;
    return -1;
}

QStringList FolderModel::names() const
{
    QStringList out;
    for (const Entry &e : m_rows)
        if (e.depth == 0)
            out.append(e.item.isNull() ? e.name : e.item.name());
    for (const Entry &e : m_pending)
        out.append(e.item.name());
    return out;
}

qint64 FolderModel::totalSize() const
{
    qint64 t = 0;
    for (const Entry &e : m_rows)
        if (!e.item.isNull() && !e.item.isDir())
            t += qint64(e.item.size());
    return t;
}

void FolderModel::setUrl(const QUrl &url)
{
    if (url == m_url)
        return;
    m_url = url;
    Q_EMIT urlChanged();
    startListing();
}

void FolderModel::setSearch(const QString &s)
{
    if (s == m_search)
        return;
    m_search = s;
    Q_EMIT searchChanged();
    startListing();
}

void FolderModel::setSearchEverywhere(bool v)
{
    if (v == m_searchEverywhere)
        return;
    m_searchEverywhere = v;
    Q_EMIT searchChanged();
    if (!m_search.isEmpty())
        startListing();
}

QUrl FolderModel::searchUrl(const QUrl &folder, const QString &text, bool everywhere)
{
    // QUrlQuery takes what it is given as encoded already: "%41" in a name would be searched as "A"
    const auto encoded = [](const QString &t) { return QString::fromLatin1(QUrl::toPercentEncoding(t)); };
    QUrlQuery q;
    if (everywhere || !folder.isLocalFile()) {
        // Baloo (baloosearch:/, its index of the home folder): names and contents, like Spotlight
        q.addQueryItem(QStringLiteral("query"), encoded(text));
        QUrl u(QStringLiteral("baloosearch:/"));
        u.setQuery(q);
        return u;
    }
    // KIO's filenamesearch worker (kio-extras): recursive name search below the current folder
    q.addQueryItem(QStringLiteral("search"), encoded(text));
    q.addQueryItem(QStringLiteral("url"), encoded(folder.toString(QUrl::FullyEncoded)));
    q.addQueryItem(QStringLiteral("checkContent"), QStringLiteral("no"));
    QUrl u(QStringLiteral("filenamesearch:"));
    u.setQuery(q);
    return u;
}

QUrl FolderModel::smartTarget(const QUrl &smart)
{
    const QUrlQuery q(smart);
    const QString in = q.queryItemValue(QStringLiteral("in"), QUrl::FullyDecoded);
    return searchUrl(QUrl(in), q.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded), in.isEmpty());
}

void FolderModel::setShowHidden(bool v)
{
    if (v == m_showHidden)
        return;
    m_showHidden = v;
    Q_EMIT showHiddenChanged();
    startListing();
}

void FolderModel::setSortRole(const QString &r)
{
    if (r == m_sortRole)
        return;
    m_sortRole = r;
    Q_EMIT sortChanged();
    resort();
}

void FolderModel::setSortAscending(bool a)
{
    if (a == m_ascending)
        return;
    m_ascending = a;
    Q_EMIT sortChanged();
    resort();
}

void FolderModel::reload()
{
    m_forceReload = true;
    startListing();
}

void FolderModel::setLoading(bool l)
{
    if (l == m_loading)
        return;
    m_loading = l;
    Q_EMIT loadingChanged();
}

FolderModel::Entry FolderModel::makeEntry(const KFileItem &item, int depth) const
{
    Entry e;
    e.item = item;
    e.name = item.text();
    e.key = collator().sortKey(e.name);
    e.depth = depth;
    if (depth == 0)
        e.group = groupOf(e);
    return e;
}

bool FolderModel::lessThan(const Entry &a, const Entry &b) const
{
    // the name order breaks every tie, so sorting is total and stable across reloads
    auto byName = [](const Entry &x, const Entry &y) {
        if (x.key && y.key) {
            const int c = x.key->compare(*y.key);
            if (c != 0)
                return c < 0;
        }
        return x.name < y.name;
    };
    if (a.group != b.group && a.depth == 0 && b.depth == 0)   // headings keep their order whichever way items are sorted
        return a.group.rank != b.group.rank ? a.group.rank < b.group.rank : a.group.title < b.group.title;
    int c = 0;
    if (m_sortRole == u"modified" || m_sortRole == u"created") {
        const auto which = m_sortRole == u"created" ? KFileItem::CreationTime : KFileItem::ModificationTime;
        const QDateTime ta = a.item.isNull() ? QDateTime() : a.item.time(which);
        const QDateTime tb = b.item.isNull() ? QDateTime() : b.item.time(which);
        c = ta < tb ? -1 : (tb < ta ? 1 : 0);
    } else if (m_sortRole == u"size") {
        const qint64 sa = sizeOf(a), sb = sizeOf(b);
        c = sa < sb ? -1 : (sb < sa ? 1 : 0);
    } else if (m_sortRole == u"tags") {
        const FinderUtil::Group ta = FinderUtil::tagGroup(tagsOf(a)), tb = FinderUtil::tagGroup(tagsOf(b));
        c = ta.rank != tb.rank ? (ta.rank < tb.rank ? -1 : 1) : ta.title.compare(tb.title);
    } else if (m_sortRole == u"kind") {
        auto kind = [](const Entry &x) {
            if (!x.appId.isEmpty())
                return QStringLiteral("Application");
            if (x.kind.isEmpty())
                x.kind = x.item.isDir() ? QStringLiteral("Folder") : x.item.mimeComment();
            return x.kind;
        };
        c = collator().compare(kind(a), kind(b));
    }
    if (c == 0)
        return m_ascending ? byName(a, b) : byName(b, a);
    return m_ascending ? c < 0 : c > 0;
}

void FolderModel::startListing()
{
    for (auto *j : std::as_const(m_childJobs))
        j->kill();
    m_childJobs.clear();
    m_flush.stop();
    m_resortSizes.stop();
    stopAddingUp();
    m_sizes.clear();
    m_pending.clear();
    beginResetModel();
    m_rows.clear();
    endResetModel();
    Q_EMIT countChanged();
    if (!m_error.isEmpty()) {
        m_error.clear();
        Q_EMIT errorChanged();
    }
    if (m_lister && (!m_url.isValid() || m_url.isEmpty() || isVirtualApps(m_url))) {
        // nothing of the old folder may arrive any more: Column view empties the window's own model while that still lists, and
        // 10,000 files went into it one by one, unseen
        m_lister->disconnect(this);
        m_lister->stop();
        m_lister->deleteLater();
        m_lister = nullptr;
    }
    if (!m_url.isValid() || m_url.isEmpty()) {
        setLoading(false);
        return;
    }
    m_listStart = QDateTime::currentMSecsSinceEpoch();
    if (isVirtualApps(m_url)) {
        listApplications();
        return;
    }
    if (!m_lister) {
        m_lister = new KCoreDirLister;
        m_lister->setDelayedMimeTypes(true);   // name-based mime first: 10k folders list without sniffing
        m_lister->setAutoUpdate(true);
        m_lister->setAutoErrorHandlingEnabled(false);
        connect(m_lister, &KCoreDirLister::itemsAdded, this, &FolderModel::onItemsAdded);
        connect(m_lister, &KCoreDirLister::itemsDeleted, this, &FolderModel::onItemsDeleted);
        connect(m_lister, &KCoreDirLister::refreshItems, this, &FolderModel::onRefreshItems);
        connect(m_lister, qOverload<>(&KCoreDirLister::completed), this, &FolderModel::onCompleted);
        connect(m_lister, qOverload<>(&KCoreDirLister::canceled), this, [this] {
            if (!m_opening)   // openUrl() ends the listing before this one: the new one has only begun
                onCompleted();
        });
        connect(m_lister, &KCoreDirLister::jobError, this, [this](KIO::Job *job) {
            if (m_url.scheme() == u"tags")   // Baloo's tags:/ fails for a tag nothing carries yet: show it empty
                return;
            m_error = FinderUtil::folderErrorText(job->error(), m_url, FinderUtil::displayName(m_url, QDir::homePath()), job->errorString());
            Q_EMIT errorChanged();
        });
    }
    m_lister->setShowHiddenFiles(m_showHidden);
    watchFolder();
    QUrl target = m_url;
    if (!m_search.isEmpty())
        target = searchUrl(m_url, m_search, m_searchEverywhere);
    else if (m_url.scheme() == u"smart")   // a saved search (FinderConfig::addSmartFolder)
        target = smartTarget(m_url);
    setLoading(true);
    // Navigation uses KCoreDirLister's cache (kept current by KDirWatch), so going back/forward or reopening a
    // folder doesn't wait for a fresh KIO listing; reload() and searches always list again.
    const bool fresh = m_forceReload || !m_search.isEmpty() || !m_url.isLocalFile();
    m_forceReload = false;
    m_opening = true;
    m_lister->openUrl(target, fresh ? KCoreDirLister::Reload : KCoreDirLister::NoFlags);
    m_opening = false;
}

void FolderModel::listApplications()
{
    const QVariantList appRows = FolderModel::apps()->all();
    QList<Entry> rows;
    rows.reserve(appRows.size());
    for (const QVariant &v : appRows) {
        const QVariantMap m = v.toMap();
        Entry e;
        e.name = m.value(QStringLiteral("name")).toString();
        if (!m_search.isEmpty() && !e.name.contains(m_search, Qt::CaseInsensitive))
            continue;
        e.appId = m.value(QStringLiteral("appId")).toString();
        e.appIcon = m.value(QStringLiteral("icon")).toString();
        e.key = collator().sortKey(e.name);
        e.group = groupOf(e);
        rows.append(e);
    }
    std::stable_sort(rows.begin(), rows.end(), [this](const Entry &a, const Entry &b) { return lessThan(a, b); });
    beginResetModel();
    m_rows = rows;
    endResetModel();
    Q_EMIT countChanged();
    m_listMs = QDateTime::currentMSecsSinceEpoch() - m_listStart;
    setLoading(false);
    Q_EMIT completed();
}

void FolderModel::onItemsAdded(const QUrl &, const KFileItemList &items)
{
    if (m_loading) {   // stream: merge batches every m_flush ms instead of re-sorting per batch
        m_pending.reserve(m_pending.size() + items.size());
        for (const KFileItem &it : items)
            m_pending.append(makeEntry(it, 0));
        if (!m_flush.isActive())
            m_flush.start();
        return;
    }
    // live updates after the listing: one sorted insert each, so that selection and position stay
    const bool flat = std::none_of(m_rows.cbegin(), m_rows.cend(), [](const Entry &e) { return e.depth > 0; });
    for (const KFileItem &it : items) {
        Entry e = makeEntry(it, 0);
        const int pos = flat ? int(std::upper_bound(m_rows.cbegin(), m_rows.cend(), e, [this](const Entry &a, const Entry &b) { return lessThan(a, b); }) - m_rows.cbegin())
                             : insertPos(e, 0, int(m_rows.size()), 0);
        beginInsertRows({}, pos, pos);
        m_rows.insert(pos, e);
        endInsertRows();
        addUp({e});
    }
    Q_EMIT countChanged();
}

void FolderModel::flushPending()
{
    if (m_pending.isEmpty())
        return;
    QList<Entry> merged = m_rows;
    merged.append(m_pending);
    m_pending.clear();
    std::sort(merged.begin(), merged.end(), [this](const Entry &a, const Entry &b) { return lessThan(a, b); });
    beginResetModel();
    m_rows = std::move(merged);
    endResetModel();
    Q_EMIT countChanged();
}

void FolderModel::onCompleted()
{
    m_flush.stop();
    flushPending();
    m_listMs = QDateTime::currentMSecsSinceEpoch() - m_listStart;
    setLoading(false);
    addUp(m_rows);
    Q_EMIT completed();
}

// The lister says nothing when the folder itself goes (deleted, renamed, moved to the Trash).
void FolderModel::watchFolder()
{
    const QString path = m_url.isLocalFile() ? QDir::cleanPath(m_url.toLocalFile()) : QString();
    if (path == m_watched)
        return;
    if (!m_watch) {
        m_watch = new KDirWatch(this);
        connect(m_watch, &KDirWatch::deleted, this, [this](const QString &gone) {
            // not at once: some programs replace a folder by a new one of the same name
            if (gone == m_watched)
                QTimer::singleShot(200, this, [this, gone] { if (gone == m_watched && !QFileInfo::exists(gone)) Q_EMIT folderGone(); });
        });
    }
    if (!m_watched.isEmpty())
        m_watch->removeDir(m_watched);
    m_watched = path;
    if (!path.isEmpty())
        m_watch->addDir(path);
}

void FolderModel::onItemsDeleted(const KFileItemList &items)
{
    for (const KFileItem &it : items) {
        for (int i = 0; i < m_rows.size(); ++i) {
            if (m_rows.at(i).depth == 0 && m_rows.at(i).item.url() == it.url()) {
                const int end = subtreeEnd(i);
                beginRemoveRows({}, i, end - 1);
                m_rows.remove(i, end - i);
                endRemoveRows();
                break;
            }
        }
        m_pending.removeIf([&](const Entry &e) { return e.item.url() == it.url(); });
    }
    Q_EMIT countChanged();
}

void FolderModel::onRefreshItems(const QList<QPair<KFileItem, KFileItem>> &items)
{
    for (const auto &p : items) {
        for (int i = 0; i < m_rows.size(); ++i) {
            if (m_rows.at(i).item.url() != p.first.url())
                continue;
            const int depth = m_rows.at(i).depth;
            const bool expanded = m_rows.at(i).expanded;
            Entry e = makeEntry(p.second, depth);
            e.expanded = expanded;
            if (depth > 0)
                e.group = m_rows.at(i).group;
            addUp({e});
            if ((e.name == m_rows.at(i).name && e.group == m_rows.at(i).group) || depth > 0) {
                m_rows[i] = e;
                Q_EMIT dataChanged(index(i), index(i));
            } else {   // renamed: move to its new sorted slot (children go with it)
                const int end = subtreeEnd(i);
                QList<Entry> moved = m_rows.mid(i, end - i);
                moved[0] = e;
                beginRemoveRows({}, i, end - 1);
                m_rows.remove(i, end - i);
                endRemoveRows();
                const int pos = insertPos(e, 0, int(m_rows.size()), 0);
                beginInsertRows({}, pos, pos + int(moved.size()) - 1);
                for (int k = 0; k < moved.size(); ++k)
                    m_rows.insert(pos + k, moved.at(k));
                endInsertRows();
            }
            break;
        }
    }
}

int FolderModel::subtreeEnd(int row) const
{
    const int depth = m_rows.at(row).depth;
    int end = row + 1;
    while (end < m_rows.size() && m_rows.at(end).depth > depth)
        ++end;
    return end;
}

int FolderModel::insertPos(const Entry &e, int from, int to, int depth) const
{
    int i = from;
    while (i < to) {
        if (m_rows.at(i).depth == depth && lessThan(e, m_rows.at(i)))
            return i;
        i = m_rows.at(i).depth == depth ? subtreeEnd(i) : i + 1;
    }
    return to;
}

void FolderModel::resort()
{
    if (m_rows.isEmpty())
        return;
    // rebuild the tree: sort each sibling group, keep expanded subtrees under their parents
    struct Node { Entry e; QList<int> kids; };
    QList<Node> nodes;
    nodes.reserve(m_rows.size());
    QList<int> roots, stack;
    FinderUtil::Group group;
    for (Entry &e : m_rows) {
        if (e.depth == 0)
            group = groupOf(e);
        e.group = group;
        nodes.append({e, {}});
        const int idx = int(nodes.size()) - 1;
        while (!stack.isEmpty() && nodes.at(stack.last()).e.depth >= e.depth)
            stack.removeLast();
        if (stack.isEmpty())
            roots.append(idx);
        else
            nodes[stack.last()].kids.append(idx);
        stack.append(idx);
    }
    auto cmp = [&](int a, int b) { return lessThan(nodes.at(a).e, nodes.at(b).e); };
    QList<Entry> out;
    out.reserve(m_rows.size());
    std::function<void(QList<int> &)> emitGroup = [&](QList<int> &group) {
        std::sort(group.begin(), group.end(), cmp);
        for (int i : group) {
            out.append(nodes.at(i).e);
            emitGroup(nodes[i].kids);
        }
    };
    emitGroup(roots);
    beginResetModel();
    m_rows = std::move(out);
    endResetModel();
}

void FolderModel::toggleExpanded(int row)
{
    if (row < 0 || row >= m_rows.size() || m_rows.at(row).item.isNull() || !m_rows.at(row).item.isDir())
        return;
    Entry &e = m_rows[row];
    if (e.expanded) {
        const int end = subtreeEnd(row);
        if (end > row + 1) {
            beginRemoveRows({}, row + 1, end - 1);
            m_rows.remove(row + 1, end - row - 1);
            endRemoveRows();
        }
        e.expanded = false;
        Q_EMIT dataChanged(index(row), index(row), {ExpandedRole});
        Q_EMIT countChanged();
        return;
    }
    e.expanded = true;
    Q_EMIT dataChanged(index(row), index(row), {ExpandedRole});
    const QUrl dir = e.item.url();
    const int depth = e.depth + 1;
    auto *job = KIO::listDir(dir, KIO::HideProgressInfo,
                             m_showHidden ? KIO::ListJob::ListFlag::IncludeHidden : KIO::ListJob::ListFlags());
    m_childJobs.insert(dir, job);
    auto *batch = new QList<Entry>;
    connect(job, &KIO::ListJob::entries, this, [this, batch, dir, depth](KIO::Job *, const KIO::UDSEntryList &list) {
        for (const KIO::UDSEntry &u : list) {
            const QString n = u.stringValue(KIO::UDSEntry::UDS_NAME);
            if (n == u"." || n == u"..")
                continue;
            KFileItem it(u, dir, true, true);
            if (!m_showHidden && it.isHidden())
                continue;
            batch->append(makeEntry(it, depth));
        }
    });
    connect(job, &KJob::result, this, [this, batch, dir](KJob *) {
        m_childJobs.remove(dir);
        std::sort(batch->begin(), batch->end(), [this](const Entry &a, const Entry &b) { return lessThan(a, b); });
        int prow = -1;
        for (int i = 0; i < m_rows.size(); ++i)
            if (m_rows.at(i).item.url() == dir && m_rows.at(i).expanded) {
                prow = i;
                break;
            }
        if (prow >= 0 && !batch->isEmpty() && subtreeEnd(prow) == prow + 1) {
            for (Entry &e : *batch)
                e.group = m_rows.at(prow).group;
            addUp(*batch);
            beginInsertRows({}, prow + 1, prow + int(batch->size()));
            for (int k = 0; k < batch->size(); ++k)
                m_rows.insert(prow + 1 + k, batch->at(k));
            endInsertRows();
            Q_EMIT countChanged();
        }
        delete batch;
    });
}
