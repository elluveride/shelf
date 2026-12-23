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
    QJsonObject o{{QStringLiteral("showPathBar"), m_pathBar},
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
