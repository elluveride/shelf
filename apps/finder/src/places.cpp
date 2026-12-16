#include "places.h"

#include <KProtocolInfo>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QUrl>

#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDrive>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

Places::Places(QObject *parent)
    : QObject(parent)
{
    auto *n = Solid::DeviceNotifier::instance();
    connect(n, &Solid::DeviceNotifier::deviceAdded, this, &Places::refresh);
    connect(n, &Solid::DeviceNotifier::deviceRemoved, this, &Places::refresh);
    refresh();
}

QString Places::home() const
{
    return QDir::homePath();
}

QString Places::userName() const
{
    return QFileInfo(QDir::homePath()).fileName();
}

QString Places::folder(const QString &which) const
{
    static const QHash<QString, QStandardPaths::StandardLocation> map{
        {QStringLiteral("desktop"), QStandardPaths::DesktopLocation},
        {QStringLiteral("documents"), QStandardPaths::DocumentsLocation},
        {QStringLiteral("downloads"), QStandardPaths::DownloadLocation},
        {QStringLiteral("music"), QStandardPaths::MusicLocation},
        {QStringLiteral("pictures"), QStandardPaths::PicturesLocation},
        {QStringLiteral("videos"), QStandardPaths::MoviesLocation},
        {QStringLiteral("public"), QStandardPaths::PublicShareLocation}};
    if (!map.contains(which))
        return QDir::homePath();
    const QString p = QStandardPaths::writableLocation(map.value(which));
    return p.isEmpty() ? QDir::homePath() + u'/' + which.left(1).toUpper() + which.mid(1) : p;
}

QString Places::folderGlyph(const QString &path) const
{
    // Called for every folder delegate a view creates: QStandardPaths re-reads user-dirs.dirs on each call, so the
    // path -> glyph table is built once (7 file reads per folder icon made scrolling a big folder stutter).
    static const QHash<QString, QString> table = [this] {
        static const QList<QPair<QString, QString>> glyphs{
            {QStringLiteral("desktop"), QStringLiteral("menubar.dock.rectangle")},
            {QStringLiteral("documents"), QStringLiteral("doc")},
            {QStringLiteral("downloads"), QStringLiteral("arrow.down.circle")},
            {QStringLiteral("music"), QStringLiteral("music.note")},
            {QStringLiteral("pictures"), QStringLiteral("photo")},
            {QStringLiteral("videos"), QStringLiteral("film")},
            {QStringLiteral("public"), QStringLiteral("person.2")}};
        const QString home = QDir::cleanPath(QDir::homePath());
        QHash<QString, QString> t;
        for (const auto &g : glyphs) {
            const QString p = QDir::cleanPath(folder(g.first));
            if (p != home && !t.contains(p))
                t.insert(p, g.second);
        }
        return t;
    }();
    if (path.isEmpty())
        return {};
    return table.value(QDir::cleanPath(path));
}

void Places::refresh()
{
    QVariantList out;
    const QStorageInfo root = QStorageInfo::root();
    QString rootName = root.name();
    if (rootName.isEmpty())
        rootName = QSysInfo::prettyProductName().section(u' ', 0, 1);
    out.append(QVariantMap{{QStringLiteral("title"), rootName}, {QStringLiteral("url"), QStringLiteral("file:///")},
                           {QStringLiteral("symbol"), QStringLiteral("internaldrive")}, {QStringLiteral("ejectable"), false},
                           {QStringLiteral("udi"), QString()}});
    const auto devices = Solid::Device::listFromType(Solid::DeviceInterface::StorageAccess);
    for (const Solid::Device &d : devices) {
        const auto *access = d.as<Solid::StorageAccess>();
        if (!access)
            continue;
        if (!m_watched.contains(d.udi())) {
            m_watched.append(d.udi());
            connect(access, &Solid::StorageAccess::accessibilityChanged, this, &Places::refresh);
        }
        bool removable = false;
        for (Solid::Device p = d; p.isValid(); p = p.parent())
            if (const auto *drive = p.as<Solid::StorageDrive>()) {
                removable = drive->isRemovable() || drive->isHotpluggable();
                break;
            }
        const auto *volume = d.as<Solid::StorageVolume>();
        const bool mounted = access->isAccessible();
        // unmounted: only plugged-in drives with a file system (macOS mounts those itself; internal partitions
        // of other systems stay out of the sidebar)
        if (!mounted && (!removable || !volume || volume->isIgnored() || volume->usage() != Solid::StorageVolume::FileSystem))
            continue;
        const QString path = access->filePath();
        if (mounted && (path.isEmpty() || path == u"/" || path.startsWith(QStringLiteral("/boot")) || path == u"/efi"
                        || path.startsWith(QStringLiteral("/snap")) || path == QDir::homePath()))
            continue;
        QString title = volume && !volume->label().isEmpty() ? volume->label() : d.description();
        if (title.isEmpty())
            title = QFileInfo(path).fileName();
        out.append(QVariantMap{{QStringLiteral("title"), title},
                               {QStringLiteral("url"), mounted ? QUrl::fromLocalFile(path).toString() : QString()},
                               {QStringLiteral("symbol"), removable ? QStringLiteral("externaldrive") : QStringLiteral("internaldrive")},
                               {QStringLiteral("ejectable"), removable && mounted},
                               {QStringLiteral("mounted"), mounted},
                               {QStringLiteral("udi"), d.udi()}});
    }
    if (out != m_volumes) {
        m_volumes = out;
        Q_EMIT volumesChanged();
    }
}

QString Places::networkUrl() const
{
    if (KProtocolInfo::isKnownProtocol(QStringLiteral("network")))
        return QStringLiteral("network:/");
    if (KProtocolInfo::isKnownProtocol(QStringLiteral("remote")))
        return QStringLiteral("remote:/");
    return {};
}

void Places::mount(const QString &udi)
{
    Solid::Device d(udi);
    auto *access = d.as<Solid::StorageAccess>();
    if (!access)
        return;
    if (access->isAccessible()) {
        Q_EMIT mounted(udi, QUrl::fromLocalFile(access->filePath()).toString());
        return;
    }
    connect(access, &Solid::StorageAccess::setupDone, this,
            [this, udi](Solid::ErrorType error, const QVariant &message, const QString &) {
                Solid::Device dev(udi);
                const auto *a = dev.as<Solid::StorageAccess>();
                if (error == Solid::NoError && a && a->isAccessible())
                    Q_EMIT mounted(udi, QUrl::fromLocalFile(a->filePath()).toString());
                else if (error != Solid::NoError && error != Solid::UserCanceled)
                    Q_EMIT mountFailed(message.toString().isEmpty() ? QStringLiteral("The disk couldn\u2019t be opened.") : message.toString());
            }, Qt::SingleShotConnection);
    access->setup();
}

void Places::eject(const QString &udi)
{
    Solid::Device d(udi);
    if (auto *access = d.as<Solid::StorageAccess>())
        access->teardown();
}
