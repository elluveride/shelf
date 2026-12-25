#include "nowplaying.h"
#include "dbusarg.h"

#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDBusArgument>
#include <QDBusObjectPath>

using namespace Qt::StringLiterals;

namespace {
const QString kPrefix = u"org.mpris.MediaPlayer2."_s;
const QString kPath = u"/org/mpris/MediaPlayer2"_s;
const QString kRoot = u"org.mpris.MediaPlayer2"_s;
const QString kPlayer = u"org.mpris.MediaPlayer2.Player"_s;
const QString kProps = u"org.freedesktop.DBus.Properties"_s;

// a{sv} values inside a{sv} arrive as QDBusArgument; unwrap the Metadata map recursively enough for MPRIS
QVariant unwrap(const QVariant &v)
{
    if (v.canConvert<QDBusVariant>() && v.userType() == qMetaTypeId<QDBusVariant>())
        return unwrap(v.value<QDBusVariant>().variant());
    if (v.userType() == qMetaTypeId<QDBusArgument>()) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        switch (arg.currentType()) {
        case QDBusArgument::MapType: {
            if (!dbusHolds(v, "a{sv}"_L1))
                return {};
            QVariantMap m;
            arg >> m;
            for (auto it = m.begin(); it != m.end(); ++it)
                it.value() = unwrap(it.value());
            return m;
        }
        case QDBusArgument::ArrayType: {
            if (!dbusHolds(v, "as"_L1))
                return {};
            QStringList l;
            arg >> l;
            return l;
        }
        default:
            break;
        }
    }
    if (v.userType() == qMetaTypeId<QDBusObjectPath>())
        return v.value<QDBusObjectPath>().path();
    return v;
}
} // namespace

NowPlaying::NowPlaying(QObject *parent)
    : NowPlaying(QDBusConnection::sessionBus(), parent)
{
}

NowPlaying::NowPlaying(const QDBusConnection &bus, QObject *parent)
    : QObject(parent), m_bus(bus)
{
    init();
}

NowPlaying *NowPlaying::create(QQmlEngine *, QJSEngine *)
{
    static NowPlaying *instance = new NowPlaying(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

void NowPlaying::init()
{
    if (!m_bus.isConnected())
        return;
    m_bus.connect(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s,
                  u"NameOwnerChanged"_s, this, SLOT(onNameOwnerChanged(QString, QString, QString)));
    // every player's PropertiesChanged on the MPRIS path (sender = its unique name)
    m_bus.connect(QString(), kPath, kProps, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
    rescan();
}

void NowPlaying::rescan()
{
    if (!m_bus.isConnected() || !m_bus.interface())
        return;
    const QStringList names = m_bus.interface()->registeredServiceNames().value();
    for (const QString &n : names)
        if (n.startsWith(kPrefix) && !m_players.contains(n))
            addPlayer(n, m_bus.interface()->serviceOwner(n).value());
}

void NowPlaying::onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    if (!name.startsWith(kPrefix))
        return;
    Q_UNUSED(oldOwner)
    if (newOwner.isEmpty()) {
        if (m_players.remove(name))
            update();
        return;
    }
    addPlayer(name, newOwner);
}

void NowPlaying::addPlayer(const QString &service, const QString &owner)
{
    Player &p = m_players[service];
    p.service = service;
    p.owner = owner;
    p.activeStamp = ++m_clock;   // a player that just appeared counts as active
    fetch(service);
    update();
}

void NowPlaying::fetch(const QString &service)
{
    for (const QString &iface : {kRoot, kPlayer}) {
        auto msg = QDBusMessage::createMethodCall(service, kPath, kProps, u"GetAll"_s);
        msg << iface;
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 2000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
            w->deleteLater();
            QDBusPendingReply<QVariantMap> r = *w;
            if (r.isError() || !m_players.contains(service))
                return;
            apply(m_players[service], r.value(), false);
            update();
        });
    }
}

void NowPlaying::apply(Player &p, const QVariantMap &props, bool fromSignal)
{
    bool active = false;
    for (auto it = props.cbegin(); it != props.cend(); ++it) {
        const QVariant v = unwrap(it.value());
        const QString &k = it.key();
        if (k == u"Identity") p.identity = v.toString();
        else if (k == u"DesktopEntry") p.desktopEntry = v.toString();
        else if (k == u"PlaybackStatus") {
            const QString s = v.toString();
            if (s != p.status && s == u"Playing")
                active = true;
            p.status = s;
        } else if (k == u"Metadata") {
            const QVariantMap m = v.toMap();
            if (m != p.metadata && p.status == u"Playing")
                active = true;
            p.metadata = m;
        } else if (k == u"CanGoNext") p.canNext = v.toBool();
        else if (k == u"CanGoPrevious") p.canPrevious = v.toBool();
        else if (k == u"CanPlay") p.canPlay = v.toBool();
        else if (k == u"CanPause") p.canPause = v.toBool();
    }
    // a pause/stop is activity too when it comes live from the player (the user just used it)
    if (active || (fromSignal && props.contains(u"PlaybackStatus"_s)))
        p.activeStamp = ++m_clock;
}

void NowPlaying::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                                     const QDBusMessage &msg)
{
    Q_UNUSED(invalidated)
    if (interface != kPlayer && interface != kRoot)
        return;
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it->owner != msg.service())
            continue;
        apply(*it, changed, true);
        update();
        return;
    }
}

QString NowPlaying::pick(const QHash<QString, Player> &players)
{
    QString best;
    bool bestPlaying = false;
    quint64 bestStamp = 0;
    for (auto it = players.cbegin(); it != players.cend(); ++it) {
        const bool playing = it->status == u"Playing";
        if (best.isEmpty() || (playing && !bestPlaying) || (playing == bestPlaying && it->activeStamp > bestStamp)) {
            best = it.key();
            bestPlaying = playing;
            bestStamp = it->activeStamp;
        }
    }
    return best;
}

void NowPlaying::update()
{
    m_current = pick(m_players);
    Q_EMIT changed();
}

const NowPlaying::Player &NowPlaying::cur() const
{
    static const Player none;
    auto it = m_players.constFind(m_current);
    return it == m_players.cend() ? none : *it;
}

QVariantMap NowPlaying::parseMetadata(const QVariantMap &metadata)
{
    QVariantMap md;
    for (auto it = metadata.cbegin(); it != metadata.cend(); ++it)
        md.insert(it.key(), unwrap(it.value()));
    const QVariant artists = md.value(u"xesam:artist"_s);
    const QString artist = artists.typeId() == QMetaType::QStringList ? artists.toStringList().join(u", "_s)
                                                                     : artists.toString();
    QString art = md.value(u"mpris:artUrl"_s).toString();
    return {{u"title"_s, md.value(u"xesam:title"_s).toString()},
            {u"artist"_s, artist},
            {u"album"_s, md.value(u"xesam:album"_s).toString()},
            {u"artUrl"_s, art.isEmpty() ? QUrl() : QUrl(art.startsWith(u'/') ? u"file://"_s + art : art)}};
}

QString NowPlaying::title() const { return parseMetadata(cur().metadata).value(u"title"_s).toString(); }
QString NowPlaying::artist() const { return parseMetadata(cur().metadata).value(u"artist"_s).toString(); }
QString NowPlaying::album() const { return parseMetadata(cur().metadata).value(u"album"_s).toString(); }
QUrl NowPlaying::artUrl() const { return parseMetadata(cur().metadata).value(u"artUrl"_s).toUrl(); }

void NowPlaying::call(const QString &method)
{
    if (m_current.isEmpty())
        return;
    const QString iface = method == u"Raise" ? kRoot : kPlayer;
    m_bus.asyncCall(QDBusMessage::createMethodCall(m_current, kPath, iface, method), 2000);
}

void NowPlaying::playPause() { call(u"PlayPause"_s); }
void NowPlaying::next() { call(u"Next"_s); }
void NowPlaying::previous() { call(u"Previous"_s); }
void NowPlaying::raise() { call(u"Raise"_s); }
