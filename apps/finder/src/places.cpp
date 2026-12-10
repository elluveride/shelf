#include "places.h"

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
        if (!access || !access->isAccessible())
            continue;
        const QString path = access->filePath();
        if (path.isEmpty() || path == u"/" || path.startsWith(QStringLiteral("/boot")) || path == u"/efi"
            || path.startsWith(QStringLiteral("/snap")) || path == QDir::homePath())
            continue;
        bool removable = false;
        for (Solid::Device p = d; p.isValid(); p = p.parent())
            if (const auto *drive = p.as<Solid::StorageDrive>()) {
                removable = drive->isRemovable() || drive->isHotpluggable();
                break;
            }
        out.append(QVariantMap{{QStringLiteral("title"), d.description().isEmpty() ? QFileInfo(path).fileName() : d.description()},
                               {QStringLiteral("url"), QUrl::fromLocalFile(path).toString()},
                               {QStringLiteral("symbol"), removable ? QStringLiteral("externaldrive") : QStringLiteral("internaldrive")},
                               {QStringLiteral("ejectable"), removable},
                               {QStringLiteral("udi"), d.udi()}});
    }
    if (out != m_volumes) {
        m_volumes = out;
        Q_EMIT volumesChanged();
    }
}

void Places::eject(const QString &udi)
{
    Solid::Device d(udi);
    if (auto *access = d.as<Solid::StorageAccess>())
        access->teardown();
}
