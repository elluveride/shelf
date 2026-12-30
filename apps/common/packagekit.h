#pragma once
// PackageKit (Arch's packages) over the system bus: one object per transaction. Used by the App Store and the shell's "Move to Trash".
// Arch can't add a package to a system that isn't up to date, and PackageKit's InstallPackages takes the package lists as they
// are. UpdatePackages with the new package's id does all of it in one step behind one password: it fetches the lists, updates
// everything and installs the package. When the password isn't given, not even the lists have changed. (docs/packagekit.md)
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <functional>

namespace packagekit
{

struct Update {
    QString name, version, repo;
};

struct Result {
    bool ok = false;
    bool cancelled = false;   // by the user: the password sheet or Stop
    QString error;            // for people
};

class Transaction : public QObject
{
    Q_OBJECT
public:
    explicit Transaction(QObject *parent = nullptr);

    void getUpdates();                                                  // no password; pacman's own lists stay as they are
    void installAndUpdate(const QString &package, const QString &repo); // to update only: any installed package (the list can't be empty)
    void installAndUpdate(const QStringList &packages);                 // "extra/git"
    void installFiles(const QStringList &files);                        // built on this computer, so unsigned: always asks for the password
    void remove(const QString &package);                                // with what only it needed
    void cancel();                                                      // PackageKit refuses once packages are being written
    const QList<Update> &updates() const { return m_updates; }

    static void setCacheDir(const QString &dir);    // tests; PackageKit's own is /var/cache/PackageKit/alpm

Q_SIGNALS:
    void progress(double fraction);
    void done(const packagekit::Result &result);    // once; the object deletes itself afterwards

private Q_SLOTS:
    void onPackage(uint info, const QString &id, const QString &summary);
    void onError(uint code, const QString &details);
    void onFinished(uint exit, uint runtime);
    void onProperties(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void begin(const QString &method, const QVariantList &args);
    void finish(const Result &r);
    QString m_path;
    QList<Update> m_updates;
    Result m_result;
    bool m_over = false, m_stop = false;
    qint64 m_checkFrom = 0;     // getUpdates: seconds since 1970
};

bool present();                                         // installed (running or not)
QString errorText(uint code, const QString &details);
QString withoutRelease(const QString &version);         // "6.8.4-3" -> "6.8.4"

// Shelf's KWin plugins and apps are built for one KWin and one Qt. The first of them that would change its version (not only its
// package release): then the update has to go through shelf-update, which builds Shelf again.
QString wouldBreakShelf(const QList<Update> &updates, const QHash<QString, QString> &installed);
bool needsRestart(const QList<Update> &updates);        // the kernel or the graphics driver

} // namespace packagekit
