#include "assetpaths.h"
#include "enginewallpapers.h"
#include "icons.h"
#include "../../shell/backend/ownart.h"

#include <QSettings>

#include <QColor>
#include <QDir>
#include <QFile>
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
    m_root = packDir();
    m_placeholders = placeholdersDir();
    connect(ShelfKit::IconWatcher::instance(), &ShelfKit::IconWatcher::changed, this, &AssetPaths::iconsChanged);
}

QString AssetPaths::packDir()
{
    return envOr("SHELF_ASSETS", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf/apple-assets"));
}

QString AssetPaths::placeholdersDir()
{
    return envOr("SHELF_PLACEHOLDERS", QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf/placeholders"));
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
    if (shelf::engine::isName(name))
        if (const QUrl still = shelf::engine::find(name).still; !still.isEmpty())
            return still;
    // Pack: shelf-assets converts HEIC to wallpapers/<name>/<name>[-N].png; dynamic sets: first = light, last = dark.
    QDir packDir(m_root + QStringLiteral("/wallpapers/") + name);
    const QStringList frames = packDir.entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    if (!frames.isEmpty())
        return QUrl::fromLocalFile(packDir.filePath(dark ? frames.last() : frames.first()));
    const QString own = ownArtDir() + QStringLiteral("/wallpapers/%1-") + (dark ? QStringLiteral("dark.jpg") : QStringLiteral("light.jpg"));
    for (const QString &n : {name, QStringLiteral("tide")})
        if (const QString f = own.arg(n); QFileInfo::exists(f))
            return QUrl::fromLocalFile(f);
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

QVariantMap AssetPaths::engineWallpapers() const
{
    const shelf::engine::Library lib = shelf::engine::library();
    QVariantList list;
    for (const shelf::engine::Wallpaper &w : lib.wallpapers) {
        QFile why(shelf::engine::problemFile(w.name));
        const bool failed = why.open(QIODevice::ReadOnly);
        list << QVariantMap{{QStringLiteral("name"), w.name}, {QStringLiteral("title"), w.title}, {QStringLiteral("type"), w.type},
                            {QStringLiteral("dynamic"), false}, {QStringLiteral("light"), w.still}, {QStringLiteral("dark"), w.still},
                            {QStringLiteral("failed"), failed}, {QStringLiteral("problem"), failed ? QString::fromUtf8(why.readAll()) : QString()}};
    }
    return {{QStringLiteral("steam"), lib.steam}, {QStringLiteral("player"), !shelf::engine::player().isEmpty()},
            {QStringLiteral("installed"), !lib.assets.isEmpty()}, {QStringLiteral("windowsOnly"), lib.windowsOnly}, {QStringLiteral("wallpapers"), list}};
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
    // Shelf's own set, where no pack brought the default: "tide" is what a new account has, so it goes by the default's name
    const QStringList own = haveDefault ? QStringList() : QDir(ownArtDir() + QStringLiteral("/wallpapers")).entryList({QStringLiteral("*-light.jpg")}, QDir::Files, QDir::Name);
    for (const QString &file : own) {
        const QString name = file.chopped(10);
        const QVariantMap set{{QStringLiteral("name"), name == u"tide" ? QStringLiteral("golden-gate") : name}, {QStringLiteral("title"), titleFor(name)},
                              {QStringLiteral("dynamic"), true}, {QStringLiteral("light"), wallpaper(name, false)}, {QStringLiteral("dark"), wallpaper(name, true)}};
        if (name == u"tide")
            out.prepend(set);
        else
            out.append(set);
    }
    if (!haveDefault && own.isEmpty()) {
        const QUrl light = wallpaper(QStringLiteral("golden-gate"), false), dark = wallpaper(QStringLiteral("golden-gate"), true);
        if (!light.isEmpty())
            out.prepend(QVariantMap{{QStringLiteral("name"), QStringLiteral("golden-gate")},
                                    {QStringLiteral("title"), QStringLiteral("Golden Gate")},
                                    {QStringLiteral("dynamic"), light != dark},
                                    {QStringLiteral("light"), light}, {QStringLiteral("dark"), dark}});
    }
    return out;
}

QUrl AssetPaths::icon(const QString &name, bool dark, bool fullCell, bool glass) const
{
    if (name.isEmpty())
        return {};
    QString url = QStringLiteral("image://appicon/") + QString::fromLatin1(QUrl::toPercentEncoding(name, "/"));
    QStringList q;
    if (dark)
        q << QStringLiteral("dark=1");
    if (fullCell)
        q << QStringLiteral("full=1");
    if (glass)
        q << QStringLiteral("glass=1");
    if (const int r = iconRevision(); r > 0)
        q << QStringLiteral("r=%1").arg(r);
    return QUrl(q.isEmpty() ? url : url + u'?' + q.join(u'&'));
}

QUrl AssetPaths::docIcon(const QString &fileName, const QString &mime, bool label) const
{
    const int r = iconRevision();
    return QUrl(QStringLiteral("image://docicon/") + ShelfKit::Icons::docKey(fileName, mime, label) + (r > 0 ? QStringLiteral("?r=%1").arg(r) : QString()));
}

QString AssetPaths::docIconName(const QString &fileName, const QString &mime) const
{
    return QStringLiteral("document:") + ShelfKit::Icons::docKey(fileName, mime, false);
}

QString AssetPaths::folderIcon(const QString &path, const QString &iconName) const { return ShelfKit::Icons::forFolder(path, iconName); }
QString AssetPaths::appIcon(const QString &desktopId, const QString &iconName) const { return ShelfKit::Icons::forApp(desktopId, iconName); }
QString AssetPaths::desktopFileIcon(const QString &path) const { return ShelfKit::Icons::forDesktopFile(path); }
bool AssetPaths::hasIcon(const QString &name) const { return ShelfKit::Icons::look(name).source != ShelfKit::Icons::Source::Letter; }
int AssetPaths::iconRevision() const { return ShelfKit::IconWatcher::instance()->revision(); }

QUrl AssetPaths::sound(const QString &id) const
{
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStringList files{data + QStringLiteral("/sounds/shelf/stereo/shelf-") + id + QStringLiteral(".oga"),
                            ownArtDir() + QStringLiteral("/sounds/") + id + QStringLiteral(".wav"), m_placeholders + QStringLiteral("/sounds/") + id + QStringLiteral(".wav")};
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
