#include "launcherentries.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>

#include <QtEndian>

#include <algorithm>

using namespace Qt::StringLiterals;

LauncherEntries::LauncherEntries(QObject *parent)
    : QObject(parent), m_watch(new QDBusServiceWatcher(this))
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    m_watch->setConnection(bus);
    m_watch->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watch, &QDBusServiceWatcher::serviceUnregistered, this, &LauncherEntries::forget);   // the app quit
    bus.registerService(u"com.canonical.Unity"_s);
    bus.connect(QString(), QString(), u"com.canonical.Unity.LauncherEntry"_s, u"Update"_s, this,
                SLOT(onUpdate(QString, QVariantMap)));
}

LauncherEntries *LauncherEntries::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new LauncherEntries(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QString LauncherEntries::idFromUri(const QString &uri)
{
    QString id = uri;
    if (id.startsWith(u"application://"_s))
        id.remove(0, 14);
    if (id.endsWith(u".desktop"_s))
        id.chop(8);
    return id;
}

void LauncherEntries::onUpdate(const QString &appUri, const QVariantMap &changes)
{
    const QString sender = calledFromDBus() ? message().service() : QString();
    if (!sender.isEmpty())
        m_watch->addWatchedService(sender);
    apply(sender, appUri, changes);
}

void LauncherEntries::apply(const QString &sender, const QString &appUri, const QVariantMap &changes)
{
    const QString id = idFromUri(appUri);
    if (id.isEmpty())
        return;
    const bool had = !badge(id).isEmpty();
    Entry &e = m_entries[id];
    const QVariantMap before = e.state;
    e.sender = sender;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it)   // only what changed is sent
        e.state.insert(it.key(), it.value());
    if (e.state == before)
        return;
    ++m_revision;
    Q_EMIT changed();
    if (!had && !badge(id).isEmpty())
        Q_EMIT badgeShown(id);
}

void LauncherEntries::forget(const QString &sender)
{
    m_watch->removeWatchedService(sender);
    if (m_entries.removeIf([&](auto it) { return it.value().sender == sender; })) {
        ++m_revision;
        Q_EMIT changed();
    }
}

QString LauncherEntries::badge(const QString &appId) const
{
    const QVariantMap s = m_entries.value(appId).state;
    const qlonglong n = s.value(u"count"_s).toLongLong();
    if (!s.value(u"count-visible"_s).toBool() || n <= 0)
        return {};
    return n > 99 ? u"99+"_s : QString::number(n);
}

qreal LauncherEntries::progress(const QString &appId) const
{
    const QVariantMap s = m_entries.value(appId).state;
    return s.value(u"progress-visible"_s).toBool() ? std::clamp(s.value(u"progress"_s).toDouble(), 0.0, 1.0) : -1.0;
}

QString LauncherEntries::picture(const QString &appId) const
{
    // any program on the bus can send this: the size is looked at before the picture is opened
    const QByteArray png = m_entries.value(appId).state.value(u"shelf-picture"_s).toByteArray();
    if (png.size() < 24 || png.size() > 512 * 1024 || !png.startsWith("\x89PNG\r\n\x1a\n"))
        return {};
    const quint32 w = qFromBigEndian<quint32>(png.constData() + 16), h = qFromBigEndian<quint32>(png.constData() + 20);
    if (w == 0 || w > 1024 || h != w)
        return {};
    return u"data:image/png;base64,"_s + QString::fromLatin1(png.toBase64());
}
