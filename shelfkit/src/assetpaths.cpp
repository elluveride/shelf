#include "assetpaths.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

AssetPaths::AssetPaths(QObject *parent)
    : QObject(parent)
{
    const QByteArray env = qgetenv("SHELF_ASSETS");
    m_root = env.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf/apple-assets")
        : QString::fromLocal8Bit(env);
}

bool AssetPaths::packPresent() const
{
    return QFileInfo::exists(m_root + QStringLiteral("/manifest.toml"));
}

QUrl AssetPaths::symbol(const QString &name) const
{
    const QString svg = m_root + QStringLiteral("/symbols/") + name + QStringLiteral(".svg");
    if (QFileInfo::exists(svg))
        return QUrl::fromLocalFile(svg);
    // Fallback: themed freedesktop icon. Dots become dashes: "gearshape.fill" -> "image://icon/gearshape-fill"
    QString fallback = name;
    fallback.replace(QLatin1Char('.'), QLatin1Char('-'));
    return QUrl(QStringLiteral("image://icon/") + fallback);
}

QUrl AssetPaths::branding(const QString &name) const
{
    const QDir dir(m_root + QStringLiteral("/raw/branding"));
    for (const QString &ext : {QStringLiteral(".svg"), QStringLiteral(".png")}) {
        const QString p = dir.filePath(name + ext);
        if (QFileInfo::exists(p))
            return QUrl::fromLocalFile(p);
    }
    return {};
}
