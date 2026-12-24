#pragma once
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// Finder preferences in ~/.config/shelf/finder.json: the view per folder (IDEA.md 6.1 "per-folder view memory"),
// path/status bar toggles, hidden files and the sidebar width. Writes are debounced; the file is read once.
class FinderConfig : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool showPathBar READ showPathBar WRITE setShowPathBar NOTIFY changed)
    Q_PROPERTY(bool showStatusBar READ showStatusBar WRITE setShowStatusBar NOTIFY changed)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY changed)
    Q_PROPERTY(bool showPreview READ showPreview WRITE setShowPreview NOTIFY changed)
    Q_PROPERTY(QStringList recentFolders READ recentFolders NOTIFY changed)
    // Go > Connect to Server: favourites and the last address connected to
    Q_PROPERTY(QStringList servers READ servers NOTIFY changed)
    Q_PROPERTY(QString lastServer READ lastServer WRITE setLastServer NOTIFY changed)
    Q_PROPERTY(QString defaultView READ defaultView WRITE setDefaultView NOTIFY changed)

public:
    explicit FinderConfig(QObject *parent = nullptr);
    explicit FinderConfig(const QString &file, QObject *parent = nullptr);   // tests
    ~FinderConfig() override;
    static QString defaultFile();

    // "icons" | "list" | "columns" | "gallery"
    Q_INVOKABLE QString viewFor(const QUrl &url) const;
    Q_INVOKABLE void setView(const QUrl &url, const QString &view);
    static bool validView(const QString &view);

    // how a folder is shown: {sortRole, sortAscending, groupBy, iconSize, folderSizes}; what it has no setting for comes from
    // the defaults (View Options > Use as Defaults)
    Q_INVOKABLE QVariantMap options(const QUrl &url) const;
    Q_INVOKABLE void setOption(const QUrl &url, const QString &key, const QVariant &value);
    Q_INVOKABLE void useAsDefaults(const QUrl &url);
    static bool validOption(const QString &key, const QVariant &value);

    bool showPreview() const { return m_preview; }
    void setShowPreview(bool v);
    QStringList recentFolders() const { return m_recentFolders; }   // Go > Recent Folders, the latest first
    Q_INVOKABLE void addRecentFolder(const QString &url);
    Q_INVOKABLE void clearRecentFolders();

    bool showPathBar() const { return m_pathBar; }
    bool showStatusBar() const { return m_statusBar; }
    bool showHidden() const { return m_hidden; }
    QString defaultView() const { return m_defaultView; }
    void setShowPathBar(bool v);
    void setShowStatusBar(bool v);
    void setShowHidden(bool v);
    void setDefaultView(const QString &v);

    QStringList servers() const { return m_servers; }
    Q_INVOKABLE void addServer(const QString &url);
    Q_INVOKABLE void removeServer(const QString &url);
    QString lastServer() const { return m_lastServer; }
    void setLastServer(const QString &url);

    Q_INVOKABLE void save();   // flush now (also on destruction)

Q_SIGNALS:
    void changed();

private:
    void load();
    void scheduleSave();
    static QString key(const QUrl &url);
    QString m_file;
    QHash<QString, QString> m_views;
    QHash<QString, QVariantMap> m_options;
    QVariantMap m_defaults;
    QStringList m_recentFolders;
    bool m_preview = false;
    QStringList m_servers;
    QString m_lastServer;
    bool m_pathBar = false;
    bool m_statusBar = false;
    bool m_hidden = false;
    QString m_defaultView = QStringLiteral("icons");
    QTimer m_saveTimer;
    bool m_dirty = false;
};
