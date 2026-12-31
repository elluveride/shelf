#include "enginewallpapers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace shelf::engine {
static const QString kPrefix = u"wpe-"_s;
static const QString kApp = u"431960"_s;

// every steamapps folder: Steam's own (package, Flatpak, Snap) and the libraries on other disks it lists
static QStringList steamApps()
{
    QStringList out;
    QSet<QString> seen;
    const auto add = [&](const QString &dir) {
        const QString real = QFileInfo(dir).canonicalFilePath();
        if (real.isEmpty() || seen.contains(real))
            return false;
        seen.insert(real);
        out << real;
        return true;
    };
    static const QRegularExpression path(uR"re("path"\s+"((?:[^"\\]|\\.)*)")re"_s);
    for (const QString &root : {u".local/share/Steam"_s, u".steam/steam"_s, u".var/app/com.valvesoftware.Steam/.local/share/Steam"_s,
                                u"snap/steam/common/.local/share/Steam"_s}) {
        const QString apps = QDir::home().filePath(root + u"/steamapps"_s);
        if (!add(apps))
            continue;
        QFile f(apps + u"/libraryfolders.vdf"_s);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        auto it = path.globalMatch(QString::fromUtf8(f.read(1 << 20)));
        while (it.hasNext())
            add(it.next().captured(1).replace(u"\\\\"_s, u"\\"_s) + u"/steamapps"_s);
    }
    return out;
}

bool isName(const QString &wallpaper) { return wallpaper.startsWith(kPrefix) && !wallpaper.contains(u'/'); }

static QString cacheFile(const QString &name, const QString &ending)
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/wallpaper-engine/"_s + name + ending;
}
QString stillFile(const QString &name) { return cacheFile(name, u".jpg"_s); }
QString problemFile(const QString &name) { return cacheFile(name, u".problem"_s); }
QString player() { return QStandardPaths::findExecutable(u"linux-wallpaperengine"_s); }

static Wallpaper read(const QString &dir, bool *windowsOnly = nullptr)
{
    QFile f(dir + u"/project.json"_s);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QByteArray json = f.read(8 << 20);
    if (json.startsWith("\xEF\xBB\xBF"))
        json.remove(0, 3);
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const QString type = o.value(u"type"_s).toString().toLower();
    if (type != u"scene" && type != u"video" && type != u"web") {   // presets have no type of their own
        if (windowsOnly)
            *windowsOnly = type == u"application";
        return {};
    }
    Wallpaper w{kPrefix + QFileInfo(dir).fileName(), o.value(u"title"_s).toString().simplified(), type, dir, {}};
    if (w.title.isEmpty())
        w.title = QFileInfo(dir).fileName();
    const QString still = stillFile(w.name), preview = o.value(u"preview"_s).toString();
    if (QFileInfo::exists(still))
        w.still = QUrl::fromLocalFile(still);
    else if (!preview.isEmpty() && !preview.contains(u'/') && QFileInfo::exists(dir + u'/' + preview))
        w.still = QUrl::fromLocalFile(dir + u'/' + preview);
    return w;
}

static QStringList folders(const QString &apps)   // where wallpapers lie in one steamapps folder
{
    const QString projects = apps + u"/common/wallpaper_engine/projects/"_s;
    return {apps + u"/workshop/content/"_s + kApp, projects + u"myprojects"_s, projects + u"defaultprojects"_s};
}

Library library()
{
    Library lib;
    QSet<QString> seen;
    const QStringList roots = steamApps();
    lib.steam = !roots.isEmpty();
    for (const QString &apps : roots) {
        const QString assets = apps + u"/common/wallpaper_engine/assets"_s;
        if (lib.assets.isEmpty() && QFileInfo(assets).isDir())
            lib.assets = assets;
        for (const QString &folder : folders(apps)) {
            for (const QFileInfo &d : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                bool windowsOnly = false;
                const Wallpaper w = read(d.filePath(), &windowsOnly);
                lib.windowsOnly += windowsOnly;
                if (!w.isValid() || seen.contains(w.name))
                    continue;
                seen.insert(w.name);
                lib.wallpapers << w;
            }
        }
    }
    std::sort(lib.wallpapers.begin(), lib.wallpapers.end(), [](const Wallpaper &a, const Wallpaper &b) {
        const int c = a.title.localeAwareCompare(b.title);
        return c != 0 ? c < 0 : a.name < b.name;
    });
    return lib;
}

Wallpaper find(const QString &name)
{
    const QString folder = name.mid(kPrefix.size());
    if (!isName(name) || folder.isEmpty() || folder == u"." || folder == u"..")
        return {};
    for (const QString &apps : steamApps())
        for (const QString &in : folders(apps))
            if (const Wallpaper w = read(in + u'/' + folder); w.isValid())
                return w;
    return {};
}
}
