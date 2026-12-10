// The App Store's model + controller for QML (context property `store`): catalog queries, featured content, and the
// per-app state machine behind the single Get / Open / Update button:
//
//   Get --install--> Queued --progress--> Installing --ok--> Open
//   Update --update--> Updating --ok--> Open            (any failure returns to the previous state)
//   Open --uninstall--> Removing --ok--> Get
//
// Installed/updatable state comes from the package backend (read-only listing); actions go through it too.
#pragma once

#include "backend.h"
#include "catalog.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QVariantMap>

namespace appstore
{

class Store : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY refreshingChanged)
    Q_PROPERTY(int appCount READ appCount NOTIFY catalogChanged)
    Q_PROPERTY(int catalogRevision READ catalogRevision NOTIFY catalogChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(QStringList updateIds READ updateIds NOTIFY revisionChanged)
    Q_PROPERTY(QStringList installedIds READ installedIds NOTIFY revisionChanged)
    Q_PROPERTY(bool installedKnown READ installedKnown NOTIFY revisionChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)
    Q_PROPERTY(QString packageKitStatus READ packageKitStatus CONSTANT)
public:
    enum State { Unavailable, Get, Queued, Installing, Open, Update, Updating, Removing };
    Q_ENUM(State)

    explicit Store(PackageBackend *backend, QObject *parent = nullptr);
    ~Store() override;

    void setPackageKit(PackageBackend *pk) { m_packageKit = pk; }
    // Curated Discover/section content (featured.json); a missing file just leaves Discover to the catalog order.
    bool loadFeatured(const QString &path);
    // Tests: put entries in directly instead of parsing appstream from the backend's installations.
    void setEntries(QList<CatalogEntry> entries);
    const Catalog &catalog() const { return m_catalog; }

    bool loading() const { return m_loading; }
    bool refreshing() const { return m_refreshing; }
    int appCount() const { return m_catalog.count(); }
    int catalogRevision() const { return m_catalogRevision; }
    int revision() const { return m_revision; }
    QStringList updateIds() const;
    QStringList installedIds() const;
    bool installedKnown() const { return m_installedKnown; }
    QString message() const { return m_message; }
    QString backendName() const;
    QString packageKitStatus() const;

    State state(const QString &id) const;
    // Startup: parse the catalog (async), list installed apps, refresh stale metadata (unless offline).
    Q_INVOKABLE void start(bool refreshMetadata = true);
    Q_INVOKABLE void reload();             // re-read appstream from disk (async)
    Q_INVOKABLE void refreshInstalled();   // re-list installed apps / updates
    Q_INVOKABLE void refreshMetadata();

    Q_INVOKABLE QVariantMap app(const QString &id) const;
    Q_INVOKABLE QVariantList apps(const QStringList &ids) const;
    Q_INVOKABLE QVariantList search(const QString &text, int limit = 60) const;
    Q_INVOKABLE QVariantList section(const QString &id, int limit = -1) const;
    Q_INVOKABLE QVariantMap sectionInfo(const QString &id) const;
    Q_INVOKABLE QVariantList categories() const;
    Q_INVOKABLE QVariantMap featured() const;
    Q_INVOKABLE QVariantList updates() const;
    Q_INVOKABLE QVariantList installed() const;

    Q_INVOKABLE QString stateName(const QString &id) const;
    Q_INVOKABLE double progress(const QString &id) const;
    Q_INVOKABLE void activate(const QString &id);   // the Get / Open / Update button
    Q_INVOKABLE bool install(const QString &id);
    Q_INVOKABLE bool update(const QString &id);
    Q_INVOKABLE bool uninstall(const QString &id);
    Q_INVOKABLE void cancel(const QString &id);
    Q_INVOKABLE int updateAll();
    Q_INVOKABLE void clearMessage();

Q_SIGNALS:
    void loadingChanged();
    void refreshingChanged();
    void catalogChanged();
    void revisionChanged();
    void messageChanged();
    void appStateChanged(const QString &id);
    void launched(const QString &id);

private:
    struct Job {
        PackageBackend::Operation op;
        bool started = false;
        double progress = 0;
    };
    void onInstalled(const QList<InstalledApp> &apps);
    void onProgress(const QString &id, double fraction, const QString &status);
    void onFinished(const QString &id, bool ok, const QString &error);
    void bump(const QString &id = QString());
    void setMessage(const QString &m);
    QVariantMap brief(const CatalogEntry &e) const;
    QVariantMap briefInstalled(const InstalledApp &a) const;
    QVariantList curated(const QJsonObject &o) const;

    QPointer<PackageBackend> m_backend;
    QPointer<PackageBackend> m_packageKit;
    Catalog m_catalog;
    QHash<QString, InstalledApp> m_installed;
    QHash<QString, Job> m_jobs;
    QJsonObject m_featured;
    bool m_loading = false;
    bool m_refreshing = false;
    bool m_installedKnown = false;
    int m_catalogRevision = 0;
    int m_revision = 0;
    int m_loadGeneration = 0;
    QString m_message;
};

} // namespace appstore
