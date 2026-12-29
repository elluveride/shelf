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
#include "packagekitbackend.h"

#include <QDateTime>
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
    // An operation waits for an answer: {id, title, info, action, destructive, icon}; empty = nothing to ask
    Q_PROPERTY(QVariantMap question READ question NOTIFY questionChanged)
    Q_PROPERTY(bool systemChecking READ systemChecking NOTIFY revisionChanged)
    Q_PROPERTY(QString systemError READ systemError NOTIFY revisionChanged)
public:
    enum State { Unavailable, Get, Queued, Installing, Open, Update, Updating, Removing };
    Q_ENUM(State)

    explicit Store(PackageBackend *backend, QObject *parent = nullptr);
    ~Store() override;

    void setPackageKit(PackageKitBackend *pk);
    void setArchData(const QString &dir) { m_archData = dir; }   // archlinux-appstream-data's folder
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
    QVariantMap question() const { return m_question; }
    bool systemChecking() const { return m_systemChecking; }
    QString systemError() const { return m_systemError; }
    Q_INVOKABLE void answer(bool yes);
    // Arch's packages as one row ("arch:system"); asks the network at most every ten minutes unless `now`
    Q_INVOKABLE void checkSystem(bool now = false);
    Q_INVOKABLE QVariantMap systemUpdate() const;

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
    void questionChanged();
    void appStateChanged(const QString &id);
    void launched(const QString &id);

private:
    struct Job {
        PackageBackend::Operation op;
        bool started = false;
        double progress = 0;
    };
    PackageBackend *backendFor(const QString &id) const;
    void startOn(const QString &id, PackageBackend::Operation op, const InstalledApp &a);
    void merge();   // m_all + what is installed -> the catalog and m_installed
    void onQuestion(const QString &id, const QVariantMap &sheet);
    void onInstalled(const QList<InstalledApp> &apps);
    void onProgress(const QString &id, double fraction, const QString &status);
    void onFinished(const QString &id, bool ok, const QString &error);
    void bump(const QString &id = QString());
    void setMessage(const QString &m);
    QVariantMap brief(const CatalogEntry &e) const;
    QVariantMap briefInstalled(const InstalledApp &a) const;
    QVariantList curated(const QJsonObject &o) const;

    QPointer<PackageBackend> m_backend;
    QPointer<PackageKitBackend> m_packageKit;
    QString m_archData = QStringLiteral("/usr/share/swcatalog");
    QList<CatalogEntry> m_all;                  // both sources, before one of each app is chosen
    QStringList m_shown;
    QList<InstalledApp> m_flatpaks;
    QHash<QString, QString> m_packages;         // Arch package -> version
    QList<packagekit::Update> m_system;
    QDateTime m_systemChecked;
    bool m_systemChecking = false;
    QString m_systemError;
    QVariantMap m_question;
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
