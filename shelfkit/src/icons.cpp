#include "icons.h"
#include "assetpaths.h"
#include "../../shell/backend/inifile.h"
#include "providers.h"
#include "shelf_tokens.h"
#include "uifont.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QHash>
#include <QIcon>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QMimeDatabase>
#include <QMutex>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QTimer>
#include <QXmlStreamReader>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include <zlib.h>

using namespace Qt::StringLiterals;

namespace ShelfKit
{
namespace
{
namespace tk = shelf::tokens;

// ---------------------------------------------------------------- data (shelfkit/icons/*.json, compiled in)
struct Tile {
    QString symbol, art;               // art: "logos/x" or "own/x", an SVG in shelfkit/icons
    QColor top, bottom, darkInk;
    double scale = 0;
    bool keepDark = false;
};

struct Map {
    QHash<QString, QString> names;     // lower-case id / icon name / WM class -> Shelf name
    QHash<QString, Tile> tiles;
    QHash<QString, QString> folders;   // folder-<x> -> symbol
    QHash<QString, Tile> own;          // own.json: Shelf's drawings, for what the pack doesn't have
    QSet<QString> places;              // and those without a tile (folder, trash, drives)
    QHash<QString, QStringList> themeNames;   // Shelf name -> what other icon themes call it, best first
    QHash<QString, Icons::DocType> docs;
    QHash<QString, QString> docExt, docMime, docName;
};

QJsonObject readJson(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

const Map &map()
{
    static const Map m = [] {
        Map out;
        const QJsonObject j = readJson(u":/shelfkit/icons/icon-map.json"_s);
        const QJsonObject names = j[u"names"_s].toObject();
        for (auto it = names.begin(); it != names.end(); ++it)
            out.names.insert(it.key(), it.value().toString());
        const auto readTiles = [](const QJsonObject &from, const QString &dir, QHash<QString, Tile> &to) {
            const QJsonObject colors = from[u"colors"_s].toObject(), tiles = from[u"tiles"_s].toObject();
            for (auto it = tiles.begin(); it != tiles.end(); ++it) {
                const QJsonObject o = it.value().toObject();
                const QJsonArray bg = o[u"bg"_s].isString() ? colors[o[u"bg"_s].toString()].toArray() : o[u"bg"_s].toArray();
                const QString art = o[u"art"_s].toString();
                to.insert(it.key(), {o[u"symbol"_s].toString(), art.isEmpty() ? art : dir + art, QColor(bg.at(0).toString()), QColor(bg.at(1).toString()),
                                     QColor(o[u"darkInk"_s].toString()), o[u"scale"_s].toDouble(tk::appIcon_tileSymbol), o[u"keepDark"_s].toBool()});
            }
        };
        readTiles(j, u"logos/"_s, out.tiles);
        const QJsonObject drawn = readJson(u":/shelfkit/icons/own.json"_s);
        readTiles(drawn, u"own/"_s, out.own);
        for (const QJsonValue &v : drawn[u"places"_s].toArray())
            out.places.insert(v.toString());
        const QJsonObject folders = j[u"folders"_s].toObject();
        for (auto it = folders.begin(); it != folders.end(); ++it)
            out.folders.insert(it.key(), it.value().toString());
        const QJsonObject standard = j[u"themeNames"_s].toObject();
        for (auto it = standard.begin(); it != standard.end(); ++it)
            for (const QJsonValue &v : it.value().toArray())
                out.themeNames[it.key()] << v.toString();
        for (auto it = names.begin(); it != names.end(); ++it)
            if (QStringList &l = out.themeNames[it.value().toString()]; !l.contains(it.key()))
                l << it.key();
        const QJsonObject d = readJson(u":/shelfkit/icons/doc-types.json"_s);
        for (const QJsonValue &v : d[u"types"_s].toArray()) {
            const QJsonObject o = v.toObject();
            Icons::DocType t;
            t.id = o[u"id"_s].toString();
            t.symbol = o[u"symbol"_s].toString();
            t.art = o[u"art"_s].toString();
            t.sheet = o[u"sheet"_s].toString();
            t.tint = QColor(o[u"tint"_s].toString());
            t.bare = o[u"bare"_s].toBool();
            t.known = true;
            out.docs.insert(t.id, t);
            for (const QJsonValue &e : o[u"ext"_s].toArray())
                if (!out.docExt.contains(e.toString()))
                    out.docExt.insert(e.toString(), t.id);
            for (const QJsonValue &e : o[u"mime"_s].toArray())
                if (!out.docMime.contains(e.toString()))
                    out.docMime.insert(e.toString(), t.id);
        }
        const QJsonObject dn = d[u"names"_s].toObject();
        for (auto it = dn.begin(); it != dn.end(); ++it)
            out.docName.insert(it.key(), it.value().toString());
        return out;
    }();
    return m;
}

// ---------------------------------------------------------------- what is on disk (rescan() forgets it)
struct Plan {                          // how a foreign icon is fitted to the macOS shape
    enum Kind { Keep, Mask, Extend, Tint } kind = Keep;
    QRectF art;                        // the drawn part, as fractions of the image
    QColor top, bottom, darkTop, darkBottom;
    bool invertDark = false;           // black glyph: drawn light on the dark background
    double scale = 1;                  // of the body
};

struct OwnFile {
    QString file;
    bool asIs = false;
    qint64 stamp = 0;
    bool operator==(const OwnFile &) const = default;
};
struct Choice {                                        // shell.conf, [Appearance]
    QString folderColor, style, set, accent;
    bool operator==(const Choice &) const = default;
};

struct Disk {
    QHash<QString, QString> pack;                      // lower-case name -> <dir>/%1/<Name>.png
    QHash<QString, OwnFile> own;                       // ownKey() -> the user's own picture
    QHash<QString, QString> setFiles;                  // name -> file of the chosen icon set ("" = it has none)
    QHash<QString, QStringList> themeDirs;             // theme -> its folders, largest first
    QHash<QString, QString> themeFiles;                // icon name -> file ("" = none)
    QHash<QString, Plan> plans;
};
QMutex s_mutex;                                        // guards s_disk
std::optional<Disk> s_disk;
std::optional<Choice> s_choice;                        // guarded too

const std::array<int, 7> kSizes{16, 32, 64, 128, 256, 512, 1024};

QStringList packDirs()
{
    QStringList dirs;
    if (const QString env = qEnvironmentVariable("SHELF_ICONS"); !env.isEmpty())
        dirs << env;
    if (QCoreApplication::instance())                  // a build tree or a private prefix: <bin>/../share
        dirs << QDir::cleanPath(QCoreApplication::applicationDirPath() + u"/../share/shelf/icons"_s);
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation).mid(1))
        dirs << d + u"/shelf/icons"_s;
    dirs.removeDuplicates();
    return dirs;
}

QString overrideDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/icons"_s;
}

QString shellConf() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s; }
Choice readChoice()
{
    const IniFile conf(shellConf());
    const auto v = [&conf](const char *key) { return conf.value(u"Appearance/"_s + QLatin1StringView(key)).toString(); };
    Choice c{v("folderColor"), v("iconStyle").section(u'-', 0, 0), v("iconSet"), v("accent")};
    if (c.style != u"clear" && c.style != u"tinted")
        c.style.clear();                               // dark or not is the caller's to say
    if (c.style != u"tinted" || !c.folderColor.isEmpty())
        c.accent.clear();                              // makes no difference then
    if (c.set.contains(u'/') || c.set.startsWith(u'.'))
        c.set.clear();
    return c;
}

Choice choice()
{
    QMutexLocker lock(&s_mutex);
    if (!s_choice)
        s_choice = readChoice();
    return *s_choice;
}

QColor preset(const QString &wanted)
{
    const auto c = [](const tk::Rgba &v) { return QColor(v.r, v.g, v.b); };
    const std::pair<const char *, QColor> colors[] = {
        {"purple", c(tk::accent_presets_purple_light)}, {"pink", c(tk::accent_presets_pink_light)}, {"red", c(tk::accent_presets_red_light)},
        {"orange", c(tk::accent_presets_orange_light)}, {"yellow", c(tk::accent_presets_yellow_light)}, {"green", c(tk::accent_presets_green_light)},
        {"graphite", c(tk::accent_presets_graphite_light)}, {"thisMac", c(tk::accent_presets_thisMac_light)}};
    for (const auto &[name, color] : colors)
        if (wanted == QLatin1StringView(name))
            return color;
    return {};
}

QColor folderTint() { return preset(choice().folderColor); }

// File name of a user's picture: an icon can be called by a path, and a file name holds 255 bytes.
QString ownKey(const QString &name)
{
    const QByteArray plain = QUrl::toPercentEncoding(name.toLower(), " +@()").toLower();
    const QString key = QString::fromLatin1(plain.startsWith('.') ? "%2e" + plain.sliced(1) : plain);
    return key.size() <= 180 ? key : QString::fromLatin1(QCryptographicHash::hash(plain, QCryptographicHash::Sha256).toHex());
}

QHash<QString, OwnFile> ownFiles()
{
    QHash<QString, OwnFile> out;
    const QFileInfoList files = QDir(overrideDir()).entryInfoList({u"*.png"_s, u"*.svg"_s}, QDir::Files);
    for (const QFileInfo &f : files) {
        QString key = f.fileName().chopped(4).toLower();
        const bool fit = key.endsWith(u".fit");
        if (fit)
            key.chop(4);
        if (OwnFile &o = out[key]; o.file.isEmpty() || fit)
            o = {f.filePath(), !fit, f.lastModified().toMSecsSinceEpoch() ^ (f.size() << 20)};
    }
    return out;
}

OwnFile ownFile(const QString &name);

Disk &disk()   // s_mutex held
{
    if (s_disk)
        return *s_disk;
    s_disk.emplace();
    for (const QString &dir : packDirs()) {
        const QStringList files = QDir(dir + u"/16"_s).entryList({u"*.png"_s}, QDir::Files);
        for (const QString &f : files) {
            const QString key = f.chopped(4).toLower();
            if (!s_disk->pack.contains(key))
                s_disk->pack.insert(key, dir + u"/%1/"_s + f);
        }
    }
    const QSet<QString> shipped(s_disk->pack.keyBegin(), s_disk->pack.keyEnd());
    // icons imported with shelf-assets into the user's Shelf theme, for a build without the pack
    const QString theme = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/icons/Shelf/"_s;
    for (const QString &f : QDir(theme + u"1024x1024/apps"_s).entryList({u"shelf-*.png"_s}, QDir::Files))
        // (its Dark art only for icons the pack doesn't have: the two sets don't match)
        if (const QString key = f.sliced(6).chopped(4).toLower(), light = key.endsWith(u"-dark") ? key.chopped(5) : key;
            !shipped.contains(light) && !s_disk->pack.contains(key))
            s_disk->pack.insert(key, theme + u"%1x%1/apps/"_s + f);
    s_disk->own = ownFiles();
    return *s_disk;
}

OwnFile ownFile(const QString &name)
{
    const QString key = ownKey(name);
    QMutexLocker lock(&s_mutex);
    return disk().own.value(key);
}

QString packFile(const QString &name, int px)          // smallest size that is big enough
{
    QString pattern;
    {
        QMutexLocker lock(&s_mutex);
        const Disk &d = disk();
        pattern = d.pack.value(name.toLower());
    }
    if (pattern.isEmpty())
        return {};
    if (!pattern.contains(u"%1"))
        return pattern;
    QString best;                                      // small art isn't enlarged into the big folders
    for (const int s : kSizes) {
        const QString f = pattern.arg(s);
        if (!QFileInfo::exists(f))
            break;
        best = f;
        if (s >= px)
            break;
    }
    return best;
}

bool shelfHas(const QString &name)
{
    const Map &m = map();
    if (m.tiles.contains(name) || m.folders.contains(name) || m.own.contains(name) || m.places.contains(name))
        return true;
    const QString key = ownKey(name);
    QMutexLocker lock(&s_mutex);
    const Disk &d = disk();
    return d.pack.contains(name.toLower()) || d.own.contains(key);
}

// ---------------------------------------------------------------- files from anywhere
// Any app can name any file as its icon. A pipe or device would block the thread that draws every icon, a huge file fill
// the memory.
bool usable(const QString &file)
{
    const QFileInfo fi(file);
    return fi.isFile() && fi.size() > 0 && fi.size() <= 32 * 1024 * 1024;
}

// "data:image/png;base64,...": by what is in it, as Qt goes by that too
bool holdsPicture(QStringView href)
{
    const qsizetype comma = href.indexOf(u',');
    if (!href.startsWith("data:"_L1) || comma < 0 || !href.first(comma).contains("base64"_L1))
        return false;
    const QByteArray head = QByteArray::fromBase64(href.sliced(comma + 1).left(1024).toLatin1());
    for (const char *start : {"\x89PNG", "\xff\xd8\xff", "GIF8", "RIFF"})
        if (head.startsWith(start))
            return true;
    return false;
}

// How many shapes drawing an SVG means. Elements that use others, which use others, turn 2 KB into billions of shapes, and
// QtSvg draws them all. false = too many, in a circle or too deep.
bool harmless(const QByteArray &svg)
{
    constexpr double kMost = 200000;
    constexpr QChar kPaint(1);                         // marks a reference to a gradient, pattern, mask, ...
    struct Part { double shapes = 0; QHash<QString, int> uses; double total = -1; bool open = false; };
    QHash<QString, Part> parts;                        // by id; "" = the whole
    QStringList within{QString()};                     // the parts around the current element
    QList<bool> named;
    static const QRegularExpression url(u"url\\(\\s*['\"]?#([^)'\"]+)"_s);
    QXmlStreamReader xml(svg);
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QXmlStreamAttributes attributes = xml.attributes();
            const QString id = attributes.value("id"_L1).toString();
            named.append(!id.isEmpty());
            if (!id.isEmpty())
                within.append(id);
            if (named.size() > 256 || within.size() > 64)
                return false;
            QStringList uses;
            for (const QXmlStreamAttribute &a : attributes) {
                if (a.name() == "href"_L1) {
                    if (a.value().startsWith(u'#'))
                        uses << a.value().sliced(1).toString();
                    else if (xml.name() == "image"_L1 && !holdsPicture(a.value()))
                        return false;                  // a file of its choice, or another SVG that nobody has counted
                } else if (a.value().contains("url("_L1)) {
                    for (auto it = url.globalMatchView(a.value()); it.hasNext();)
                        uses << kPaint + it.next().captured(1);
                }
            }
            for (const QString &w : std::as_const(within)) {
                Part &p = parts[w];
                ++p.shapes;
                for (const QString &u : std::as_const(uses))
                    ++p.uses[u];
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (named.takeLast())
                within.removeLast();
        }
    }
    const auto total = [&parts](auto &&self, const QString &ref, int depth) -> double {
        const bool paint = ref.startsWith(kPaint);
        const QString id = paint ? ref.sliced(1) : ref;
        const auto it = parts.find(id);
        if (it == parts.end())
            return 0;
        if (it->total >= 0)
            return it->total;
        if (it->open && paint)
            return 0;                                  // Breeze gives a gradient and the shape it fills the same id
        if (it->open || depth > 64)
            return 2 * kMost;
        it->open = true;
        double n = it->shapes;
        const QHash<QString, int> uses = it->uses;
        for (auto u = uses.begin(); u != uses.end() && n <= kMost; ++u)
            n += u.value() * self(self, u.key(), depth + 1);
        Part &p = parts[id];
        p.open = false;
        return p.total = n;
    };
    return total(total, QString(), 0) <= kMost;
}

// The SVG in `file`, unpacked (.svgz); empty = not one to draw.
QByteArray readSvg(const QString &file)
{
    QFile f(file);
    if (!usable(file) || !f.open(QIODevice::ReadOnly))
        return {};
    QByteArray data = f.readAll();
    if (data.startsWith("\x1f\x8b")) {
        QByteArray out(16 * 1024 * 1024, Qt::Uninitialized);
        z_stream z{};
        z.next_in = reinterpret_cast<Bytef *>(data.data());
        z.avail_in = uInt(data.size());
        z.next_out = reinterpret_cast<Bytef *>(out.data());
        z.avail_out = uInt(out.size());
        if (inflateInit2(&z, 16 + MAX_WBITS) != Z_OK)
            return {};
        const int r = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        if (r != Z_STREAM_END)
            return {};
        out.truncate(qsizetype(z.total_out));
        out.squeeze();
        data = out;
    }
    return harmless(data) ? data : QByteArray();
}

int sizeOf(const QString &dir)   // ".../128x128@2/apps" -> 256, scalable -> 1024
{
    int best = 0;
    for (const QString &part : dir.split(u'/')) {
        if (part.startsWith(u"scalable"))
            best = std::max(best, 1024);
        const QString digits = part.section(u'@', 0, 0).section(u'x', 0, 0);
        bool ok = false;
        const int n = digits.toInt(&ok);
        if (ok)
            best = std::max(best, n * std::max(1, part.section(u'@', 1, 1).section(u'x', 0, 0).toInt()));
    }
    return best;
}

QStringList themeBases()
{
    QStringList out;
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        out << d + u"/icons/"_s;
    return out << QDir::homePath() + u"/.icons/"_s;
}

// The folders of a theme in every data directory, biggest icons first.
QStringList themeDirsOf(Disk &d, const QString &theme)
{
    auto it = d.themeDirs.constFind(theme);
    if (it != d.themeDirs.constEnd())
        return *it;
    static const QSet<QString> contexts{u"apps"_s, u"devices"_s, u"places"_s, u"categories"_s, u"preferences"_s, u"status"_s,
                                        u"mimetypes"_s, u"applets"_s, u"legacy"_s, u"emblems"_s};
    QList<QPair<int, QString>> found;
    for (const QString &base : themeBases()) {
        const QString root = base + theme;
        if (!QFileInfo::exists(root))
            continue;
        for (const QString &a : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            for (const QString &b : QDir(root + u'/' + a).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                if (contexts.contains(a) || contexts.contains(b))
                    found.append({sizeOf(a + u'/' + b), root + u'/' + a + u'/' + b + u'/'});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
    QStringList dirs;
    for (const auto &[size, dir] : std::as_const(found))
        if (!dir.contains(u"symbolic"_s))
            dirs << dir;
    d.themeDirs.insert(theme, dirs);
    return dirs;
}

QString findIn(Disk &d, const QString &theme, const QString &name)   // s_mutex held
{
    QString png;
    int pngSize = 0;
    for (const QString &dir : themeDirsOf(d, theme)) {
        if (pngSize >= 512)
            break;
        if (const QString svg = dir + name + u".svg"_s; QFileInfo::exists(svg) && QSvgRenderer(readSvg(svg)).isValid())
            return svg;                                // vector: crisp at every size
        if (const QString f = dir + name + u".png"_s; png.isEmpty() && usable(f)) {
            png = f;
            pngSize = QImageReader(f).size().width();
        }
    }
    return png;
}

struct ThemeInfo { QString title; QStringList parents; bool icons = false, hidden = false; };
ThemeInfo themeInfo(const QString &theme)
{
    ThemeInfo out;
    for (const QString &base : themeBases()) {
        QFile f(base + theme + u"/index.theme"_s);
        if (!usable(f.fileName()) || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        bool head = false;
        for (int n = 0; n < 4000 && !f.atEnd(); ++n) {
            const QString line = QString::fromUtf8(f.readLine(64 * 1024)).trimmed();
            const QString key = line.section(u'=', 0, 0).trimmed(), value = line.section(u'=', 1).trimmed();
            if (line.startsWith(u'['))
                head = line == u"[Icon Theme]";
            else if (!head)
                continue;
            else if (key == u"Name")
                out.title = value;
            else if (key == u"Hidden")
                out.hidden = value.compare(u"true", Qt::CaseInsensitive) == 0;
            else if (key == u"Directories")
                out.icons = !value.isEmpty();          // none: pointers only
            else if (key == u"Inherits")
                for (const QString &p : value.split(u',', Qt::SkipEmptyParts))
                    out.parents << p.trimmed();
        }
        break;
    }
    return out;
}

// The set's drawing of `names`, best name first. Its parents count (Papirus-Dark is little more than a pointer to Papirus), but
// not the sets every theme falls back to: what the set lacks is Shelf's.
QString setFile(const QString &set, const QString &key, const QStringList &names)
{
    QMutexLocker lock(&s_mutex);
    Disk &d = disk();
    if (auto it = d.setFiles.constFind(key); it != d.setFiles.constEnd())
        return *it;
    static const QStringList last{u"hicolor"_s, u"breeze"_s, u"breeze-dark"_s, u"Adwaita"_s, u"AdwaitaLegacy"_s, u"gnome"_s, u"Shelf"_s};
    QStringList themes{set};
    for (qsizetype i = 0; i < themes.size() && themes.size() < 8; ++i)
        for (const QString &p : themeInfo(themes.at(i)).parents)
            if (!last.contains(p) && !themes.contains(p) && !p.contains(u'/') && !p.startsWith(u'.'))
                themes << p;
    QString hit;
    for (const QString &theme : std::as_const(themes))
        for (const QString &n : names)
            if (hit.isEmpty() && !n.isEmpty() && !n.contains(u'/'))
                hit = findIn(d, theme, n);
    d.setFiles.insert(key, hit);
    return hit;
}

QString setFile(const QString &name)
{
    const QString set = choice().set;
    if (set.isEmpty())
        return {};
    QStringList names = map().themeNames.value(name);
    if (!names.contains(name))
        names << name;
    if (name.startsWith(u"folder-"))
        names << u"folder"_s;                          // its plain one beside its others, not one of Shelf's
    return setFile(set, name, names);
}

// The app's own art first (hicolor, pixmaps): the current theme's (Breeze's) drawing of it only if there is none.
QString themeFile(const QString &name)
{
    if (name.isEmpty())
        return {};
    if (QFileInfo(name).isAbsolute())
        return usable(name) ? name : QString();
    if (name.contains(u'/'))
        return {};
    QMutexLocker lock(&s_mutex);
    Disk &d = disk();
    if (auto it = d.themeFiles.constFind(name); it != d.themeFiles.constEnd())
        return *it;
    QString hit;
    const auto search = [&](const QString &theme) { return findIn(d, theme, name); };
    hit = search(u"hicolor"_s);
    if (hit.isEmpty())
        for (const QString &base : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            for (const QLatin1String ext : {".svg"_L1, ".png"_L1, ".xpm"_L1, ""_L1})
                if (const QString f = base + u"/pixmaps/"_s + name + ext; hit.isEmpty() && usable(f))
                    hit = f;
    for (const QString &theme : {QIcon::themeName(), u"breeze"_s, u"Adwaita"_s, u"AdwaitaLegacy"_s})
        if (hit.isEmpty() && !theme.isEmpty() && theme != u"hicolor")
            hit = search(theme);
    d.themeFiles.insert(name, hit);
    return hit;
}

// ---------------------------------------------------------------- drawing
// macOS icon grid (1024): the body is 824 x 824 at an inset of 100.
QRectF bodyRect(double s) { return QRectF(s * 100 / 1024, s * 100 / 1024, s * 824 / 1024, s * 824 / 1024); }

// Apple's continuous corner, fitted to the outline macOS 27's own icons share.
QPainterPath squircle(const QRectF &r)
{
    const double k = r.width() * tk::appIcon_corner;
    const auto corner = [&](QPainterPath &p, QPointF o, QPointF u, QPointF v) {   // o: corner, u/v: unit vectors along the edges
        const auto at = [&](double a, double b) { return o + u * (a * k) + v * (b * k); };
        p.lineTo(at(0, 1.528665));
        p.cubicTo(at(0, 1.088493), at(0, 0.868407), at(0.074911, 0.631494));
        p.cubicTo(at(0.169060, 0.372824), at(0.372824, 0.169060), at(0.631494, 0.074911));
        p.cubicTo(at(0.868407, 0), at(1.088493, 0), at(1.528665, 0));
    };
    QPainterPath p;
    p.moveTo(r.left(), r.center().y());
    corner(p, r.topLeft(), {1, 0}, {0, 1});
    corner(p, r.topRight(), {0, 1}, {-1, 0});
    corner(p, r.bottomRight(), {-1, 0}, {0, -1});
    corner(p, r.bottomLeft(), {0, -1}, {1, 0});
    p.closeSubpath();
    return p;
}

QImage blank(int px)
{
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

constexpr QPainter::RenderHints kSmooth = QPainter::Antialiasing | QPainter::SmoothPixmapTransform;

// The soft drop shadow and the light rim of a macOS 27 icon around `paint`, which fills the body.
template<typename F>
QImage plate(int px, bool dark, F paint)
{
    QImage out = blank(px);
    QPainter p(&out);
    p.setRenderHints(kSmooth);
    const QRectF body = bodyRect(px);
    const double u = px / 1024.0;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 5));
    for (double d = 22; d > 0; d -= 2.75)              // 86..953 px: Apple's shadow, 8 px down
        p.drawPath(squircle(body.adjusted(-d * u, (8 - d) * u, d * u, (8 + d) * u)));
    // the content is painted on its own layer and cut to the shape with an antialiased edge
    QImage face = blank(px);
    {
        QPainter f(&face);
        f.setRenderHints(kSmooth);
        paint(f, body);
        const double w = std::max(0.75, 7 * u);
        QLinearGradient rim(body.topLeft(), body.bottomLeft());
        const double a = dark ? 0.34 : 0.62;
        rim.setColorAt(0, QColor::fromRgbF(1, 1, 1, float(a)));
        rim.setColorAt(0.25, QColor::fromRgbF(1, 1, 1, float(a * 0.28)));
        rim.setColorAt(0.75, QColor::fromRgbF(1, 1, 1, float(a * 0.22)));
        rim.setColorAt(1, QColor::fromRgbF(1, 1, 1, float(a * 0.62)));
        f.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        f.setBrush(Qt::NoBrush);
        f.setPen(QPen(QBrush(rim), w));
        f.drawPath(squircle(body));
        QImage mask = blank(px);
        {
            QPainter m(&mask);
            m.setRenderHints(kSmooth);
            m.fillPath(squircle(body), Qt::black);
        }
        f.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        f.drawImage(0, 0, mask);
    }
    p.drawImage(0, 0, face);
    return out;
}

void fillBody(QPainter &p, const QRectF &body, const QColor &top, const QColor &bottom)
{
    QLinearGradient g(body.topLeft(), body.bottomLeft());
    g.setColorAt(0, top);
    g.setColorAt(1, bottom);
    p.fillRect(body.adjusted(-2, -2, 2, 2), g);
}

const QColor kDarkTop(0x31, 0x31, 0x34), kDarkBottom(0x15, 0x15, 0x17);   // Apple's Dark icon style background

// An SVG drawn into `where` (aspect kept); `currentColor` takes the ink.
void drawSvg(QPainter &p, QByteArray svg, const QRectF &where, const QColor &ink)
{
    svg.replace("accent2Color", "currentColor").replace("accentColor", "currentColor");
    svg.replace("currentColor", ink.name(QColor::HexRgb).toLatin1());
    QSvgRenderer r(svg);
    const QSizeF vb = r.viewBoxF().size();
    if (vb.isEmpty())
        return;
    const QSizeF s = vb.scaled(where.size(), Qt::KeepAspectRatio);
    p.save();
    p.setOpacity(p.opacity() * ink.alphaF());
    r.render(&p, QRectF(where.center() - QPointF(s.width() / 2, s.height() / 2), s));
    p.restore();
}

QRectF centred(const QRectF &in, double fraction)
{
    const QSizeF s = in.size() * fraction;
    return QRectF(in.center() - QPointF(s.width() / 2, s.height() / 2), s);
}

QByteArray artSvg(const QString &art)
{
    QFile f(u":/shelfkit/icons/"_s + art + u".svg"_s);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// A folder, the Trash, a disk of Shelf's own
QImage drawPlace(const QString &name, int px)
{
    QImage img = blank(px);
    QPainter p(&img);
    p.setRenderHints(kSmooth);
    drawSvg(p, artSvg(u"own/"_s + name), QRectF(0, 0, px, px), Qt::black);
    return img;
}

QImage drawTile(const Tile &t, int px, bool dark)
{
    const bool night = dark && !t.keepDark;
    QByteArray svg;
    if (t.art.isEmpty()) {
        svg = SymbolProvider::symbolSvg(t.symbol);
    } else {
        svg = artSvg(t.art);
    }
    // Dark style: a white glyph on a colour becomes a coloured glyph on black. A glyph on black stays white.
    QColor ink = Qt::white;
    if (night)
        ink = t.darkInk.isValid() ? t.darkInk : t.top.hsvSaturationF() > 0.25 ? t.top : QColor(0xf2, 0xf2, 0xf4);
    return plate(px, dark, [&](QPainter &p, const QRectF &body) {
        fillBody(p, body, night ? kDarkTop : t.top, night ? kDarkBottom : t.bottom);
        drawSvg(p, svg, centred(body, t.scale), ink);
    });
}

QImage drawLetter(const QString &name, int px, bool dark)
{
    // the last part of a reverse-DNS id, first letter
    const QString tail = name.section(u'.', -1).isEmpty() ? name : name.section(u'.', -1);
    QChar letter = u'?';
    for (const QChar c : tail)
        if (c.isLetterOrNumber()) { letter = c.toUpper(); break; }
    uint h = 5381;   // not qHash: the colour must not change between runs
    for (const QChar c : name.toLower())
        h = h * 33 + c.unicode();
    const QColor base = QColor::fromHsvF(float(h % 360) / 360.0f, 0.62f, 0.93f);
    const QColor low = QColor::fromHsvF(base.hsvHueF(), 0.80f, 0.72f);
    return plate(px, dark, [&](QPainter &p, const QRectF &body) {
        fillBody(p, body, dark ? kDarkTop : base, dark ? kDarkBottom : low);
        QFont f;                                       // part of the art, as on a Mac; the chosen font has what SF Pro lacks
        f.setFamilies({u"SF Pro Rounded"_s, UiFont::instance()->family(), u"Inter"_s});
        f.setWeight(QFont::Bold);
        f.setPixelSize(std::max(6, int(body.height() * 0.58)));
        QPainterPath glyph;
        glyph.addText(0, 0, f, QString(letter));
        const QRectF b = glyph.boundingRect();
        glyph.translate(body.center() - b.center());
        p.fillPath(glyph, dark ? base : QColor(Qt::white));
    });
}

QImage readImage(const QString &file, int px)
{
    if (file.endsWith(u".svg"_s, Qt::CaseInsensitive) || file.endsWith(u".svgz"_s, Qt::CaseInsensitive)) {
        QSvgRenderer r(readSvg(file));
        QImage img = blank(px);
        const QSizeF size = r.viewBoxF().isEmpty() ? QSizeF(r.defaultSize()) : r.viewBoxF().size();
        if (!r.isValid() || size.isEmpty())
            return {};
        const QSizeF s = size.scaled(QSizeF(px, px), Qt::KeepAspectRatio);
        QPainter p(&img);
        p.setRenderHints(kSmooth);
        r.render(&p, QRectF((px - s.width()) / 2, (px - s.height()) / 2, s.width(), s.height()));
        return img;
    }
    if (!usable(file))
        return {};
    QImageReader reader(file);
    const QSize real = reader.size();
    if (real.isValid() && std::max(real.width(), real.height()) > px)
        reader.setScaledSize(real.scaled(px, px, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    return reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

struct Pixel { double r, g, b, a, lum, chroma; };
Pixel pixel(const QImage &img, int x, int y)
{
    const QRgb c = qUnpremultiply(reinterpret_cast<const QRgb *>(img.constScanLine(y))[x]);
    const double r = qRed(c) / 255.0, g = qGreen(c) / 255.0, b = qBlue(c) / 255.0;
    return {r, g, b, qAlpha(c) / 255.0, 0.2126 * r + 0.7152 * g + 0.0722 * b, std::max({r, g, b}) - std::min({r, g, b})};
}

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t),
                            float(a.blueF() * (1 - t) + b.blueF() * t));
}

// How to make an app's own icon a macOS one, from a look at its pixels.
Plan planFor(const QString &file)
{
    const QImage img = readImage(file, 256);
    Plan plan;
    if (img.isNull())
        return plan;
    const int W = img.width(), H = img.height();
    int x0 = W, y0 = H, x1 = -1, y1 = -1, solid = 0;
    double lum = 0, chroma = 0, lumSq = 0;
    std::array<double, 24> hues{};
    double hueSum = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const Pixel q = pixel(img, x, y);
            if (q.a <= 0.5)
                continue;
            x0 = std::min(x0, x); x1 = std::max(x1, x);
            y0 = std::min(y0, y); y1 = std::max(y1, y);
            ++solid;
            lum += q.lum; lumSq += q.lum * q.lum; chroma += q.chroma;
            if (q.chroma > 0.12) {
                const float hue = QColor::fromRgbF(float(q.r), float(q.g), float(q.b)).hsvHueF();
                hues[std::size_t(std::clamp(int(hue * 24), 0, 23))] += q.chroma;
                hueSum += q.chroma;
            }
        }
    if (solid < 16)
        return plan;
    lum /= solid;
    chroma /= solid;
    const double w = x1 - x0 + 1, h = y1 - y0 + 1;
    plan.art = QRectF(double(x0) / W, double(y0) / H, w / W, h / H);
    const double fill = solid / (w * h);
    const bool square = std::abs(w - h) <= std::max(w, h) * 0.07;
    const auto at = [&](double fx, double fy) {
        return pixel(img, std::clamp(int(x0 + fx * (w - 1) + 0.5), 0, W - 1), std::clamp(int(y0 + fy * (h - 1) + 0.5), 0, H - 1));
    };
    const auto corners = [&](double d) { return std::array<double, 4>{at(d, d).a, at(1 - d, d).a, at(d, 1 - d).a, at(1 - d, 1 - d).a}; };
    const auto all = [](const std::array<double, 4> &v, auto test) { return std::all_of(v.begin(), v.end(), test); };
    const bool edges = at(0.5, 0.03).a > 0.8 && at(0.5, 0.97).a > 0.8 && at(0.03, 0.5).a > 0.8 && at(0.97, 0.5).a > 0.8;

    // already a macOS shape: round corners like Apple's, filled up to the arc (a circle isn't)
    if (square && edges && all(corners(0.04), [](double a) { return a < 0.4; }) && all(corners(0.12), [](double a) { return a > 0.8; })) {
        plan.kind = Plan::Keep;
        return plan;
    }
    // a square or a rounded rectangle: it becomes the body itself
    if (square && fill > 0.90 && edges) {
        plan.kind = Plan::Mask;
        return plan;
    }
    // a disc or another solid badge with an even rim: the rim's colour carries on to the edge of the icon
    if (square && fill > 0.74 && edges) {
        double r = 0, g = 0, b = 0, rr = 0, n = 0;
        std::array<double, 3> up{}, down{};
        double nu = 0, nd = 0;
        for (int i = 0; i < 72; ++i) {
            const double a = i * M_PI / 36, c = std::cos(a), s = std::sin(a);
            double t = 0.5;   // walk in from the outside to the first solid pixel, then a little further
            while (t > 0.2 && at(0.5 + c * t, 0.5 + s * t).a < 0.95)
                t -= 0.005;
            const Pixel q = at(0.5 + c * (t - 0.035), 0.5 + s * (t - 0.035));
            r += q.r; g += q.g; b += q.b; rr += q.r * q.r + q.g * q.g + q.b * q.b; ++n;
            auto &side = s < 0 ? up : down;
            (s < 0 ? nu : nd) += 1;
            side[0] += q.r; side[1] += q.g; side[2] += q.b;
        }
        const double spread = std::sqrt(std::max(0.0, rr / n - (r * r + g * g + b * b) / (n * n)));
        if (spread < 0.16) {
            plan.kind = Plan::Extend;
            plan.top = QColor::fromRgbF(float(up[0] / nu), float(up[1] / nu), float(up[2] / nu));
            plan.bottom = QColor::fromRgbF(float(down[0] / nd), float(down[1] / nd), float(down[2] / nd));
            plan.darkTop = plan.top;
            plan.darkBottom = plan.bottom;
            plan.scale = 0.96;
            return plan;
        }
    }
    // a free-standing logo: a background made from its main colour, light or dark, whichever it shows up on
    plan.kind = Plan::Tint;
    plan.scale = tk::appIcon_autoArt;
    const double spreadLum = std::sqrt(std::max(0.0, lumSq / solid - lum * lum));
    const bool grey = chroma < 0.09;
    const auto peak = std::size_t(std::max_element(hues.begin(), hues.end()) - hues.begin());
    const double share = hueSum > 0 ? (hues[peak] + hues[(peak + 1) % 24] + hues[(peak + 23) % 24]) / hueSum : 0;
    if (grey || share < 0.45) {                        // black, white, metal or many colours: neutral
        const bool light = lum > 0.72 && spreadLum < 0.22;
        plan.top = light ? QColor(0x5a, 0x62, 0x6e) : QColor(0xff, 0xff, 0xff);
        plan.bottom = light ? QColor(0x2c, 0x31, 0x3a) : QColor(0xe9, 0xe9, 0xee);
        plan.darkTop = kDarkTop;
        plan.darkBottom = kDarkBottom;
        plan.invertDark = grey && lum < 0.35;
        return plan;
    }
    const float hue = float((double(peak) + 0.5) / 24);
    const QColor main = QColor::fromHsvF(hue, 0.75f, 0.90f);
    const bool bright = lum > 0.68;                    // yellow, mint: only shows up on a deep background
    plan.top = bright ? QColor::fromHsvF(hue, 0.55f, 0.46f) : mix(main, Qt::white, 0.92);
    plan.bottom = bright ? QColor::fromHsvF(hue, 0.65f, 0.26f) : mix(main, Qt::white, 0.72);
    plan.darkTop = mix(kDarkTop, main, 0.10);
    plan.darkBottom = mix(kDarkBottom, main, 0.06);
    return plan;
}

QImage lightened(QImage img)   // a black glyph for the dark background
{
    for (int y = 0; y < img.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = qAlpha(line[x]);
            line[x] = qRgba(a - qRed(line[x]) * 9 / 10, a - qGreen(line[x]) * 9 / 10, a - qBlue(line[x]) * 9 / 10, a);
        }
    }
    return img;
}

QImage drawForeign(const QString &file, const Plan &plan, int px, bool dark)
{
    if (plan.art.isEmpty())
        return {};
    const double body = 824.0 / 1024 * px;
    const double want = plan.scale * body;             // the drawn part's longer side, in pixels
    const double part = std::max(plan.art.width(), plan.art.height());
    QImage src = readImage(file, std::clamp(int(std::ceil(want / part)), 16, 2048));
    if (src.isNull())
        return {};
    const QRectF art(plan.art.x() * src.width(), plan.art.y() * src.height(), plan.art.width() * src.width(),
                     plan.art.height() * src.height());
    if (plan.kind == Plan::Keep) {                     // onto the icon grid if it isn't there yet
        if (std::abs(plan.art.width() - 824.0 / 1024) < 0.03 && src.width() == px && src.height() == px)
            return src;
        QImage out = blank(px);
        QPainter p(&out);
        p.setRenderHints(kSmooth);
        p.drawImage(bodyRect(px), src, art);
        return out;
    }
    if (dark && plan.invertDark)
        src = lightened(src);
    return plate(px, dark, [&](QPainter &p, const QRectF &b) {
        if (plan.kind == Plan::Mask) {                 // enlarged copy below: its colours fill the corners it lacks
            p.drawImage(centred(b, 1.35), src, art);
            p.drawImage(centred(b, 1.02), src, art);
            return;
        }
        fillBody(p, b, dark ? plan.darkTop : plan.top, dark ? plan.darkBottom : plan.bottom);
        const QSizeF s = art.size().scaled(b.size() * plan.scale, Qt::KeepAspectRatio);
        p.drawImage(QRectF(b.center() - QPointF(s.width() / 2, s.height() / 2), s), src, art);
    });
}

Plan cachedPlan(const QString &file)
{
    {
        QMutexLocker lock(&s_mutex);
        if (auto it = disk().plans.constFind(file); it != disk().plans.constEnd())
            return *it;
    }
    const Plan p = planFor(file);
    QMutexLocker lock(&s_mutex);
    disk().plans.insert(file, p);
    return p;
}

// Pack art cropped to its edges: macOS draws a folder inset on the icon canvas, like the Trash.
bool isEdgeToEdge(const QString &name) { return name == u"folder" || name.startsWith(u"folder-") || name == u"downloads-stack"; }

QImage inset(const QImage &img, int px, double fraction)
{
    QImage out = blank(px);
    QPainter p(&out);
    p.setRenderHints(kSmooth);
    const QSizeF s = QSizeF(img.size()).scaled(QSizeF(px, px) * fraction, Qt::KeepAspectRatio);
    p.drawImage(QRectF((px - s.width()) / 2, (px - s.height()) / 2, s.width(), s.height()), img);
    return out;
}

QImage squareImage(const QImage &img, int px)
{
    return img.isNull() || (img.width() == px && img.height() == px) ? img : inset(img, px, 1);
}

// Not an app: macOS leaves these alone in the Clear and Tinted styles, and another icon set draws them in their own shape.
bool isPlace(const QString &name)
{
    static const QStringList places{u"computer"_s, u"network"_s, u"sd-card"_s};
    return isEdgeToEdge(name) || name.startsWith(u"trash") || name.startsWith(u"drive-") || places.contains(name);
}

// Clear and Tinted: every icon in one ink on a tile of one colour. What the art's background is, its own edge tells; the more a
// point differs from that, the more of the ink it gets.
QImage oneInk(const QImage &from, int px, Icons::Style style, bool dark, bool glass)
{
    const QImage img = squareImage(from, px).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QRectF body = bodyRect(px);
    const auto seen = [&](double fx, double fy) {
        return pixel(img, std::clamp(int(body.x() + fx * body.width()), 0, px - 1), std::clamp(int(body.y() + fy * body.height()), 0, px - 1));
    };
    const auto middle = [&](double fy) {               // of the points along one edge: the art may touch it somewhere
        std::array<std::array<double, 9>, 3> v{};
        for (std::size_t i = 0; i < 9; ++i) {
            const Pixel q = seen(0.24 + 0.065 * double(i), fy);
            v[0][i] = q.r; v[1][i] = q.g; v[2][i] = q.b;
        }
        std::array<double, 3> m{};
        for (std::size_t c = 0; c < 3; ++c) {
            std::sort(v[c].begin(), v[c].end());
            m[c] = v[c][4];
        }
        return m;
    };
    const auto bottom = middle(0.955);
    auto top = middle(0.045);
    for (std::size_t c = 0; c < 3; ++c)
        if (std::abs(top[c] - bottom[c]) > 0.6) {     // a band across the top (Calendar, Notes) is drawn, no background
            top = bottom;
            break;
        }
    double most = 0.2;
    const auto away = [&](int x, int y, double *alpha) {
        const Pixel q = pixel(img, x, y);
        const double t = std::clamp((y - body.top()) / body.height(), 0.0, 1.0);
        double d = 0;
        for (std::size_t c = 0; c < 3; ++c)
            d = std::max(d, std::abs((c == 0 ? q.r : c == 1 ? q.g : q.b) - (top[c] * (1 - t) + bottom[c] * t)));
        *alpha = q.a;
        return d;
    };
    for (int y = int(body.top()); y < int(body.bottom()); y += std::max(1, px / 128))
        for (int x = int(body.left()); x < int(body.right()); x += std::max(1, px / 128)) {
            double a = 0;
            const double d = away(x, y, &a);
            most = std::max(most, a > 0.5 ? d : 0);
        }
    const auto c = [](const tk::Rgba &v) { return QColor(v.r, v.g, v.b); };
    QColor high, low, ink;
    double through = 1;                                // how much of the tile is there on glass
    if (style == Icons::Style::Clear) {
        low = dark ? c(tk::iconStyle_tileDark_light) : c(tk::iconStyle_tile_light);
        high = dark ? c(tk::iconStyle_tileTopDark_light) : c(tk::iconStyle_tileTop_light);
        ink = dark ? c(tk::iconStyle_inkDark_light) : c(tk::iconStyle_ink_light);
        if (glass) {
            high = low = dark ? QColor(Qt::black) : QColor(Qt::white);
            through = dark ? tk::appIcon_clearGlassDark : tk::appIcon_clearGlassLight;
        }
    } else {
        const Choice chosen = choice();
        QColor tint = preset(chosen.folderColor.isEmpty() ? chosen.accent : chosen.folderColor);
        if (!tint.isValid())
            tint = c(tk::iconStyle_tint_light);
        low = dark ? mix(c(tk::iconStyle_tileDark_light), tint, tk::appIcon_tintedDark) : glass ? mix(tint, Qt::black, tk::appIcon_tintedDeep) : tint;
        high = dark || glass ? low : mix(tint, Qt::white, tk::appIcon_tintedTop);
        ink = dark ? tint : mix(tint, Qt::white, tk::appIcon_tintedInk);
        if (glass)
            through = tk::appIcon_tintedGlass;
    }
    QImage glyph = blank(px);
    const double from0 = 0.10, full = 0.42;
    for (int y = 0; y < px; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(glyph.scanLine(y));
        const QRgb *art = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < px; ++x) {
            if (!qAlpha(art[x]))
                continue;
            double a = 0;
            const double d = away(x, y, &a);
            const double s = std::clamp((d - from0) / (full - from0), 0.0, 1.0);
            const double w = a * s * s * (3 - 2 * s) * (0.70 + 0.30 * std::min(1.0, d / most));
            if (w > 0.004)
                line[x] = qPremultiply(qRgba(ink.red(), ink.green(), ink.blue(), int(w * 255 + 0.5)));
        }
    }
    high.setAlphaF(float(through));
    low.setAlphaF(float(through));
    return plate(px, dark, [&](QPainter &p, const QRectF &b) {
        p.setCompositionMode(QPainter::CompositionMode_Source);
        fillBody(p, b, high, low);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.drawImage(0, 0, glyph);
    });
}

// A symbol pressed into the folder's front, like macOS's Documents or Downloads folder.
QImage drawFolder(const QString &symbol, int px, bool dark)
{
    const QString art = packFile(dark && !packFile(u"folder-dark"_s, px).isEmpty() ? u"folder-dark"_s : u"folder"_s, px);
    QImage out = art.isEmpty() ? drawPlace(u"folder"_s, px) : squareImage(readImage(art, px), px);
    if (out.isNull())
        return out;
    const QByteArray svg = SymbolProvider::symbolSvg(symbol);
    const double s = px * tk::appIcon_folderSymbol * 1.25;   // symbols fill 1 / 1.25 of their box
    const QRectF where((px - s) / 2, px * (0.5 + tk::appIcon_folderSymbolDrop) - s / 2, s, s);
    QPainter p(&out);
    p.setRenderHints(kSmooth);
    const double lip = std::max(0.5, px / 256.0);
    if (px >= 48)
        drawSvg(p, svg, where.translated(0, lip), QColor(255, 255, 255, 80));
    drawSvg(p, svg, where, QColor(0x0b, 0x5c, 0x8e, 128));
    return out;
}
} // namespace

// ---------------------------------------------------------------- names
QString Icons::canonical(const QString &name)
{
    QString n = name;
    if (n.endsWith(u".desktop"_s))
        n.chop(8);
    return map().names.value(n.toLower(), n);
}

QString Icons::forApp(const QString &desktopId, const QString &icon, const QString &wmClass)
{
    const auto known = [](const QString &n) -> QString {
        if (n.isEmpty() || n.startsWith(u'/'))
            return {};
        const QString c = canonical(n);
        return shelfHas(c) ? c : QString();
    };
    for (const QString &n : {desktopId, icon, wmClass})
        if (const QString c = known(n); !c.isEmpty())
            return c;
    return icon.isEmpty() ? desktopId : icon;
}

QString Icons::forDesktopFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QString icon, wmClass;
    bool entry = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine(4096)).trimmed();
        if (line.startsWith(u'['))
            entry = line == u"[Desktop Entry]";
        else if (entry && line.startsWith(u"Icon="))
            icon = line.sliced(5).trimmed();
        else if (entry && line.startsWith(u"StartupWMClass="))
            wmClass = line.sliced(15).trimmed();
    }
    return forApp(QFileInfo(path).completeBaseName(), icon, wmClass);
}

QString Icons::forFolder(const QString &path, const QString &iconName)
{
    static const QHash<QString, QString> places = [] {
        QHash<QString, QString> t;
        const auto add = [&t](const QString &p, const QString &icon) {
            const QString c = QDir::cleanPath(p);
            if (!p.isEmpty() && !t.contains(c))
                t.insert(c, icon);
        };
        const QString home = QDir::homePath();
        add(home, u"folder-home"_s);
        const std::pair<QStandardPaths::StandardLocation, QString> user[] = {
            {QStandardPaths::DesktopLocation, u"folder-desktop"_s}, {QStandardPaths::DocumentsLocation, u"folder-documents"_s},
            {QStandardPaths::DownloadLocation, u"folder-downloads"_s}, {QStandardPaths::MusicLocation, u"folder-music"_s},
            {QStandardPaths::PicturesLocation, u"folder-pictures"_s}, {QStandardPaths::MoviesLocation, u"folder-videos"_s},
            {QStandardPaths::PublicShareLocation, u"folder-public"_s}, {QStandardPaths::TemplatesLocation, u"folder-templates"_s}};
        for (const auto &[where, icon] : user)
            add(QStandardPaths::writableLocation(where), icon);
        add(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + u"/Screenshots"_s, u"folder-screenshots"_s);
        for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
            add(d, u"folder-applications"_s);
        const std::pair<const char *, const char *> rest[] = {
            {"~/Applications", "applications"}, {"~/Games", "games"}, {"~/Projects", "projects"}, {"~/Developer", "projects"},
            {"~/.config", "system"}, {"~/.local/share", "library"}, {"~/.local", "library"}, {"~/.local/bin", "programs"},
            {"~/bin", "programs"}, {"~/.local/share/fonts", "fonts"}, {"~/.fonts", "fonts"}, {"~/.local/share/Trash/files", "trash"},
            {"~/.cache", "temporary"}, {"/home", "users"}, {"/etc", "system"}, {"/boot", "system"}, {"/efi", "system"}, {"/sys", "system"},
            {"/proc", "system"}, {"/dev", "drives"}, {"/usr", "library"}, {"/usr/lib", "library"}, {"/lib", "library"}, {"/lib64", "library"},
            {"/var", "library"}, {"/usr/share", "library"}, {"/usr/bin", "programs"}, {"/bin", "programs"}, {"/sbin", "programs"},
            {"/usr/local/bin", "programs"}, {"/usr/share/fonts", "fonts"}, {"/opt", "applications"}, {"/tmp", "temporary"},
            {"/var/tmp", "temporary"}, {"/var/log", "logs"}, {"/mnt", "drives"}, {"/media", "drives"}, {"/run/media", "drives"},
            {"/root", "locked"}, {"/srv", "network"}};
        for (const auto &[p, icon] : rest)
            add(QString::fromLatin1(p).replace(u'~', home), u"folder-"_s + QString::fromLatin1(icon));
        t.insert(u"/"_s, u"drive-internal"_s);
        return t;
    }();
    if (!path.isEmpty()) {
        const QString p = QDir::cleanPath(path);
        if (const QString hit = places.value(p); !hit.isEmpty())
            return hit;
        if (p.startsWith(u"/run/media/"_s) && p.count(u'/') == 4)   // /run/media/<user>/<disk>
            return u"drive-external"_s;
    }
    if (!iconName.isEmpty())
        if (const QString c = canonical(iconName); shelfHas(c))
            return c;
    return u"folder"_s;
}

Icons::Look Icons::look(const QString &name, bool dark)
{
    const QString c = canonical(name);
    Look l;
    l.name = c;
    for (const QString &n : {dark ? c + u"-dark"_s : QString(), c})
        if (const OwnFile o = n.isEmpty() ? OwnFile() : ownFile(n); !o.file.isEmpty()) {
            l.source = Source::Own;
            l.file = o.file;
            l.pixels = o.file.endsWith(u".svg") ? 0 : QImageReader(o.file).size().width();
            return l;
        }
    if (const QString f = setFile(c); !f.isEmpty()) {
        l.source = Source::Set;
        l.file = f;
        l.pixels = f.endsWith(u".svg") ? 0 : QImageReader(f).size().width();
        return l;
    }
    QString file = dark ? packFile(c + u"-dark"_s, 1024) : QString();
    if (file.isEmpty())
        file = packFile(c, 1024);
    if (!file.isEmpty()) {
        l.source = Source::Pack;
        l.file = file;
        l.pixels = file.endsWith(u".svg") ? 0 : QImageReader(file).size().width();
        return l;
    }
    if (map().places.contains(c)) {
        l.source = Source::Folder;
        return l;
    }
    const auto &tiles = map().own.contains(c) ? map().own : map().tiles;
    if (const auto t = tiles.constFind(c); t != tiles.constEnd()) {
        const bool there = !(t->art.isEmpty() ? SymbolProvider::symbolSvg(t->symbol) : artSvg(t->art)).isEmpty();
        l.source = there ? Source::Tile : Source::Letter;
        return l;
    }
    if (const auto f = map().folders.constFind(c); f != map().folders.constEnd()) {
        l.source = SymbolProvider::symbolSvg(*f).isEmpty() ? Source::Letter : Source::Folder;
        return l;
    }
    file = themeFile(c);
    if (file.isEmpty())
        file = themeFile(name);                        // "com.google.Chrome" is google-chrome here, which only the pack may have
    if (file.isEmpty())
        return l;
    l.source = Source::Theme;
    l.file = file;
    const Plan plan = cachedPlan(file);
    static const char *const names[] = {"kept", "masked", "extended", "tinted"};
    l.treatment = QString::fromLatin1(names[plan.kind]);
    if (!file.endsWith(u".svg"))
        l.pixels = QImageReader(file).size().width();
    return l;
}

// Settings > Appearance > Folder color: Apple's art is one blue, so every pixel's hue goes to the chosen colour's, with its
// saturation in proportion; light and shade stay. "" and "blue" are the art as it is.
QImage Icons::tintFolder(const QImage &img, const QColor &to)
{
    constexpr float ArtSaturation = 0.7f;   // the folder's front
    float th, ts, tl;
    to.getHslF(&th, &ts, &tl);
    QImage out = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            const int a = qAlpha(line[x]);
            if (!a)
                continue;
            float h, s, l;
            QColor(line[x]).getHslF(&h, &s, &l);
            const QColor c = QColor::fromHslF(std::max(0.f, th), std::clamp(ts * s / ArtSaturation, 0.f, 1.f), std::clamp(l + (tl - 0.5f) * 0.4f * s, 0.f, 1.f));
            line[x] = qRgba(c.red(), c.green(), c.blue(), a);
        }
    }
    return out;
}

Icons::Style Icons::style()
{
    const QString s = choice().style;
    return s == u"clear" ? Style::Clear : s == u"tinted" ? Style::Tinted : Style::Default;
}

static QImage shelfArt(const QString &c, const QString &asked, int px, bool dark, bool fullCell)
{
    QString file = dark ? packFile(c + u"-dark"_s, px) : QString();
    if (file.isEmpty())
        file = packFile(c, px);
    QImage img;
    if (!file.isEmpty()) {
        img = readImage(file, px);
        if (!img.isNull() && !fullCell && isEdgeToEdge(c))
            img = inset(img, px, tk::appIcon_fullBleedArt);
    } else if (const auto t = map().tiles.constFind(c); t != map().tiles.constEnd()) {
        img = drawTile(*t, px, dark);
    } else if (const auto o = map().own.constFind(c); o != map().own.constEnd()) {
        img = drawTile(*o, px, dark);
    } else if (map().places.contains(c)) {
        img = drawPlace(c, px);
        if (!fullCell && isEdgeToEdge(c))
            img = inset(img, px, tk::appIcon_fullBleedArt);
    } else if (const auto f = map().folders.constFind(c); f != map().folders.constEnd()) {
        img = drawFolder(*f, px, dark);
        if (!img.isNull() && !fullCell)
            img = inset(img, px, tk::appIcon_fullBleedArt);
    }
    if (!img.isNull() && isEdgeToEdge(c))
        if (const QColor tint = folderTint(); tint.isValid())
            img = Icons::tintFolder(img, tint);
    if (img.isNull())
        if (file = themeFile(c).isEmpty() ? themeFile(asked) : themeFile(c); !file.isEmpty())
            img = drawForeign(file, cachedPlan(file), px, dark);
    if (img.isNull())
        img = drawLetter(QFileInfo(c).isAbsolute() ? QFileInfo(c).completeBaseName() : c, px, dark);
    return img;
}

QImage Icons::render(const QString &name, int px, bool dark, bool fullCell, Style style, bool glass)
{
    if (name.startsWith(u"document:"))                 // AssetPaths.docIconName()
        return renderDoc(name.sliced(9), px);
    const QString c = canonical(name);
    if (style == Style::Chosen)
        style = Icons::style();
    const bool restyle = style != Style::Default && !isPlace(c);
    const bool night = dark && !restyle;               // Clear and Tinted are made from the art in its own colours
    QImage img;
    for (const QString &n : {night ? c + u"-dark"_s : QString(), c})
        if (const OwnFile o = n.isEmpty() || !img.isNull() ? OwnFile() : ownFile(n); !o.file.isEmpty()) {
            if (o.asIs)                                // finished art: no style changes it
                if (const QImage as = readImage(o.file, px); !as.isNull())
                    return squareImage(as, px).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            img = drawForeign(o.file, cachedPlan(o.file), px, night);
        }
    if (img.isNull())
        if (const QString f = setFile(c); !f.isEmpty()) {
            if (!isPlace(c))
                img = drawForeign(f, cachedPlan(f), px, night);
            else if (img = readImage(f, px); !img.isNull() && !fullCell)
                img = inset(img, px, tk::appIcon_setPlace);
        }
    if (img.isNull())
        img = shelfArt(c, name, px, night, fullCell);
    if (restyle)
        img = oneInk(img, px, style, dark, glass);
    return squareImage(img, px).convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QImage Icons::renderFile(const QString &file, int px, bool dark)
{
    const QImage img = file.isEmpty() ? QImage() : drawForeign(file, cachedPlan(file), px, dark);
    return img.isNull() ? blank(px) : squareImage(img, px);
}

// ---------------------------------------------------------------- the user's own pictures
Icons::Own Icons::own(const QString &name)
{
    const OwnFile o = ownFile(canonical(name));
    return o.file.isEmpty() ? Own::No : o.asIs ? Own::AsIs : Own::Fitted;
}

static QStringList ownNames(const QString &name)       // every file that can stand for it
{
    const QString base = overrideDir() + u'/' + ownKey(Icons::canonical(name));
    return {base + u".fit.png"_s, base + u".png"_s, base + u".fit.svg"_s, base + u".svg"_s};
}

bool Icons::setOwn(const QString &name, const QString &png, bool asIs)
{
    QFile from(png);
    if (name.isEmpty() || !from.open(QIODevice::ReadOnly) || !QDir().mkpath(overrideDir()))
        return false;
    const QStringList files = ownNames(name);
    const QString file = files.at(asIs ? 1 : 0);
    QSaveFile to(file);
    const QByteArray data = from.readAll();
    if (data.isEmpty() || !to.open(QIODevice::WriteOnly) || to.write(data) != data.size() || !to.commit())
        return false;                                  // the one before is still there
    for (const QString &old : files)
        if (old != file)
            QFile::remove(old);
    return true;
}

void Icons::setAsIs(const QString &name, bool asIs)
{
    const OwnFile o = ownFile(canonical(name));
    if (o.file.isEmpty() || o.asIs == asIs)
        return;
    const QString to = ownNames(name).at((asIs ? 1 : 0) + (o.file.endsWith(u".svg") ? 2 : 0));
    QFile::remove(to);
    QFile::rename(o.file, to);
}

void Icons::forgetOwn(const QString &name)
{
    for (const QString &f : ownNames(name))
        QFile::remove(f);
}

Icons::Picture Icons::readPicture(const QString &file, const QString &png)
{
    constexpr int Most = 1024;
    const QFileInfo info(file);
    if (!info.isFile())
        return Picture::Missing;
    if (info.size() > 32 * 1024 * 1024)
        return Picture::TooBig;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return Picture::Missing;
    const QByteArray head = f.peek(4096);              // what is in it counts, not what it is called
    QImage img;
    if (head.startsWith("\x89PNG\r\n\x1a\n")) {
        QImageReader reader(&f, "png");
        const QSize size = reader.size();
        if (size.isEmpty())
            return Picture::Damaged;
        if (size.width() > 16384 || size.height() > 16384 || qint64(size.width()) * size.height() > 40'000'000)
            return Picture::TooBig;
        img = reader.read();
        if (img.isNull())
            return Picture::Damaged;
        if (std::max(img.width(), img.height()) > Most)
            img = img.scaled(QSize(Most, Most), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else if (head.startsWith("\x1f\x8b") || head.contains("<svg") || head.trimmed().startsWith("<?xml")) {
        const QByteArray svg = readSvg(file);
        if (svg.isEmpty())
            return Picture::Unsafe;
        QSvgRenderer r;
        r.setOptions(QtSvg::DisableAnimations);
        if (!r.load(svg))
            return Picture::Damaged;
        const QSizeF size = (r.viewBoxF().isEmpty() ? QSizeF(r.defaultSize()) : r.viewBoxF().size()).scaled(Most, Most, Qt::KeepAspectRatio);
        if (size.width() < 1 || size.height() < 1)
            return Picture::Damaged;
        img = QImage(size.toSize(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHints(kSmooth);
        r.render(&p, QRectF(QPointF(0, 0), QSizeF(img.size())));
    } else {
        return Picture::Other;
    }
    QImage plain = blank(std::max(img.width(), img.height()));   // pixels only: no texts, no colour profile of the file's
    {
        QPainter p(&plain);
        p.drawImage((plain.width() - img.width()) / 2, (plain.height() - img.height()) / 2, img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
    int solid = 0;
    for (int y = 0; y < plain.height(); ++y)
        for (int x = 0; x < plain.width(); ++x)
            solid += qAlpha(reinterpret_cast<const QRgb *>(plain.constScanLine(y))[x]) > 127;
    if (solid < std::max(16, plain.width() * plain.height() / 2000))
        return Picture::Empty;
    return plain.save(png, "PNG") ? Picture::Fine : Picture::Damaged;
}

// ---------------------------------------------------------------- icon sets
QList<Icons::Set> Icons::sets()
{
    static const QStringList not_{u"hicolor"_s, u"Shelf"_s, u"default"_s, u"locolor"_s};
    QList<Set> out;
    QSet<QString> seen;
    for (const QString &base : themeBases())
        for (const QString &id : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (not_.contains(id) || seen.contains(id))
                continue;
            seen.insert(id);
            const ThemeInfo t = themeInfo(id);
            if (!t.icons || t.hidden)
                continue;
            out << Set{id, t.title.isEmpty() ? id : t.title.left(60)};
        }
    std::sort(out.begin(), out.end(), [](const Set &a, const Set &b) { return a.title.compare(b.title, Qt::CaseInsensitive) < 0; });
    return out;
}

QStringList Icons::namesOf(const QString &set)
{
    QStringList dirs;
    {
        QMutexLocker lock(&s_mutex);
        dirs = themeDirsOf(disk(), set);
    }
    QSet<QString> names;
    for (const QString &d : std::as_const(dirs))
        if (d.contains(u"/apps/"))
            for (const QString &f : QDir(d).entryList({u"*.svg"_s, u"*.png"_s}, QDir::Files))
                if (!f.contains(u"-symbolic."))
                    names.insert(f.chopped(4));
    QStringList out(names.cbegin(), names.cend());
    out.sort(Qt::CaseInsensitive);
    return out;
}

QString Icons::fileOf(const QString &set, const QString &name)
{
    if (set.contains(u'/') || set.startsWith(u'.') || name.contains(u'/'))
        return {};
    QMutexLocker lock(&s_mutex);
    return findIn(disk(), set, name);
}

bool Icons::safePicture(const QString &path)
{
    QFile f(path);
    if (!QFileInfo(path).isFile() || !f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.peek(4096);
    // QtSvg takes gzip, "<?xml" and "<svg"; other plugins don't start with '<'
    const bool svg = head.startsWith("\x1f\x8b") || head.trimmed().startsWith('<') || head.startsWith("\xef\xbb\xbf")
        || path.endsWith(u".svg"_s, Qt::CaseInsensitive) || path.endsWith(u".svgz"_s, Qt::CaseInsensitive);
    return !svg || !readSvg(path).isEmpty();
}

void Icons::rescan()
{
    QMutexLocker lock(&s_mutex);
    s_disk.reset();
}

// ---------------------------------------------------------------- documents
Icons::DocType Icons::docType(const QString &fileName, const QString &mime)
{
    const Map &m = map();
    const QString name = fileName.section(u'/', -1).toLower();
    if (const QString t = m.docName.value(name); !t.isEmpty())
        return m.docs.value(t);
    // "backup.tar.gz": the longest ending that is known
    for (qsizetype dot = name.indexOf(u'.', 1); dot > 0; dot = name.indexOf(u'.', dot + 1))
        if (const QString t = m.docExt.value(name.mid(dot + 1)); !t.isEmpty())
            return m.docs.value(t);
    const auto byMime = [&](const QString &x) {
        QString t = m.docMime.value(x);
        return t.isEmpty() ? m.docMime.value(x.section(u'/', 0, 0) + u"/*"_s) : t;
    };
    if (!mime.isEmpty() && mime != u"application/octet-stream") {
        if (const QString t = byMime(mime); !t.isEmpty())
            return m.docs.value(t);
        static const QMimeDatabase db;
        const QMimeType type = db.mimeTypeForName(mime);
        for (const QString &parent : type.allAncestors())
            if (const QString t = parent == u"application/octet-stream" ? QString() : byMime(parent); !t.isEmpty())
                return m.docs.value(t);
        if (mime.startsWith(u"text/"))
            return m.docs.value(u"text"_s);
    }
    DocType generic = m.docs.value(u"empty"_s);
    generic.known = false;
    return generic;
}

QString Icons::docLabel(const QString &fileName, const DocType &type)
{
    if (type.bare)
        return {};
    const QString name = fileName.section(u'/', -1);
    const qsizetype dot = name.lastIndexOf(u'.');
    if (dot <= 0 || dot == name.size() - 1 || name.size() - dot > 9)
        return {};
    const QString ext = name.mid(dot + 1);
    return std::all_of(ext.begin(), ext.end(), [](QChar c) { return c.isLetterOrNumber(); }) ? ext.toUpper().left(8) : QString();
}

QString Icons::docKey(const QString &fileName, const QString &mime, bool label)
{
    const DocType t = docType(fileName, mime);
    return t.id + u'/' + (label ? docLabel(fileName, t) : QString());
}

QImage Icons::renderDoc(const QString &key, int px)
{
    const DocType t = map().docs.value(key.section(u'/', 0, 0), map().docs.value(u"empty"_s));
    const QString label = key.section(u'/', 1);
    if (t.bare)
        return render(t.art, px);
    if (const QString set = choice().set; !set.isEmpty()) {
        QStringList names;
        for (auto it = map().docMime.cbegin(); it != map().docMime.cend(); ++it)
            if (it.value() == t.id)
                names << (it.key().endsWith(u"/*") ? it.key().chopped(2) + u"-x-generic"_s : QString(it.key()).replace(u'/', u'-'));
        names.sort();
        if (const QString f = setFile(set, u"document:"_s + t.id, names); !f.isEmpty())
            if (const QImage art = readImage(f, px); !art.isNull())
                return squareImage(art, px);
    }
    QImage img = blank(px);
    QPainter p(&img);
    p.setRenderHints(kSmooth);
    const double s = px, h = s * tk::docIcon_height, w = h * tk::docIcon_aspect, f = w * tk::docIcon_fold, r = w * tk::docIcon_corner;
    const QRectF box((s - w) / 2, (s - h) / 2, w, h);
    const bool night = t.sheet == u"dark";
    QPainterPath sheet;
    sheet.moveTo(box.left() + r, box.top());
    sheet.lineTo(box.right() - f, box.top());
    sheet.lineTo(box.right(), box.top() + f);
    sheet.lineTo(box.right(), box.bottom() - r);
    sheet.quadTo(box.right(), box.bottom(), box.right() - r, box.bottom());
    sheet.lineTo(box.left() + r, box.bottom());
    sheet.quadTo(box.left(), box.bottom(), box.left(), box.bottom() - r);
    sheet.lineTo(box.left(), box.top() + r);
    sheet.quadTo(box.left(), box.top(), box.left() + r, box.top());
    sheet.closeSubpath();
    const double u = s / 1024;
    if (px >= 32)
        for (double d = 18; d > 0; d -= 4.5) {         // soft shadow: a wider outline per step, lower
            QPen pen(QColor(0, 0, 0, 10), 2 * d * u, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            p.strokePath(sheet.translated(0, 7 * u), pen);
        }
    QLinearGradient g(box.topLeft(), box.bottomLeft());
    g.setColorAt(0, night ? QColor(0x46, 0x46, 0x4a) : QColor(0xff, 0xff, 0xff));
    g.setColorAt(1, night ? QColor(0x1f, 0x1f, 0x22) : QColor(0xee, 0xee, 0xf0));
    p.setBrush(g);
    p.setPen(QPen(night ? QColor(0, 0, 0, 90) : QColor(0, 0, 0, 46), std::max(0.6, 5 * u)));
    p.drawPath(sheet);
    // the turned-down corner, with the shadow it throws on the sheet
    QPainterPath fold;
    fold.moveTo(box.right() - f, box.top());
    fold.lineTo(box.right() - f, box.top() + f - r);
    fold.quadTo(box.right() - f, box.top() + f, box.right() - f + r, box.top() + f);
    fold.lineTo(box.right(), box.top() + f);
    fold.closeSubpath();
    QLinearGradient fg(QPointF(box.right() - f, box.top() + f), QPointF(box.right() - f / 2, box.top() + f / 2));
    fg.setColorAt(0, night ? QColor(0x78, 0x78, 0x7e) : QColor(0xff, 0xff, 0xff));
    fg.setColorAt(1, night ? QColor(0x55, 0x55, 0x5a) : QColor(0xe2, 0xe2, 0xe6));
    if (px >= 32) {
        p.save();
        p.setClipPath(sheet);
        p.fillPath(fold.translated(-8 * u, 12 * u), QColor(0, 0, 0, 22));
        p.restore();
    }
    p.setBrush(fg);
    p.drawPath(fold);
    // the type: its symbol (or a picture, e.g. the disk of a disk image), then the extension
    const bool named = !label.isEmpty();
    const double size = w * (t.art.isEmpty() ? tk::docIcon_symbol : tk::docIcon_art) * 1.25;
    const QPointF c(box.center().x(), box.top() + h * (named ? tk::docIcon_symbolY : tk::docIcon_symbolYAlone));
    const QRectF where(c.x() - size / 2, c.y() - size / 2, size, size);
    if (t.art.isEmpty())
        drawSvg(p, SymbolProvider::symbolSvg(t.symbol), where, t.tint);
    else
        p.drawImage(where, render(t.art, std::max(16, int(std::ceil(size)))));
    if (named) {
        QFont font;
        font.setFamilies({u"SF Pro Text"_s, UiFont::instance()->family(), u"Inter"_s});
        font.setWeight(QFont::Bold);
        const double full = h * tk::docIcon_label;
        font.setPixelSize(100);
        QPainterPath text;
        text.addText(0, 0, font, label);
        const QRectF tb = text.boundingRect();
        const double k = std::min(full / 71.0, w * 0.80 / std::max(1.0, tb.width()));   // cap height 0.71 em
        QTransform m;
        m.translate(box.center().x() - tb.center().x() * k, box.top() + h * tk::docIcon_labelY);
        m.scale(k, k);
        p.fillPath(m.map(text), night ? QColor(0xd0, 0xd0, 0xd4) : mix(t.tint, QColor(0x3c, 0x3c, 0x43), 0.18));
    }
    return img;
}

// ---------------------------------------------------------------- live updates
IconWatcher *IconWatcher::instance()
{
    static IconWatcher *w = [] {
        auto *x = new IconWatcher(nullptr);
        if (QCoreApplication::instance() && x->thread() != QCoreApplication::instance()->thread())
            x->moveToThread(QCoreApplication::instance()->thread());
        return x;
    }();
    return w;
}

IconWatcher::IconWatcher(QObject *parent)
    : QObject(parent), m_watch(new QFileSystemWatcher(this)), m_own(new QFileSystemWatcher(this)), m_settle(new QTimer(this))
{
    m_settle->setSingleShot(true);
    m_settle->setInterval(1500);                       // after AppsModel's own second: a package's files are all there
    connect(m_watch, &QFileSystemWatcher::directoryChanged, m_settle, qOverload<>(&QTimer::start));
    connect(m_settle, &QTimer::timeout, this, [this] {
        follow();
        Icons::rescan();
        ++m_revision;
        Q_EMIT changed();
    });
    follow();
    // the user's own pictures: at once, and nothing else is looked for again
    auto *soon = new QTimer(this);
    soon->setSingleShot(true);
    soon->setInterval(30);
    connect(m_own, &QFileSystemWatcher::directoryChanged, soon, qOverload<>(&QTimer::start));
    connect(soon, &QTimer::timeout, this, [this] {
        followOwn();
        const QHash<QString, OwnFile> now = ownFiles();
        {
            QMutexLocker lock(&s_mutex);
            Disk &d = disk();
            if (d.own == now)
                return;
            for (const auto &files : {d.own, now})
                for (const OwnFile &o : files)
                    d.plans.remove(o.file);
            d.own = now;
        }
        ++m_revision;
        Q_EMIT changed();
    });
    followOwn();
    // the choices in shell.conf: the file is replaced, so its folder is watched, and only another choice counts
    auto *conf = new QFileSystemWatcher(this);
    if (const QString dir = QFileInfo(shellConf()).absolutePath(); QFileInfo::exists(dir))
        conf->addPath(dir);
    connect(conf, &QFileSystemWatcher::directoryChanged, this, [this] {
        const Choice now = readChoice();
        bool otherSet = false;
        {
            QMutexLocker lock(&s_mutex);
            if (!s_choice || *s_choice == now) {
                s_choice = now;
                return;
            }
            otherSet = s_choice->set != now.set;
            s_choice = now;
            if (s_disk)
                s_disk->setFiles.clear();
        }
        if (otherSet)
            follow();
        ++m_revision;
        Q_EMIT changed();
    });
}

void IconWatcher::followOwn()
{
    // the folder itself, or as long as it isn't there the one it will be in
    const QString dir = overrideDir(), above = QFileInfo(dir).absolutePath();
    QDir().mkpath(above);
    const QStringList now = m_own->directories();
    for (const QString &d : {above, dir})
        if (QFileInfo::exists(d) && !now.contains(d))
            m_own->addPath(d);
}

void IconWatcher::touch()
{
    m_settle->start();
}

void IconWatcher::follow()
{
    QStringList dirs = packDirs();
    dirs << QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    if (const QString set = choice().set; !set.isEmpty())
        for (const QString &b : themeBases())
            dirs << b + set;
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        dirs << d + u"/icons/hicolor"_s << d + u"/icons/hicolor/scalable/apps"_s << d + u"/icons/hicolor/256x256/apps"_s
             << d + u"/icons/hicolor/128x128/apps"_s << d + u"/icons/hicolor/48x48/apps"_s << d + u"/pixmaps"_s;
    const QStringList now = m_watch->directories();
    for (const QString &d : std::as_const(dirs))
        if (QFileInfo::exists(d) && !now.contains(d))
            m_watch->addPath(d);
}

} // namespace ShelfKit
