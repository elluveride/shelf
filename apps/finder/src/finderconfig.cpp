#include "finderconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

FinderConfig::FinderConfig(QObject *parent)
    : FinderConfig(defaultFile(), parent)
{
}

FinderConfig::FinderConfig(const QString &file, QObject *parent)
    : QObject(parent), m_file(file)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(400);
    connect(&m_saveTimer, &QTimer::timeout, this, &FinderConfig::save);
    load();
}

FinderConfig::~FinderConfig()
{
    if (m_dirty)
        save();
}

QString FinderConfig::defaultFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/finder.json");
}

bool FinderConfig::validView(const QString &view)
{
    return view == u"icons" || view == u"list" || view == u"columns" || view == u"gallery";
}

QString FinderConfig::key(const QUrl &url)
{
    QUrl u = url.adjusted(QUrl::StripTrailingSlash | QUrl::NormalizePathSegments);
    QString s = u.toString();
    if (s.endsWith(u':'))   // "trash:" / "applications:" and "trash:/" are the same place
        s += u'/';
    return s;
}

QString FinderConfig::viewFor(const QUrl &url) const
{
    return m_views.value(key(url), m_defaultView);
}

void FinderConfig::setView(const QUrl &url, const QString &view)
{
    if (!validView(view) || viewFor(url) == view)
        return;
    m_views.insert(key(url), view);
    scheduleSave();
    Q_EMIT changed();
}

bool FinderConfig::validOption(const QString &key, const QVariant &value)
{
    static const QStringList roles{QStringLiteral("name"), QStringLiteral("kind"), QStringLiteral("modified"),
                                   QStringLiteral("created"), QStringLiteral("size"), QStringLiteral("tags")};
    if (key == u"sortRole")
        return roles.contains(value.toString());
    if (key == u"groupBy")
        return value.typeId() == QMetaType::QString && (value.toString().isEmpty() || roles.contains(value.toString()));
    if (key == u"sortAscending" || key == u"folderSizes")
        return value.typeId() == QMetaType::Bool;
    if (key == u"iconSize")
        return value.toDouble() >= 16 && value.toDouble() <= 256;
    return false;
}

QVariantMap FinderConfig::options(const QUrl &url) const
{
    QVariantMap o{{QStringLiteral("sortRole"), QStringLiteral("name")}, {QStringLiteral("sortAscending"), true},
                  {QStringLiteral("groupBy"), QString()}, {QStringLiteral("iconSize"), 64}, {QStringLiteral("folderSizes"), false}};
    o.insert(m_defaults);
    o.insert(m_options.value(key(url)));
    return o;
}

void FinderConfig::setOption(const QUrl &url, const QString &name, const QVariant &value)
{
    if (!validOption(name, value) || options(url).value(name) == value)
        return;
    m_options[key(url)].insert(name, value);
    scheduleSave();
}

void FinderConfig::useAsDefaults(const QUrl &url)
{
    m_defaults = options(url);
    m_defaultView = viewFor(url);
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::setShowPreview(bool v)
{
    if (v == m_preview)
        return;
    m_preview = v;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::addRecentFolder(const QString &url)
{
    if (!url.startsWith(u"file:") || (!m_recentFolders.isEmpty() && m_recentFolders.constFirst() == url))
        return;
    m_recentFolders.removeAll(url);
    m_recentFolders.prepend(url);
    while (m_recentFolders.size() > 10)
        m_recentFolders.removeLast();
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::clearRecentFolders()
{
    m_recentFolders.clear();
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::setShowPathBar(bool v)
{
    if (v == m_pathBar)
        return;
    m_pathBar = v;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::setShowStatusBar(bool v)
{
    if (v == m_statusBar)
        return;
    m_statusBar = v;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::setShowHidden(bool v)
{
    if (v == m_hidden)
        return;
    m_hidden = v;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::setDefaultView(const QString &v)
{
    if (!validView(v) || v == m_defaultView)
        return;
    m_defaultView = v;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::load()
{
    QFile f(m_file);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_pathBar = o.value(QStringLiteral("showPathBar")).toBool(m_pathBar);
    m_statusBar = o.value(QStringLiteral("showStatusBar")).toBool(m_statusBar);
    m_lastServer = o.value(QStringLiteral("lastServer")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("servers")).toArray())
        if (v.isString())
            m_servers.append(v.toString());
    m_hidden = o.value(QStringLiteral("showHidden")).toBool(m_hidden);
    const QString dv = o.value(QStringLiteral("defaultView")).toString();
    if (validView(dv))
        m_defaultView = dv;
    m_preview = o.value(QStringLiteral("showPreview")).toBool(m_preview);
    for (const QJsonValue &v : o.value(QStringLiteral("recentFolders")).toArray())
        if (v.toString().startsWith(u"file:") && m_recentFolders.size() < 10)
            m_recentFolders.append(v.toString());
    const auto valid = [](const QJsonObject &from) {
        QVariantMap m;
        for (auto it = from.begin(); it != from.end(); ++it)
            if (validOption(it.key(), it.value().toVariant()))
                m.insert(it.key(), it.value().toVariant());
        return m;
    };
    m_defaults = valid(o.value(QStringLiteral("defaultOptions")).toObject());
    const QJsonObject options = o.value(QStringLiteral("options")).toObject();
    for (auto it = options.begin(); it != options.end(); ++it)
        if (const QVariantMap m = valid(it.value().toObject()); !m.isEmpty())
            m_options.insert(it.key(), m);
    const QJsonObject views = o.value(QStringLiteral("views")).toObject();
    for (auto it = views.begin(); it != views.end(); ++it)
        if (validView(it.value().toString()))
            m_views.insert(it.key(), it.value().toString());
}

void FinderConfig::addServer(const QString &url)
{
    if (url.isEmpty() || m_servers.contains(url))
        return;
    m_servers.append(url);
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::removeServer(const QString &url)
{
    if (m_servers.removeAll(url) == 0)
        return;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::setLastServer(const QString &url)
{
    if (url == m_lastServer)
        return;
    m_lastServer = url;
    scheduleSave();
    Q_EMIT changed();
}

void FinderConfig::scheduleSave()
{
    m_dirty = true;
    m_saveTimer.start();
}

void FinderConfig::save()
{
    m_saveTimer.stop();
    m_dirty = false;
    QJsonObject views;
    for (auto it = m_views.cbegin(); it != m_views.cend(); ++it)
        views.insert(it.key(), it.value());
    QJsonObject options;
    for (auto it = m_options.cbegin(); it != m_options.cend(); ++it)
        options.insert(it.key(), QJsonObject::fromVariantMap(it.value()));
    QJsonObject o{{QStringLiteral("showPreview"), m_preview},
                  {QStringLiteral("recentFolders"), QJsonArray::fromStringList(m_recentFolders)},
                  {QStringLiteral("defaultOptions"), QJsonObject::fromVariantMap(m_defaults)},
                  {QStringLiteral("options"), options},
                  {QStringLiteral("showPathBar"), m_pathBar},
                  {QStringLiteral("showStatusBar"), m_statusBar},
                  {QStringLiteral("showHidden"), m_hidden},
                  {QStringLiteral("defaultView"), m_defaultView},
                  {QStringLiteral("servers"), QJsonArray::fromStringList(m_servers)},
                  {QStringLiteral("lastServer"), m_lastServer},
                  {QStringLiteral("views"), views}};
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile f(m_file);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    f.commit();
}
