#include "catalog.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSysInfo>
#include <QRegularExpression>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <algorithm>
#include <optional>

#include <zlib.h>

using namespace Qt::StringLiterals;

namespace appstore
{

namespace
{

// How well an xml:lang value matches the wanted locale: 3 exact (de_DE), 2 language (de), 1 untranslated, 0 other.
int langScore(QStringView lang, const QString &locale)
{
    if (lang.isEmpty())
        return 1;
    if (locale.isEmpty())
        return 0;
    if (lang == locale)
        return 3;
    const QString base = locale.section(u'_', 0, 0);
    return lang == base ? 2 : 0;
}

struct Localized {
    QString text;
    int score = -1;
    void offer(const QString &t, int s)
    {
        if (s > 0 && s > score) {
            text = t;
            score = s;
        }
    }
};

QString simplified(const QString &s)
{
    return s.simplified();
}

// Reads an AppStream description subtree (the reader sits on <description>) into Qt rich text.
QString readDescription(QXmlStreamReader &xml)
{
    QString out;
    int depth = 0;
    while (!xml.atEnd()) {
        const auto t = xml.readNext();
        if (t == QXmlStreamReader::StartElement) {
            ++depth;
            const auto n = xml.name();
            if (n == u"p")
                out += u"<p>"_s;
            else if (n == u"ul" || n == u"ol")
                out += u'<' + n.toString() + u'>';
            else if (n == u"li")
                out += u"<li>"_s;
            else if (n == u"em")
                out += u"<i>"_s;
            else if (n == u"code")
                out += u"<code>"_s;
        } else if (t == QXmlStreamReader::EndElement) {
            if (depth == 0)
                break;   // </description>
            --depth;
            const auto n = xml.name();
            if (n == u"p")
                out += u"</p>"_s;
            else if (n == u"ul" || n == u"ol")
                out += u"</"_s + n.toString() + u'>';
            else if (n == u"li")
                out += u"</li>"_s;
            else if (n == u"em")
                out += u"</i>"_s;
            else if (n == u"code")
                out += u"</code>"_s;
        } else if (t == QXmlStreamReader::Characters) {
            out += xml.text().toString().toHtmlEscaped();
        }
    }
    // HTML whitespace rules: collapse runs, and drop the spaces around block tags (the source is indented XML)
    static const QRegularExpression block(u"\\s*(</?(?:p|ul|ol|li)>)\\s*"_s);
    out = out.simplified();
    out.replace(block, u"\\1"_s);
    return out;
}

struct IconCandidate {
    int size = 0;
    QString path;
};

struct Parser {
    QXmlStreamReader &xml;
    QString remote;
    QString iconDir;
    QString locale;

    void skip() { xml.skipCurrentElement(); }

    std::optional<CatalogEntry> component()
    {
        const auto type = xml.attributes().value(u"type");
        const bool console = type == u"console-application";
        const bool app = type == u"desktop-application" || type == u"desktop" || console;
        if (!app) {
            skip();
            return std::nullopt;
        }
        CatalogEntry e;
        e.remote = remote;
        e.console = console;
        Localized name, summary, description, developer;
        QStringList keywordsDefault, keywordsLocal;
        QList<IconCandidate> cached;
        int remoteIconSize = 0;
        while (xml.readNextStartElement()) {
            const auto n = xml.name();
            const auto lang = xml.attributes().value(u"xml:lang");
            if (n == u"id") {
                e.id = xml.readElementText().trimmed();
            } else if (n == u"name") {
                name.offer(simplified(xml.readElementText()), langScore(lang, locale));
            } else if (n == u"summary") {
                summary.offer(simplified(xml.readElementText()), langScore(lang, locale));
            } else if (n == u"description") {
                const int s = langScore(lang, locale);
                if (s > description.score)
                    description.offer(readDescription(xml), s);
                else
                    skip();
            } else if (n == u"developer") {
                while (xml.readNextStartElement()) {
                    if (xml.name() == u"name")
                        developer.offer(simplified(xml.readElementText()),
                                        langScore(xml.attributes().value(u"xml:lang"), locale));
                    else
                        skip();
                }
            } else if (n == u"developer_name") {
                developer.offer(simplified(xml.readElementText()), langScore(lang, locale));
            } else if (n == u"project_license") {
                e.license = xml.readElementText().trimmed();
            } else if (n == u"url") {
                const bool home = xml.attributes().value(u"type") == u"homepage";
                const QString u = xml.readElementText().trimmed();
                if (home)
                    e.homepage = u;
            } else if (n == u"icon") {
                const auto a = xml.attributes();
                const auto itype = a.value(u"type");
                const int w = a.value(u"width").toInt();
                const int h = a.value(u"height").toInt();
                const int scale = std::max(1, a.value(u"scale").toInt());
                const QString text = xml.readElementText().trimmed();
                if (itype == u"cached" && w > 0 && !iconDir.isEmpty()) {
                    QString dir = QString::number(w) + u'x' + QString::number(h > 0 ? h : w);
                    if (scale > 1)
                        dir += u'@' + QString::number(scale);
                    cached.append({w * scale, iconDir + u'/' + dir + u'/' + text});
                } else if (itype == u"remote" && w * scale > remoteIconSize) {
                    remoteIconSize = w * scale;
                    e.iconRemote = text;
                }
            } else if (n == u"categories") {
                while (xml.readNextStartElement()) {
                    if (xml.name() == u"category")
                        e.categories.append(xml.readElementText().trimmed());
                    else
                        skip();
                }
            } else if (n == u"keywords") {
                // xml:lang may sit on <keywords> (newer AppStream) or on each <keyword> (older)
                const bool groupLang = !lang.isEmpty();
                const int ls = langScore(lang, locale);
                while (xml.readNextStartElement()) {
                    const auto klang = xml.attributes().value(u"xml:lang");
                    const int s = !klang.isEmpty() ? langScore(klang, locale) : groupLang ? ls : 1;
                    const QString k = xml.readElementText().trimmed();
                    if (s == 1)
                        keywordsDefault.append(k);
                    else if (s > 1)
                        keywordsLocal.append(k);
                }
            } else if (n == u"screenshots") {
                screenshots(e);
            } else if (n == u"releases") {
                releases(e);
            } else if (n == u"branding") {
                while (xml.readNextStartElement()) {
                    const auto a = xml.attributes();
                    const bool primary = xml.name() == u"color" && a.value(u"type") == u"primary";
                    const auto scheme = a.value(u"scheme_preference").toString();
                    const QString c = xml.readElementText().trimmed();
                    if (!primary)
                        continue;
                    if (scheme == u"dark")
                        e.brandDark = c;
                    else
                        e.brandLight = c;
                }
            } else if (n == u"custom") {
                while (xml.readNextStartElement()) {
                    const bool verified = xml.attributes().value(u"key") == u"flathub::verification::verified";
                    const QString v = xml.readElementText().trimmed();
                    if (verified)
                        e.verified = v == u"true";
                }
            } else if (n == u"pkgname") {
                e.package = xml.readElementText().trimmed();
            } else if (n == u"launchable") {
                const bool desktop = xml.attributes().value(u"type") == u"desktop-id";
                const QString id = xml.readElementText().trimmed();
                if (desktop && e.launchable.isEmpty())
                    e.launchable = id;
            } else if (n == u"bundle") {
                const bool flatpak = xml.attributes().value(u"type") == u"flatpak";
                const QString ref = xml.readElementText().trimmed();
                if (flatpak)
                    e.ref = ref;
            } else {
                skip();
            }
        }
        if (e.id.isEmpty())
            return std::nullopt;
        if (e.ref.startsWith(u"app/")) {
            e.package.clear();
            // AppStream ids of old desktop components may carry ".desktop"; the flatpak id is the ref's 2nd field
            const QString refId = e.ref.section(u'/', 1, 1);
            if (!refId.isEmpty())
                e.id = refId;
        } else if (!e.package.isEmpty() && !console) {
            e.ref = e.package;
            if (e.launchable.isEmpty())
                e.launchable = e.id.endsWith(u".desktop") ? e.id : e.id + u".desktop"_s;
            if (e.id.endsWith(u".desktop"))
                e.id.chop(8);
        } else {
            return std::nullopt;
        }
        e.name = name.text.isEmpty() ? e.id : name.text;
        e.summary = summary.text;
        e.description = description.text;
        e.developer = developer.text;
        e.keywords = keywordsLocal + keywordsDefault;
        std::sort(cached.begin(), cached.end(), [](const auto &a, const auto &b) { return a.size > b.size; });
        for (const auto &c : std::as_const(cached)) {
            if (QFileInfo::exists(c.path)) {
                e.icon = c.path;
                break;
            }
        }
        return e;
    }

    void screenshots(CatalogEntry &e)
    {
        constexpr int wanted = 752;   // thumbnail width nearest to the carousel's device width
        while (xml.readNextStartElement()) {
            if (xml.name() != u"screenshot") {
                skip();
                continue;
            }
            Screenshot s;
            int best = -1;
            Localized caption;
            while (xml.readNextStartElement()) {
                const auto n = xml.name();
                const auto a = xml.attributes();
                if (n == u"image") {
                    const auto t = a.value(u"type");
                    const int w = a.value(u"width").toInt();
                    const QString url = xml.readElementText().trimmed();
                    if (t == u"source") {
                        s.full = url;
                    } else if (t == u"thumbnail") {
                        const int d = std::abs(w - wanted);
                        if (best < 0 || d < best) {
                            best = d;
                            s.thumbnail = url;
                        }
                    }
                } else if (n == u"caption") {
                    caption.offer(simplified(xml.readElementText()), langScore(a.value(u"xml:lang"), locale));
                } else {
                    skip();
                }
            }
            s.caption = caption.text;
            if (s.thumbnail.isEmpty())
                s.thumbnail = s.full;
            if (!s.thumbnail.isEmpty())
                e.screenshots.append(s);
        }
    }

    void releases(CatalogEntry &e)
    {
        bool first = true;
        while (xml.readNextStartElement()) {
            if (xml.name() != u"release" || !first) {
                skip();
                continue;
            }
            first = false;   // collections list releases newest first
            const auto a = xml.attributes();
            e.version = a.value(u"version").toString();
            const qint64 ts = a.value(u"timestamp").toLongLong();
            if (ts > 0)
                e.released = QDateTime::fromSecsSinceEpoch(ts, QTimeZone::UTC);
            else if (a.hasAttribute(u"date"))
                e.released = QDateTime::fromString(a.value(u"date").toString(), Qt::ISODate);
            Localized notes;
            while (xml.readNextStartElement()) {
                if (xml.name() == u"description") {
                    const int s = langScore(xml.attributes().value(u"xml:lang"), locale);
                    if (s > notes.score)
                        notes.offer(readDescription(xml), s);
                    else
                        skip();
                } else {
                    skip();
                }
            }
            e.releaseNotes = notes.text;
        }
    }
};

} // namespace

QList<CatalogEntry> Catalog::parse(QIODevice *dev, const QString &remote, const QString &iconDir, const QString &locale)
{
    QList<CatalogEntry> out;
    QXmlStreamReader xml(dev);
    Parser p{xml, remote, iconDir, locale};
    if (!xml.readNextStartElement() || xml.name() != u"components")
        return out;
    while (xml.readNextStartElement()) {
        if (xml.name() == u"component") {
            if (auto e = p.component())
                out.append(std::move(*e));
        } else {
            xml.skipCurrentElement();
        }
    }
    return out;
}

QList<CatalogEntry> Catalog::parseFile(const QString &path, const QString &remote, const QString &iconDir,
                                       const QString &locale)
{
    if (path.endsWith(u".gz")) {
        QByteArray all, part(1 << 18, Qt::Uninitialized);
        gzFile z = gzopen(QFile::encodeName(path).constData(), "rb");
        if (!z)
            return {};
        int n = 0;
        while ((n = gzread(z, part.data(), unsigned(part.size()))) > 0)
            all.append(part.constData(), n);
        gzclose(z);
        if (n < 0)
            return {};
        QBuffer b(&all);
        b.open(QIODevice::ReadOnly);
        return parse(&b, remote, iconDir, locale);
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return parse(&f, remote, iconDir, locale);
}

QString Catalog::descriptionToRichText(const QString &markup)
{
    QXmlStreamReader xml(u"<description>"_s + markup + u"</description>"_s);
    xml.readNextStartElement();
    return readDescription(xml);
}

const QList<CategoryInfo> &Catalog::sections()
{
    static const QList<CategoryInfo> s = {
        {u"create"_s, QObject::tr("Create"), u"paintbrush.pointed"_s, u"Blue"_s},
        {u"work"_s, QObject::tr("Work"), u"paperplane"_s, u"Blue"_s},
        {u"play"_s, QObject::tr("Play"), u"gamecontroller"_s, u"Blue"_s},
        {u"develop"_s, QObject::tr("Develop"), u"hammer"_s, u"Blue"_s},
    };
    return s;
}

const QList<CategoryInfo> &Catalog::categories()
{
    // freedesktop main categories, in the order macOS lists its own categories (roughly)
    static const QList<CategoryInfo> c = {
        {u"AudioVideo"_s, QObject::tr("Music & Video"), u"music.note"_s, u"Pink"_s},
        {u"Development"_s, QObject::tr("Developer Tools"), u"hammer"_s, u"Indigo"_s},
        {u"Education"_s, QObject::tr("Education"), u"graduationcap"_s, u"Orange"_s},
        {u"Game"_s, QObject::tr("Games"), u"gamecontroller"_s, u"Red"_s},
        {u"Graphics"_s, QObject::tr("Graphics & Design"), u"paintbrush.pointed"_s, u"Purple"_s},
        {u"Network"_s, QObject::tr("Social & Web"), u"globe"_s, u"Cyan"_s},
        {u"Office"_s, QObject::tr("Productivity"), u"paperplane"_s, u"Blue"_s},
        {u"Science"_s, QObject::tr("Science"), u"lightbulb.fill"_s, u"Green"_s},
        {u"System"_s, QObject::tr("System"), u"gearshape"_s, u"Grey"_s},
        {u"Utility"_s, QObject::tr("Utilities"), u"wrench.and.screwdriver"_s, u"Grey"_s},
    };
    return c;
}

bool Catalog::inSection(const CatalogEntry &e, const QString &section)
{
    const auto has = [&e](std::initializer_list<const char16_t *> cats) {
        for (const char16_t *c : cats)
            if (e.categories.contains(QString::fromUtf16(c)))
                return true;
        return false;
    };
    if (section == u"create")
        return has({u"Graphics", u"AudioVideo", u"Audio", u"Video", u"Photography", u"3DGraphics"}) && !has({u"Game"});
    if (section == u"work")
        return has({u"Office", u"Finance", u"ProjectManagement", u"Calendar", u"Email", u"ContactManagement"})
               && !has({u"Game"});
    if (section == u"play")
        return has({u"Game"});
    if (section == u"develop")
        return has({u"Development", u"IDE", u"Debugger"});
    return e.categories.contains(section);
}

QString Catalog::flatpakArch()
{
    const QString a = QSysInfo::currentCpuArchitecture();
    if (a == u"arm64")
        return u"aarch64"_s;
    if (a == u"i386")
        return u"i386"_s;
    return a;   // x86_64
}

QList<Catalog::Source> Catalog::findSources(const QStringList &roots, const QString &arch)
{
    QHash<QString, Source> best;
    for (const QString &root : roots) {
        const QDir base(root + u"/appstream"_s);
        const QStringList remotes = base.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &remote : remotes) {
            const QString active = base.filePath(remote + u'/' + arch + u"/active"_s);
            const QString xml = active + u"/appstream.xml"_s;
            const QFileInfo fi(xml);
            if (!fi.exists())
                continue;
            // .timestamp in the arch dir is touched on every refresh, even when the content didn't change
            const QFileInfo stamp(base.filePath(remote + u'/' + arch + u"/.timestamp"_s));
            const QDateTime modified = stamp.exists() ? stamp.lastModified() : fi.lastModified();
            auto it = best.find(remote);
            if (it == best.end() || modified > it->modified)
                best.insert(remote, Source{remote, xml, active + u"/icons"_s, modified});
        }
    }
    QList<Source> out = best.values();
    std::sort(out.begin(), out.end(), [](const Source &a, const Source &b) { return a.remote < b.remote; });
    return out;
}

QList<Catalog::Source> Catalog::findArchSources(const QString &dir)
{
    QList<Source> out;
    const QDir xml(dir + u"/xml"_s);
    for (const QFileInfo &fi : xml.entryInfoList({u"*.xml.gz"_s}, QDir::Files, QDir::Name)) {
        const QString repo = fi.fileName().chopped(7);
        out.append({repo, fi.absoluteFilePath(), dir + u"/icons/archlinux-arch-"_s + repo, fi.lastModified()});
    }
    return out;
}

QList<CatalogEntry> Catalog::choose(const QList<CatalogEntry> &all, const QSet<QString> &flatpaks, const QSet<QString> &packages)
{
    // the same app: the same id, or the same name with the same last part of the id (gimp, org.gimp.GIMP)
    const auto keys = [](const CatalogEntry &e) {
        const QString id = e.id.toLower();
        return QStringList{id, id.section(u'.', -1) + u'|' + e.name.toLower()};
    };
    QHash<QString, qsizetype> flathub;
    for (qsizetype i = 0; i < all.size(); ++i)
        if (all[i].package.isEmpty())
            for (const QString &k : keys(all[i]))
                flathub.insert(k, i);
    QSet<qsizetype> drop;
    for (qsizetype i = 0; i < all.size(); ++i) {
        if (all[i].package.isEmpty())
            continue;
        for (const QString &k : keys(all[i])) {
            const auto it = flathub.constFind(k);
            if (it == flathub.constEnd())
                continue;
            drop.insert(packages.contains(all[i].package) && !flatpaks.contains(all[*it].id) ? *it : i);
            break;
        }
    }
    QList<CatalogEntry> out;
    for (qsizetype i = 0; i < all.size(); ++i)
        if (!drop.contains(i))
            out.append(all[i]);
    return out;
}

void Catalog::setEntries(QList<CatalogEntry> entries)
{
    // Quality order for listings (no download counts offline): verified, with screenshots, with an icon, then name.
    const auto score = [](const CatalogEntry &e) {
        return (e.verified ? 4 : 0) + (e.screenshots.isEmpty() ? 0 : 2) + (e.icon.isEmpty() ? 0 : 1);
    };
    std::stable_sort(entries.begin(), entries.end(), [&](const CatalogEntry &a, const CatalogEntry &b) {
        const int sa = score(a), sb = score(b);
        if (sa != sb)
            return sa > sb;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    m_entries.clear();
    m_index.clear();
    for (auto &e : entries) {
        if (m_index.contains(e.id))
            continue;   // the first remote (sorted by name) wins for duplicate ids
        m_index.insert(e.id, m_entries.size());
        m_entries.append(std::move(e));
    }
}

const CatalogEntry *Catalog::find(const QString &id) const
{
    const auto it = m_index.constFind(id);
    return it == m_index.constEnd() ? nullptr : &m_entries.at(*it);
}

QList<const CatalogEntry *> Catalog::search(const QString &text, int limit) const
{
    const QString q = text.trimmed();
    if (q.isEmpty())
        return {};
    QList<std::pair<int, const CatalogEntry *>> hits;
    for (const auto &e : m_entries) {
        int rank = -1;
        if (e.name.startsWith(q, Qt::CaseInsensitive))
            rank = 0;
        else if (e.name.contains(q, Qt::CaseInsensitive))
            rank = 1;
        else if (std::any_of(e.keywords.begin(), e.keywords.end(),
                             [&q](const QString &k) { return k.compare(q, Qt::CaseInsensitive) == 0; }))
            rank = 2;
        else if (e.summary.contains(q, Qt::CaseInsensitive) || e.id.contains(q, Qt::CaseInsensitive))
            rank = 3;
        if (rank >= 0)
            hits.append({rank, &e});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QList<const CatalogEntry *> out;
    for (const auto &h : std::as_const(hits)) {
        if (limit >= 0 && out.size() >= limit)
            break;
        out.append(h.second);
    }
    return out;
}

QList<const CatalogEntry *> Catalog::inCategory(const QString &category, int limit) const
{
    QList<const CatalogEntry *> out;
    for (const auto &e : m_entries) {
        if (limit >= 0 && out.size() >= limit)
            break;
        if (inSection(e, category))
            out.append(&e);
    }
    return out;
}

} // namespace appstore
