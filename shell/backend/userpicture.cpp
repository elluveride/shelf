#include "userpicture.h"
#include "ownart.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace UserPicture {
namespace {
QString envOr(const char *name, const QString &fallback)
{
    const QString v = qEnvironmentVariable(name);
    return v.isEmpty() ? fallback : v;
}
// PNG text tag on every picture Shelf writes: files without it are the owner's and get backed up first
const QString kTagKey = QStringLiteral("Software");
const QString kTagValue = QStringLiteral("Shelf Setup Assistant");
constexpr int kPictureSize = 512;
} // namespace

QVariantList available()
{
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStringList dirs{
        envOr("SHELF_ASSETS", data + QStringLiteral("/shelf/apple-assets")) + QStringLiteral("/user-pictures"),   // shelf-assets import
        QDir::homePath() + QStringLiteral("/apple-assets/user-pictures"),                                      // install.sh's raw copy
    };
    QSet<QByteArray> formats;
    for (const QByteArray &f : QImageReader::supportedImageFormats())
        formats.insert(f.toLower());
    QList<QPair<QString, QString>> found;   // display name, file
    QSet<QString> seen;
    for (const QString &dir : dirs) {
        QList<QPair<QString, QString>> here;
        QDirIterator it(dir, QDir::Files | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            if (!formats.contains(fi.suffix().toLower().toLatin1()) || fi.path().contains(QStringLiteral("/raw")))
                continue;
            QString name = fi.completeBaseName().replace(QLatin1Char('-'), QLatin1Char(' ')).replace(QLatin1Char('_'), QLatin1Char(' '));
            bool start = true;
            for (QChar &c : name) {   // "red rose" -> "Red Rose"
                if (start && c.isLetter())
                    c = c.toUpper();
                start = c.isSpace();
            }
            here.append({name, fi.filePath()});
        }
        std::sort(here.begin(), here.end());
        for (const auto &p : std::as_const(here))
            if (!seen.contains(p.first.toLower())) {
                seen.insert(p.first.toLower());
                found.append(p);
            }
    }
    if (found.isEmpty())     // packages without Apple's files bring Shelf's own
        for (const QFileInfo &fi : QDir(ownArtDir() + QStringLiteral("/pictures")).entryInfoList({QStringLiteral("*.svg")}, QDir::Files))
            found.append({fi.completeBaseName(), fi.filePath()});
    if (found.isEmpty()) {   // no Mac pictures: Plasma's FOSS avatars (mixing both sets looks odd)
        QDirIterator it(envOr("SHELF_SYSTEM_AVATARS", QStringLiteral("/usr/share/plasma/avatars")), QDir::Files | QDir::Readable,
                        QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            if (formats.contains(fi.suffix().toLower().toLatin1()) && !seen.contains(fi.completeBaseName().toLower())) {
                seen.insert(fi.completeBaseName().toLower());
                found.append({fi.completeBaseName(), fi.filePath()});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first.localeAwareCompare(b.first) < 0; });
    QVariantList out;
    for (const auto &[name, file] : std::as_const(found))
        out.append(QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("url"), QUrl::fromLocalFile(file)}});
    return out;
}

bool save(const QUrl &source)
{
    QImageReader reader(source.isLocalFile() ? source.toLocalFile() : source.toString());
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull())
        return false;
    const int side = std::min(img.width(), img.height());
    img = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side)
              .scaled(kPictureSize, kPictureSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
              .convertToFormat(QImage::Format_ARGB32);
    img.setText(kTagKey, kTagValue);

    const QString home = QDir::homePath();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    bool ok = true;
    for (const QString &name : {QStringLiteral(".face.icon"), QStringLiteral(".face")}) {
        const QString target = home + QLatin1Char('/') + name;
        if (QFileInfo::exists(target) && QImageReader(target).text(kTagKey) != kTagValue) {
            const QString backup = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf") + QStringLiteral("/backup/") + stamp;
            QDir().mkpath(backup);
            QFile::remove(backup + QLatin1Char('/') + name);
            QFile::copy(target, backup + QLatin1Char('/') + name);
        }
        QSaveFile out(target);
        if (!out.open(QIODevice::WriteOnly) || !img.save(&out, "PNG") || !out.commit()) {
            ok = false;
            continue;
        }
        // SDDM runs as its own user and reads ~/.face.icon (install.sh grants it +x on the home folder)
        QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
    return ok;
}

} // namespace UserPicture
