// Arch's repositories through PackageKit (IDEA2.0 6.7); the AUR's finished packages too (AurBackend). Here an app's id is its package name, `ref` too, and
// `remote` is the repository. The one id kSystem stands for the update of the whole system: Arch knows no update of a single app.
#pragma once

#include "backend.h"
#include "packagekit.h"
#include "packages.h"

#include <QHash>
#include <QPointer>
#include <functional>

namespace appstore
{

class PackageKitBackend : public PackageBackend
{
    Q_OBJECT
public:
    static inline const QString kSystem = QStringLiteral("arch:system");

    explicit PackageKitBackend(QObject *parent = nullptr);

    QString name() const override { return QStringLiteral("PackageKit"); }
    bool available() const override { return m_present; }
    QString unavailableReason() const override;
    void listInstalled() override;      // every package: id = its name. Read from pacman, PackageKit isn't started for it.
                                        // installation: "arch", or "foreign" when no repository has it (the AUR, own builds)
    void start(Operation op, const QString &id, const QString &package, const QString &repo) override;
    void cancel(const QString &id) override;
    void answer(const QString &id, bool yes) override;
    bool launch(const QString &desktopId) override;

    void installPackages(const QString &id, const QStringList &packages);   // "extra/git", with the question about the system's updates
    void installFiles(const QString &id, const QStringList &files);         // finished packages on the disk; asks nothing but the password
    void listRepositories();            // every package pacman knows; answers with repositoriesListed()
    void listLaunchers();               // package -> its desktop file's id; answers with launchersListed()
    void details(const QString &package);   // pacman -Si, else -Qi; answers with detailsRead()
    void checkUpdates();                // answers with updatesListed()
    void setPacman(const QString &program) { m_pacman = program; }   // tests
    static bool canRemove(const QString &package) { return !package.startsWith(QLatin1String("shelf")); }

Q_SIGNALS:
    void repositoriesListed(const QList<appstore::pkg::RepoPackage> &packages);
    void launchersListed(const QHash<QString, QString> &launchers);
    void detailsRead(const QString &package, const QHash<QString, QString> &fields);
    void updatesListed(const QList<packagekit::Update> &updates, const QString &error);

private:
    struct Job {
        Operation op;
        QString id, package, repo;
        QStringList more, files;    // several packages (repo/name), or files
        bool asked = false;
        bool system() const { return id == kSystem; }
    };
    void next();
    void prepareInstall();
    void prepareRemoval();
    void run();
    void end(bool ok, const QString &error = QString());
    void pacman(const QStringList &args, std::function<void(int, const QString &, const QString &)> done);

    bool m_present = false;
    QString m_pacman = QStringLiteral("/usr/bin/pacman");
    QHash<QString, QString> m_installed;
    QList<Job> m_queue;                 // the first one is running
    bool m_busy = false;
    quint64 m_turn = 0;                 // a late answer about an older job is ignored
    QPointer<packagekit::Transaction> m_transaction;
};

} // namespace appstore
