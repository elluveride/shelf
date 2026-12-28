#pragma once
#include <KFileItem>
#include <QAbstractListModel>
#include <QCollatorSortKey>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>
#include <memory>
#include <optional>

#include "finderutil.h"

class KCoreDirLister;
class KDirWatch;
class AppsModel;
namespace KIO { class ListJob; }

// One Finder location as a flat list model: a KCoreDirLister listing (any KIO URL: file, trash, recentlyused,
// network, filenamesearch for search), or the virtual "applications:/" folder (installed .desktop apps, via the
// shell's AppsModel). List view's disclosure triangles insert a folder's children below it (depth role).
// Large folders (10,000+ entries) stream in: batches are merged on a timer while listing, sorted with
// precomputed collation keys, and the slow per-item bits (kind, icon) are computed lazily in data().
class FolderModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    // search This Mac (Baloo's index, names and contents) instead of names below the current folder; locations
    // that aren't local folders (Recents, Trash, tags) always search This Mac
    Q_PROPERTY(bool searchEverywhere READ searchEverywhere WRITE setSearchEverywhere NOTIFY searchChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(QString sortRole READ sortRole WRITE setSortRole NOTIFY sortChanged)
    Q_PROPERTY(bool sortAscending READ sortAscending WRITE setSortAscending NOTIFY sortChanged)
    // "" | name | kind | modified | created | size | tags: items come under headings (role "group")
    Q_PROPERTY(QString groupBy READ groupBy WRITE setGroupBy NOTIFY sortChanged)
    // add up what is in each folder, in the background (View Options > Calculate all sizes)
    Q_PROPERTY(bool folderSizes READ folderSizes WRITE setFolderSizes NOTIFY folderSizesChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(qint64 listMs READ listMs NOTIFY loadingChanged)   // time to the completed listing (perf gate)

public:
    enum Role {
        NameRole = Qt::UserRole + 1, UrlRole, PathRole, IsDirRole, SizeRole, SizeTextRole, ModifiedRole,
        ModifiedTextRole, KindRole, MimeRole, IconNameRole, ThumbableRole, DepthRole, ExpandedRole, AppIdRole,
        AppIconRole, HiddenRole, ExtensionRole, TargetUrlRole, IsLinkRole, TagsRole, GroupRole
    };
    Q_ENUM(Role)

    explicit FolderModel(QObject *parent = nullptr);
    ~FolderModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QUrl url() const { return m_url; }
    void setUrl(const QUrl &url);
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    bool searchEverywhere() const { return m_searchEverywhere; }
    void setSearchEverywhere(bool v);
    // the URL a search lists (public for tests)
    static QUrl searchUrl(const QUrl &folder, const QString &text, bool everywhere);
    static QUrl smartTarget(const QUrl &smart);   // what a saved search (smart:/Name?q=words&in=folder) lists
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool v);
    QString sortRole() const { return m_sortRole; }
    void setSortRole(const QString &r);
    bool sortAscending() const { return m_ascending; }
    void setSortAscending(bool a);
    QString groupBy() const { return m_groupBy; }
    void setGroupBy(const QString &g);
    bool folderSizes() const { return m_folderSizes; }
    void setFolderSizes(bool on);
    // the headings, for a view that lays them out itself: [{title, first, count}]
    Q_INVOKABLE QVariantList groups() const;
    Q_INVOKABLE void refreshTags();
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    qint64 listMs() const { return m_listMs; }

    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE int indexOfUrl(const QString &url) const;
    Q_INVOKABLE int indexOfName(const QString &name) const;
    Q_INVOKABLE void toggleExpanded(int row);
    Q_INVOKABLE void reload();
    Q_INVOKABLE QStringList names() const;   // top-level names (new folder / paste naming)
    // Cheap per-row/range accessors for selection code: get() builds a map of every role (mime sniffing, kind
    // lookup), which made select-all, shift-ranges, rubber bands and type-select O(n) heavyweight calls.
    Q_INVOKABLE QString urlAt(int row) const;
    Q_INVOKABLE QStringList urlsInRange(int from, int to) const;   // inclusive, either order
    Q_INVOKABLE bool isDirAt(int row) const;
    // First row at or after `from` (wrapping) whose name starts with `prefix`, case-insensitively; -1 if none.
    Q_INVOKABLE int findPrefix(const QString &prefix, int from = 0) const;
    // text/uri-list for a drag: each URL mapped to where the item really lives (search results, recents).
    Q_INVOKABLE QString dragUris(const QStringList &urls) const;
    Q_INVOKABLE QStringList localUrlsInRange(int from, int to) const;   // the same for rows, beside urlsInRange()
    // Total bytes of the listed files (status bar), and how many entries are folders.
    Q_INVOKABLE qint64 totalSize() const;

    static bool isVirtualApps(const QUrl &url) { return url.scheme() == u"applications"; }
    static AppsModel *apps();   // one shared AppsModel (shell/backend/apps.cpp) per process

Q_SIGNALS:
    void urlChanged();
    void searchChanged();
    void showHiddenChanged();
    void sortChanged();
    void folderSizesChanged();
    void loadingChanged();
    void countChanged();
    void errorChanged();
    void completed();
    void folderGone();   // the folder itself was deleted or moved away

private:
    struct Entry {
        KFileItem item;           // null for application entries
        QString name;             // display name
        std::optional<QCollatorSortKey> key;
        int depth = 0;
        bool expanded = false;
        QString appId;             // applications:/ entries
        mutable QString appIcon;   // their icon; for a .desktop file its app's, read when first shown
        mutable QString kind;     // lazily filled
        mutable std::optional<QStringList> tags;
        FinderUtil::Group group;  // what is in an opened folder has that folder's
    };
    Entry makeEntry(const KFileItem &item, int depth) const;
    bool lessThan(const Entry &a, const Entry &b) const;
    void startListing();
    void listApplications();
    void flushPending();
    void resort();
    void onItemsAdded(const QUrl &dir, const KFileItemList &items);
    void onItemsDeleted(const KFileItemList &items);
    void onRefreshItems(const QList<QPair<KFileItem, KFileItem>> &items);
    void onCompleted();
    void setLoading(bool l);
    const QStringList &tagsOf(const Entry &e) const;
    qint64 sizeOf(const Entry &e) const;   // -1 = not known
    FinderUtil::Group groupOf(const Entry &e) const;
    void addUp(const QList<Entry> &entries);
    void stopAddingUp();
    void sizeArrived(const QString &path, qint64 bytes);
    int insertPos(const Entry &e, int from, int to, int depth) const;   // sorted slot among `depth` siblings
    int subtreeEnd(int row) const;                                       // one past the last descendant
    QString urlOf(const Entry &e) const;
    void invalidateIndex() { m_indexValid = false; }

    // url string -> row, rebuilt lazily after any row change (indexOfUrl runs per key press / selection step)
    mutable QHash<QString, int> m_index;
    mutable bool m_indexValid = false;

    KCoreDirLister *m_lister = nullptr;
    void watchFolder();
    KDirWatch *m_watch = nullptr;
    QString m_watched;
    QUrl m_url;
    QString m_search;
    bool m_searchEverywhere = false;
    bool m_showHidden = false;
    QString m_sortRole = QStringLiteral("name");
    bool m_ascending = true;
    QString m_groupBy;
    bool m_folderSizes = false;
    QHash<QString, qint64> m_sizes;        // local path -> bytes
    struct SizeRun;                        // shared with the thread that adds up
    std::shared_ptr<SizeRun> m_sizeRun;
    QTimer m_resortSizes;
    bool m_loading = false;
    bool m_forceReload = false;
    bool m_opening = false;   // inside KCoreDirLister::openUrl()
    QString m_error;
    QList<Entry> m_rows;
    QList<Entry> m_pending;   // streamed in while listing, merged by m_flush
    QTimer m_flush;
    qint64 m_listStart = 0;
    qint64 m_listMs = 0;
    QHash<QUrl, KIO::ListJob *> m_childJobs;
};
