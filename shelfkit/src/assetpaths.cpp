#include "assetpaths.h"

#include <QSettings>

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QVariantMap>

#include <algorithm>

static QString envOr(const char *var, const QString &fallback)
{
    const QByteArray env = qgetenv(var);
    return env.isEmpty() ? fallback : QString::fromLocal8Bit(env);
}

AssetPaths::AssetPaths(QObject *parent)
    : QObject(parent)
{
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    m_root = envOr("SHELF_ASSETS", data + QStringLiteral("/shelf/apple-assets"));
    m_placeholders = envOr("SHELF_PLACEHOLDERS", data + QStringLiteral("/shelf/placeholders"));
}

bool AssetPaths::packPresent() const
{
    return QFileInfo::exists(m_root + QStringLiteral("/manifest.toml"));
}

QUrl AssetPaths::symbol(const QString &name, const QColor &color) const
{
    return QUrl(QStringLiteral("image://symbol/") + name + QStringLiteral("?c=")
                + QString::fromLatin1(QUrl::toPercentEncoding(color.name(QColor::HexArgb))));
}

QUrl AssetPaths::symbolPalette(const QString &name, const QColor &color, const QColor &accent, const QColor &accent2) const
{
    const auto enc = [](const QColor &c) { return QString::fromLatin1(QUrl::toPercentEncoding(c.name(QColor::HexArgb))); };
    return QUrl(QStringLiteral("image://symbol/") + name + QStringLiteral("?c=") + enc(color) + QStringLiteral("&a=")
                + enc(accent) + QStringLiteral("&b=") + enc(accent2));
}

QUrl AssetPaths::branding(const QString &name) const
{
    const QDir dir(m_root + QStringLiteral("/raw/branding"));
    const QStringList exts{QStringLiteral(".svg"), QStringLiteral(".png")};
    for (const QString &ext : exts) {
        const QString p = dir.filePath(name + ext);
        if (QFileInfo::exists(p))
            return QUrl::fromLocalFile(p);
    }
    return {};
}

QUrl AssetPaths::wallpaper(const QString &name, bool dark) const
{
    // Pack: shelf-assets converts HEIC to wallpapers/<name>/<name>[-N].png; dynamic sets: first = light, last = dark.
    QDir packDir(m_root + QStringLiteral("/wallpapers/") + name);
    const QStringList frames = packDir.entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    if (!frames.isEmpty())
        return QUrl::fromLocalFile(packDir.filePath(dark ? frames.last() : frames.first()));
    const QString ph = m_placeholders + QStringLiteral("/wallpapers/golden-gate-placeholder-")
                       + (dark ? QStringLiteral("dark") : QStringLiteral("light")) + QStringLiteral(".png");
    return QFileInfo::exists(ph) ? QUrl::fromLocalFile(ph) : QUrl();
}

static QString titleFor(const QString &name)
{
    // "golden-gate-bridge-night" -> "Golden Gate Bridge Night"
    QStringList words = name.split(u'-', Qt::SkipEmptyParts);
    for (QString &w : words)
        w[0] = w[0].toUpper();
    return words.join(u' ');
}

QVariantList AssetPaths::wallpapers() const
{
    QVariantList out;
    bool haveDefault = false;
    const QDir root(m_root + QStringLiteral("/wallpapers"));
    QList<QPair<QString, QString>> sets;   // title, name
    for (const QString &name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        sets.append({titleFor(name), name});
    std::sort(sets.begin(), sets.end());
    for (const auto &[title, name] : std::as_const(sets)) {
        const QDir dir(root.filePath(name));
        const QStringList frames = dir.entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
        if (frames.isEmpty())
            continue;
        haveDefault = haveDefault || name == u"golden-gate";
        out.append(QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("title"), title},
                               {QStringLiteral("dynamic"), frames.size() > 1},
                               {QStringLiteral("light"), QUrl::fromLocalFile(dir.filePath(frames.first()))},
                               {QStringLiteral("dark"), QUrl::fromLocalFile(dir.filePath(frames.last()))}});
    }
    if (!haveDefault) {
        const QUrl light = wallpaper(QStringLiteral("golden-gate"), false), dark = wallpaper(QStringLiteral("golden-gate"), true);
        if (!light.isEmpty())
            out.prepend(QVariantMap{{QStringLiteral("name"), QStringLiteral("golden-gate")},
                                    {QStringLiteral("title"), QStringLiteral("Golden Gate")},
                                    {QStringLiteral("dynamic"), light != dark},
                                    {QStringLiteral("light"), light}, {QStringLiteral("dark"), dark}});
    }
    return out;
}

QString AssetPaths::appIconFile(const QString &name, int size) const
{
    // shelf-assets writes icons/Shelf/<s>x<s>/apps/shelf-<name>.png; pick the smallest size >= requested.
    const QString theme = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons/Shelf/");
    for (int s : {16, 22, 24, 32, 48, 64, 128, 256, 512, 1024}) {
        if (s < size && s != 1024)
            continue;
        const QString f = theme + QStringLiteral("%1x%1/apps/shelf-%2.png").arg(s).arg(name);
        if (QFileInfo::exists(f))
            return f;
    }
    const QString ph = m_placeholders + QStringLiteral("/icons/") + name + QStringLiteral(".png");
    return QFileInfo::exists(ph) ? ph : QString();
}

QUrl AssetPaths::sound(const QString &id) const
{
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStringList files{data + QStringLiteral("/sounds/shelf/stereo/shelf-") + id + QStringLiteral(".oga"),
                            m_placeholders + QStringLiteral("/sounds/") + id + QStringLiteral(".oga")};
    for (const QString &f : files) {
        if (QFileInfo::exists(f))
            return QUrl::fromLocalFile(f);
    }
    return {};
}

QString AssetPaths::titlebarDoubleClick() const
{
    // the user's kwinrc first, then the session defaults (XDG_CONFIG_DIRS, e.g. /etc/xdg/shelf)
    const QStringList files = QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, QStringLiteral("kwinrc"));
    for (const QString &f : files) {
        QSettings ini(f, QSettings::IniFormat);
        const QVariant v = ini.value(QStringLiteral("Windows/TitlebarDoubleClickCommand"));
        if (!v.isValid())
            continue;
        const QString c = v.toString();
        return c == u"Minimize" ? QStringLiteral("minimize") : c == u"Nothing" ? QStringLiteral("none") : QStringLiteral("zoom");
    }
    return QStringLiteral("zoom");
}
