#pragma once
#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QQmlEngine>
#include <QSettings>
#include <QTimer>

// A folder in the Dock (IDEA.md 5.2 Stacks): the folder's visible entries, sorted the way the stack's
// "Sort by" says, kept live with a watcher. Per-stack options (sort, Display as, View content as) persist in
// shell.conf [Stacks/<id>]. "Date Added" follows macOS's meaning (when the item arrived in this folder): on
// Linux that's the inode change time, which moves/renames into the folder update and edits don't.
class FolderStack : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString stackId READ stackId WRITE setStackId NOTIFY stackIdChanged)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString title READ title NOTIFY pathChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY optionsChanged)       // none|name|added|modified|created|kind
    Q_PROPERTY(QString displayAs READ displayAs WRITE setDisplayAs NOTIFY optionsChanged) // stack|folder
    Q_PROPERTY(QString viewAs READ viewAs WRITE setViewAs NOTIFY optionsChanged)       // automatic|fan|grid|list
    Q_PROPERTY(QString effectiveView READ effectiveView NOTIFY optionsChanged)
    Q_PROPERTY(int fanLimit READ fanLimit CONSTANT)

public:
    enum Roles { NameRole = Qt::UserRole + 1, FilePathRole, UrlRole, IconNameRole, IsDirRole, IsImageRole, DateRole, KindRole, ModifiedRole };
    Q_ENUM(Roles)

    explicit FolderStack(QObject *parent = nullptr);
    // tests: explicit settings file
    FolderStack(const QString &settingsFile, QObject *parent);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString stackId() const { return m_id; }
    void setStackId(const QString &id);
    QString path() const { return m_path; }
    void setPath(const QString &p);   // "downloads"/"documents"/"desktop" or a path ("~/" ok)
    QString title() const;
    int count() const { return m_items.size(); }
    QString sortBy() const { return m_sort; }
    void setSortBy(const QString &s);
    QString displayAs() const { return m_display; }
    void setDisplayAs(const QString &d);
    QString viewAs() const { return m_view; }
    void setViewAs(const QString &v);
    // Automatic: Fan while the items fit a fan (macOS fans up to ~15 with enough room), else Grid
    QString effectiveView() const;

    Q_INVOKABLE void open(int row) const;
    Q_INVOKABLE void reveal(int row) const;          // show in the file manager
    Q_INVOKABLE void openFolder() const;
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE void reload();
    // Re-reads the options from shell.conf (System Settings > Desktop & Dock changed them in another process)
    Q_INVOKABLE void reloadOptions();

    static constexpr int FanLimit = 15;
    int fanLimit() const { return FanLimit; }

Q_SIGNALS:
    void stackIdChanged();
    void pathChanged();
    void countChanged();
    void optionsChanged();
    // a finished file appeared in the folder (not on the first load): the Dock bounces the stack once
    void itemArrived(const QString &path);

private:
    struct Item { QString name, path, icon, kind; bool dir = false, image = false; QDateTime added, modified, created;
                  bool operator==(const Item &) const = default; };
    void loadOptions();
    void saveOption(const QString &key, const QString &value);
    void sortItems();
    void update(const QList<Item> &items);
    void watch();
    QString defaultSort() const;
    QString m_id, m_path, m_sort = QStringLiteral("added"), m_display = QStringLiteral("stack"), m_view = QStringLiteral("automatic");
    QList<Item> m_items;
    QSettings m_s;
    QFileSystemWatcher m_watch;
    QTimer m_debounce, m_rewatch;
    bool m_loaded = false;
};
