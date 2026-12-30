// App Store package backends (IDEA.md 6.7): one interface behind the Get / Open / Update button.
// FlatpakBackend (libflatpak) for Flathub, PackageKitBackend for Arch's repositories, AurBackend for the AUR. Tests use a fake.
//
// Every call returns immediately; results arrive as signals on the object's (GUI) thread.
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace appstore
{

struct InstalledApp {
    QString id;            // org.gimp.GIMP
    QString ref;           // app/org.gimp.GIMP/x86_64/stable
    QString origin;        // remote it came from
    QString installation;  // "user" or "system"; Arch: "arch" or "foreign"
    QString version;       // appdata version, may be empty
    quint64 installedSize = 0;
    bool updateAvailable = false;
    bool chosen = false;       // Arch: installed on purpose, not as a dependency
};

struct RemoteInfo {
    QString name;          // flathub
    QString installation;  // "user" / "system"
};

class PackageBackend : public QObject
{
    Q_OBJECT
public:
    enum class Operation { Install, Update, Uninstall };
    Q_ENUM(Operation)

    using QObject::QObject;
    ~PackageBackend() override = default;

    virtual QString name() const = 0;
    virtual bool available() const = 0;
    // Why the backend is unavailable (shown in the UI), empty when available
    virtual QString unavailableReason() const { return {}; }

    // Lists installed apps + update availability; answers with installedListed().
    virtual void listInstalled() = 0;
    // Runs one operation; reports progress() and finally finished(). Operations are queued and run one at a time.
    virtual void start(Operation op, const QString &id, const QString &ref, const QString &remote) = 0;
    virtual void cancel(const QString &id) { Q_UNUSED(id) }
    virtual bool launch(const QString &id) = 0;
    // What the user chose in the sheet that question() asked for
    virtual void answer(const QString &id, bool yes) { Q_UNUSED(id) Q_UNUSED(yes) }
    // Refreshes AppStream metadata where that needs no privileges; answers with metadataRefreshed().
    virtual void refreshMetadata() { Q_EMIT metadataRefreshed(false, QString()); }
    // Installation roots whose appstream/ directories the catalog reads (newest copy per remote wins).
    virtual QStringList appstreamRoots() const { return {}; }

Q_SIGNALS:
    void installedListed(const QList<appstore::InstalledApp> &apps);
    void progress(const QString &id, double fraction, const QString &status);
    void finished(const QString &id, bool ok, const QString &error);
    void metadataRefreshed(bool changed, const QString &error);
    // An operation goes on only after answer(): {title ("{app}" = its name), info, action, destructive}
    void question(const QString &id, const QVariantMap &sheet);
};

} // namespace appstore

Q_DECLARE_METATYPE(appstore::InstalledApp)
