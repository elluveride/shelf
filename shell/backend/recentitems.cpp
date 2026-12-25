#include "recentitems.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace {
constexpr int kMaxHistory = 50;   // more than Settings' largest choice (50)

// SHELF_RECENT_HISTORY / SHELF_RECENT_XBEL override the files (the nested harness points them into its out dir,
// so shots never read or write the developer's real history)
QString fileFromEnv(const char *var, const QString &fallback)
{
    const QString v = qEnvironmentVariable(var);
    return v.isEmpty() ? fallback : v;
}
}

RecentItems::RecentItems(QObject *parent)
    : RecentItems(fileFromEnv("SHELF_RECENT_HISTORY",
                              QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                  + u"/shelf/recent-apps.json"_s),
                  fileFromEnv("SHELF_RECENT_XBEL",
                              QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                  + u"/recently-used.xbel"_s),
                  parent)
{
}

RecentItems::RecentItems(const QString &historyFile, const QString &xbelFile, QObject *parent)
    : QObject(parent), m_history(historyFile), m_xbel(xbelFile)
{
}

RecentItems *RecentItems::create(QQmlEngine *, QJSEngine *)
{
    static RecentItems *instance = new RecentItems(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QList<RecentItems::Document> RecentItems::parseXbel(const QByteArray &xml)
{
    QList<Document> out;
    QHash<QUrl, int> at;
    QXmlStreamReader r(xml);
    Document cur;
    bool inBookmark = false, inTitle = false;
    auto stamp = [](const QStringView s) {
        return s.isEmpty() ? QDateTime() : QDateTime::fromString(s.toString(), Qt::ISODateWithMs);
    };
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto name = r.name();
            if (name == u"bookmark") {
                inBookmark = true;
                cur = Document();
                cur.url = QUrl(r.attributes().value(u"href").toString());
                for (const auto key : {u"visited", u"modified", u"added"}) {
                    const QDateTime t = stamp(r.attributes().value(key));
                    if (t.isValid() && (!cur.used.isValid() || t > cur.used))
                        cur.used = t;
                }
            } else if (inBookmark && name == u"title") {
                inTitle = true;
            } else if (inBookmark && name == u"mime-type") {
                cur.mimeType = r.attributes().value(u"type").toString();
            } else if (inBookmark && name == u"application") {   // per-app "modified" is the last use by that app
                const QDateTime t = stamp(r.attributes().value(u"modified"));
                if (t.isValid() && (!cur.used.isValid() || t > cur.used))
                    cur.used = t;
            }
        } else if (r.isCharacters() && inTitle) {
            cur.name += r.text().toString();
        } else if (r.isEndElement()) {
            if (r.name() == u"title") {
                inTitle = false;
            } else if (r.name() == u"bookmark") {
                inBookmark = false;
                if (!cur.url.isLocalFile())
                    continue;
                if (cur.name.trimmed().isEmpty())
                    cur.name = cur.url.fileName();
                if (const auto it = at.constFind(cur.url); it != at.cend()) {
                    if (cur.used > out[*it].used)
                        out[*it] = cur;
                } else {
                    at.insert(cur.url, int(out.size()));
                    out << cur;
                }
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Document &a, const Document &b) { return a.used > b.used; });
    return out;
}

RecentItems::History RecentItems::load() const
{
    History h;
    QFile f(m_history);
    if (!f.open(QIODevice::ReadOnly))
        return h;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (const QJsonValue &v : o.value(u"apps"_s).toArray())
        if (!v.toString().isEmpty())
            h.apps << v.toString();
    h.clearedAt = QDateTime::fromString(o.value(u"clearedAt"_s).toString(), Qt::ISODateWithMs);
    return h;
}

void RecentItems::save(const History &h) const
{
    QDir().mkpath(QFileInfo(m_history).absolutePath());
    QSaveFile f(m_history);
    if (!f.open(QIODevice::WriteOnly))
        return;
    QJsonObject o{{u"apps"_s, QJsonArray::fromStringList(h.apps)}};
    if (h.clearedAt.isValid())
        o.insert(u"clearedAt"_s, h.clearedAt.toUTC().toString(Qt::ISODateWithMs));
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    f.commit();
}

void RecentItems::noteApp(const QString &appId)
{
    if (appId.isEmpty())
        return;
    History h = load();
    h.apps.removeAll(appId);
    h.apps.prepend(appId);
    while (h.apps.size() > kMaxHistory)
        h.apps.removeLast();
    save(h);
    Q_EMIT changed();
}

QStringList RecentItems::applications(int max) const
{
    return max <= 0 ? QStringList() : load().apps.mid(0, max);
}

QString RecentItems::symbolFor(const QString &mimeType)
{
    if (mimeType.startsWith(u"image/")) return u"photo"_s;
    if (mimeType.startsWith(u"audio/")) return u"music.note"_s;
    if (mimeType.startsWith(u"video/")) return u"film"_s;
    if (mimeType == u"text/html") return u"globe"_s;
    return u"doc"_s;
}

QVariantList RecentItems::documents(int max) const
{
    if (max <= 0)
        return {};
    QFile f(m_xbel);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QDateTime cleared = load().clearedAt;
    QVariantList out;
    for (const Document &d : parseXbel(f.readAll())) {
        if (cleared.isValid() && (!d.used.isValid() || d.used <= cleared))
            continue;
        const QFileInfo fi(d.url.toLocalFile());
        if (!fi.exists() || fi.isDir())
            continue;
        out << QVariantMap{{u"url"_s, d.url.toString()}, {u"name"_s, d.name}, {u"mimeType"_s, d.mimeType},
                           {u"icon"_s, symbolFor(d.mimeType)}};
        if (out.size() == max)
            break;
    }
    return out;
}

void RecentItems::clear()
{
    History h;
    h.clearedAt = QDateTime::currentDateTimeUtc();
    save(h);
    m_clearedNow = true;
    Q_EMIT changed();
}

void RecentItems::clockJumped(qint64 ms)
{
    History h = load();
    if (!m_clearedNow || !h.clearedAt.isValid())
        return;
    h.clearedAt = h.clearedAt.addMSecs(ms);
    save(h);
    Q_EMIT changed();
}
