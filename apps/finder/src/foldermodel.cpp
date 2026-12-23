#include "foldermodel.h"
#include "icons.h"
#include "apps.h"
#include "finderutil.h"

#include <KCoreDirLister>
#include <KIO/ListJob>
#include <QDir>
#include <QCollator>
#include <QDateTime>
#include <QMimeDatabase>
#include <QUrlQuery>
#include <algorithm>
#include <functional>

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
    delete m_lister;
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
            {HiddenRole, "hidden"}, {ExtensionRole, "extension"}, {TargetUrlRole, "targetUrl"}};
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
        return app || it.isDir() ? qint64(-1) : qint64(it.size());
    case SizeTextRole:
        return app || it.isDir() ? QStringLiteral("--") : FinderUtil::formatSize(qint64(it.size()));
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
    QUrlQuery q;
    if (everywhere || !folder.isLocalFile()) {
        // Baloo (baloosearch:/, its index of the home folder): names and contents, like Spotlight
        q.addQueryItem(QStringLiteral("query"), text);
        QUrl u(QStringLiteral("baloosearch:/"));
        u.setQuery(q);
        return u;
    }
    // KIO's filenamesearch worker (kio-extras): recursive name search below the current folder
    q.addQueryItem(QStringLiteral("search"), text);
    q.addQueryItem(QStringLiteral("url"), folder.toString());
    q.addQueryItem(QStringLiteral("checkContent"), QStringLiteral("no"));
    QUrl u(QStringLiteral("filenamesearch:"));
    u.setQuery(q);
    return u;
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
    int c = 0;
    if (m_sortRole == u"modified") {
        const QDateTime ta = a.item.isNull() ? QDateTime() : a.item.time(KFileItem::ModificationTime);
        const QDateTime tb = b.item.isNull() ? QDateTime() : b.item.time(KFileItem::ModificationTime);
        c = ta < tb ? -1 : (tb < ta ? 1 : 0);
    } else if (m_sortRole == u"size") {
        const qint64 sa = a.item.isNull() || a.item.isDir() ? -1 : qint64(a.item.size());
        const qint64 sb = b.item.isNull() || b.item.isDir() ? -1 : qint64(b.item.size());
        c = sa < sb ? -1 : (sb < sa ? 1 : 0);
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
    m_pending.clear();
    beginResetModel();
    m_rows.clear();
    endResetModel();
    Q_EMIT countChanged();
    if (!m_error.isEmpty()) {
        m_error.clear();
        Q_EMIT errorChanged();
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
        connect(m_lister, qOverload<>(&KCoreDirLister::canceled), this, &FolderModel::onCompleted);
        connect(m_lister, &KCoreDirLister::jobError, this, [this](KIO::Job *job) {
            if (m_url.scheme() == u"tags")   // Baloo's tags:/ fails for a tag nothing carries yet: show it empty
                return;
            m_error = FinderUtil::folderErrorText(job->error(), m_url, FinderUtil::displayName(m_url, QDir::homePath()), job->errorString());
            Q_EMIT errorChanged();
        });
    }
    m_lister->setShowHiddenFiles(m_showHidden);
    QUrl target = m_url;
    if (!m_search.isEmpty())
        target = searchUrl(m_url, m_search, m_searchEverywhere);
    setLoading(true);
    // Navigation uses KCoreDirLister's cache (kept current by KDirWatch), so going back/forward or reopening a
    // folder doesn't wait for a fresh KIO listing; reload() and searches always list again.
    const bool fresh = m_forceReload || !m_search.isEmpty() || !m_url.isLocalFile();
    m_forceReload = false;
    m_lister->openUrl(target, fresh ? KCoreDirLister::Reload : KCoreDirLister::NoFlags);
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
    for (const KFileItem &it : items) {   // live updates after the listing: one sorted insert each
        Entry e = makeEntry(it, 0);
        const int pos = insertPos(e, 0, int(m_rows.size()), 0);
        beginInsertRows({}, pos, pos);
        m_rows.insert(pos, e);
        endInsertRows();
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
    Q_EMIT completed();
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
            if (e.name == m_rows.at(i).name || depth > 0) {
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
    for (const Entry &e : std::as_const(m_rows)) {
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
            beginInsertRows({}, prow + 1, prow + int(batch->size()));
            for (int k = 0; k < batch->size(); ++k)
                m_rows.insert(prow + 1 + k, batch->at(k));
            endInsertRows();
            Q_EMIT countChanged();
        }
        delete batch;
    });
}
