#include "nowplaying.h"
#include "dbusarg.h"

#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {
const QString kPrefix = u"org.mpris.MediaPlayer2."_s;
const QString kPath = u"/org/mpris/MediaPlayer2"_s;
const QString kRoot = u"org.mpris.MediaPlayer2"_s;
const QString kPlayer = u"org.mpris.MediaPlayer2.Player"_s;
bool timedOut(const QDBusError &e) { return e.type() == QDBusError::NoReply || e.type() == QDBusError::Timeout || e.type() == QDBusError::TimedOut; }
const QString kMozilla = u"org.mozilla."_s;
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
    m_time.start();
    m_hold.setSingleShot(true);
    m_hold.setInterval(kHoldMs);
    connect(&m_hold, &QTimer::timeout, this, [this] {
        for (Player &p : m_players)
            p.held = false;
        update();
    });
    m_hung.setSingleShot(true);
    connect(&m_hung, &QTimer::timeout, this, &NowPlaying::recheckHung);
    m_artWait.setInterval(200);
    connect(&m_artWait, &QTimer::timeout, this, &NowPlaying::artTick);
    m_posDelay.setSingleShot(true);
    connect(&m_posDelay, &QTimer::timeout, this, [this] { fetchPosition(); });
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        // counted on from the last answer; a video that is buffering falls behind, so ask again now and then
        if (++m_ticks % 5 == 0 || (length() > 0 && position() >= length()))
            fetchPosition();
        Q_EMIT positionChanged();
    });
    if (!m_bus.isConnected())
        return;
    if (const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation); !run.isEmpty())
        m_artDir = run + u"/shelf-nowplaying"_s;
    m_bus.connect(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s,
                  u"NameOwnerChanged"_s, this, SLOT(onNameOwnerChanged(QString, QString, QString)));
    // every player's PropertiesChanged on the MPRIS path (sender = its unique name)
    m_bus.connect(QString(), kPath, kProps, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
    m_bus.connect(QString(), kPath, kPlayer, u"Seeked"_s, this, SLOT(onSeeked(qlonglong, QDBusMessage)));
    rescan();
}

void NowPlaying::rescan()
{
    if (!m_bus.isConnected() || !m_bus.interface())
        return;
    const QStringList names = m_bus.interface()->registeredServiceNames().value();
    for (const QString &n : names)
        if (isMusicRemote(n))
            m_musicOwners.insert(m_bus.interface()->serviceOwner(n).value());
    for (const QString &n : names)
        if (n.startsWith(kPrefix) && !m_players.contains(n))
            addPlayer(n, m_bus.interface()->serviceOwner(n).value());
}

void NowPlaying::onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    if (name.startsWith(kMozilla) && isMusicRemote(name)) {
        m_musicOwners.remove(oldOwner);
        if (newOwner.isEmpty())
            return;
        m_musicOwners.insert(newOwner);
        for (Player &p : m_players)
            if (p.owner == newOwner && !p.music) {
                p.music = true;
                update();
            }
        return;
    }
    if (!name.startsWith(kPrefix))
        return;
    if (newOwner.isEmpty()) {
        if (m_players.remove(name))
            update();
        return;
    }
    addPlayer(name, newOwner);
}

void NowPlaying::addPlayer(const QString &service, const QString &owner)
{
    Player p;
    p.service = service;
    p.owner = owner;
    p.music = m_musicOwners.contains(owner);
    p.browser = isBrowser(service);
    p.activeStamp = ++m_clock;   // a player that just appeared counts as active
    m_players.insert(service, p);
    findOrigin(service);
    fetch(service);
    update();
}

// ---- whose player it is

bool NowPlaying::isMusicProfile(const QString &path)
{
    const QString p = QDir::cleanPath(path);   // Flatpak: ~/.var/app/app.zen_browser.zen/shelf-music, else ~/.local/share/shelf/music
    return p.endsWith(u"/shelf-music") || p.endsWith(u"/shelf/music");
}

bool NowPlaying::isMusicRemote(const QString &busName)
{
    if (!busName.startsWith(kMozilla))
        return false;
    // base64 with '+', '/' and '=' all written as '_'; the letters that matter here never encode to '+' or '/'
    QByteArray b = busName.section(u'.', 3).toLatin1();
    b.replace('_', '/');
    while (b.endsWith('/'))
        b.chop(1);
    return isMusicProfile(QString::fromUtf8(QByteArray::fromBase64(b)));
}

bool NowPlaying::isBrowser(const QString &service)
{
    const QString n = service.mid(kPrefix.size()).toLower();
    for (const auto *b : {u"firefox", u"zen", u"librewolf", u"chromium", u"chrome", u"brave", u"vivaldi", u"edge", u"opera", u"plasma-browser"})
        if (n.startsWith(QStringView(b)))
            return true;
    return false;
}

NowPlaying::Origin NowPlaying::originOf(qint64 pid, const QString &proc)
{
    const auto read = [](const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.read(256 * 1024) : QByteArray();
    };
    const auto musicArgs = [&](const QString &p) {
        const QList<QByteArray> args = read(proc + u'/' + p + u"/cmdline"_s).split('\0');
        for (qsizetype i = 0; i + 1 < args.size(); ++i)
            if ((args[i] == "--profile" || args[i] == "-profile") && isMusicProfile(QString::fromUtf8(args[i + 1])))
                return true;
        return false;
    };
    Origin o;
    if (pid <= 1)
        return o;
    o.music = musicArgs(QString::number(pid));
    // "0::/user.slice/.../app-flatpak-app.zen_browser.zen-4173201039.scope": the proxy and the app are in one scope
    const QString cgroup = QString::fromUtf8(read(proc + u"/%1/cgroup"_s.arg(pid))).section(u"::"_s, 1).trimmed();
    QString scope = cgroup.section(u'/', -1);
    if (!scope.startsWith(u"app-flatpak-") || !scope.endsWith(u".scope"))
        return o;
    scope = scope.mid(12).chopped(6);
    o.flatpak = scope.left(scope.lastIndexOf(u'-')).replace(u"\\x2d"_s, u"-"_s);
    if (!o.music) {
        const auto pids = read((proc == u"/proc" ? u"/sys/fs/cgroup"_s : proc) + cgroup + u"/cgroup.procs"_s).split('\n');
        o.music = std::any_of(pids.begin(), pids.end(), [&](const QByteArray &p) { return !p.isEmpty() && musicArgs(QString::fromLatin1(p)); });
    }
    return o;
}

void NowPlaying::findOrigin(const QString &service)
{
    auto msg = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s,
                                              u"GetConnectionUnixProcessID"_s);
    msg << service;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, kCallMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
        w->deleteLater();
        const QDBusPendingReply<uint> r = *w;
        const auto it = m_players.find(service);
        if (r.isError() || it == m_players.end())
            return;
        const Origin o = originOf(r.value());
        it->flatpak = o.flatpak;
        it->music = it->music || o.music;
        update();
    });
}

QString NowPlaying::displayName(const Player &p)
{
    if (p.music)
        return u"Music"_s;
    QString n = oneLine(p.identity, 60);
    if (n.startsWith(u"Mozilla ") && n.size() > 8) {   // "Mozilla zen", "Mozilla firefox"
        n = n.mid(8);
        n[0] = n[0].toUpper();
    }
    return n;
}

QString NowPlaying::appId() const
{
    const Player &p = cur();
    return p.music ? kMusicApp : !p.flatpak.isEmpty() ? p.flatpak : p.desktopEntry;
}

QString NowPlaying::musicService() const
{
    for (const Player &p : m_players)
        if (p.music)
            return p.service;
    return {};
}

QVariantMap NowPlaying::music() const
{
    const auto it = m_players.constFind(musicService());
    if (it == m_players.cend())
        return {{u"available"_s, false}};
    const QVariantMap md = parseMetadata(it->metadata);
    return {{u"available"_s, true}, {u"title"_s, md[u"title"_s]}, {u"artist"_s, md[u"artist"_s]}, {u"album"_s, md[u"album"_s]},
            {u"playing"_s, it->status == u"Playing"}, {u"canPlayPause"_s, canPlayPause(*it)},
            {u"canNext"_s, it->canNext}, {u"canPrevious"_s, it->canPrevious}};
}

// ---- properties

void NowPlaying::fetch(const QString &service)
{
    for (const QString &iface : {kRoot, kPlayer}) {
        auto msg = QDBusMessage::createMethodCall(service, kPath, kProps, u"GetAll"_s);
        msg << iface;
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, kCallMs), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
            w->deleteLater();
            QDBusPendingReply<QVariantMap> r = *w;
            if (!m_players.contains(service))
                return;
            answered(service, !r.isError() || !timedOut(r.error()));
            if (r.isError())
                return;
            apply(m_players[service], r.value(), false);
            update();
        });
    }
}

QString NowPlaying::trackOf(const Player &p)
{
    const QVariantMap md = parseMetadata(p.metadata);
    return p.metadata.value(u"mpris:trackid"_s).toString() + u'\n' + md[u"title"_s].toString() + u'\n' + md[u"artist"_s].toString();
}

void NowPlaying::apply(Player &p, const QVariantMap &props, bool fromSignal)
{
    // the song before the state: both can come in one message
    if (const auto it = props.constFind(u"Metadata"_s); it != props.cend()) {
        const QString before = trackOf(p);
        const bool first = p.metadata.isEmpty();
        p.metadata = unwrap(*it).toMap();
        if (!first && trackOf(p) != before)
            setPosition(p, 0);
        updateArt(p);
    }
    for (auto it = props.cbegin(); it != props.cend(); ++it) {
        const QVariant v = unwrap(it.value());
        const QString &k = it.key();
        if (k == u"Identity") p.identity = v.toString();
        else if (k == u"DesktopEntry") p.desktopEntry = v.toString();
        else if (k == u"PlaybackStatus") {
            const QString s = v.toString();
            if (s == p.status)
                continue;
            setPosition(p, positionOf(p));   // counted with the old state up to now
            if (s == u"Playing") {
                // paused for a moment between two songs is no new start
                const bool sameRun = p.pausedAt >= 0 && m_time.elapsed() - p.pausedAt < kSameRunMs && trackOf(p) != p.pausedTrack;
                p.activeStamp = sameRun ? p.runStamp : ++m_clock;
                p.held = false;
            } else if (p.status == u"Playing") {
                p.pausedAt = m_time.elapsed();
                p.pausedTrack = trackOf(p);
                p.runStamp = p.activeStamp;
                p.activeStamp = ++m_clock;      // a pause is activity too: the user just used it
                if (p.service == m_current) {   // stays where it can be resumed
                    p.held = s == u"Paused";
                    m_hold.start();
                }
            } else if (fromSignal) {
                p.activeStamp = ++m_clock;
            }
            p.status = s;
        } else if (k == u"CanGoNext") p.canNext = v.toBool();
        else if (k == u"CanGoPrevious") p.canPrevious = v.toBool();
        else if (k == u"CanPlay") p.canPlay = v.toBool();
        else if (k == u"CanPause") p.canPause = v.toBool();
        else if (k == u"CanSeek") p.canSeek = v.toBool();
        else if (k == u"Rate") {
            setPosition(p, positionOf(p));
            p.rate = v.toDouble() > 0 ? v.toDouble() : 1;
        }
    }
    if (const auto it = props.constFind(u"Position"_s); it != props.cend())
        setPosition(p, unwrap(*it).toLongLong() / 1e6);
}

void NowPlaying::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                                     const QDBusMessage &msg)
{
    if (interface != kPlayer && interface != kRoot)
        return;
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it->owner != msg.service())
            continue;
        const QString track = trackOf(*it), status = it->status;
        it->hung = false;
        apply(*it, changed, true);
        if (!invalidated.isEmpty())   // a player may only say that something changed
            fetch(it.key());
        const bool moved = track != trackOf(*it) || status != it->status;
        update();
        if (moved)
            fetchPosition(800);   // right now many players still answer with the old song's
        return;
    }
}

QString NowPlaying::pick(const QHash<QString, Player> &players)
{
    const auto rank = [](const Player &p) {
        const bool playing = p.status == u"Playing";
        return std::tuple(!p.hung, playing, p.status != u"Stopped", playing || p.music || !p.browser || p.held, p.activeStamp);
    };
    const auto it = std::max_element(players.cbegin(), players.cend(), [&](const Player &a, const Player &b) { return rank(a) < rank(b); });
    return it == players.cend() ? QString() : it.key();
}

void NowPlaying::update()
{
    const QString before = m_current;
    m_current = pick(m_players);
    if (before != m_current)
        fetchPosition();
    tickWhileWatched();
    Q_EMIT changed();
    Q_EMIT positionChanged();
}

const NowPlaying::Player &NowPlaying::cur() const
{
    static const Player none;
    auto it = m_players.constFind(m_current);
    return it == m_players.cend() ? none : *it;
}

QString NowPlaying::oneLine(const QString &text, int max)
{
    QString out;
    for (const QChar c : text.left(4 * max)) {
        // directional overrides could turn the rest of a line around ("Artist \u2014 Title" in a menu)
        if ((c >= QChar(0x202a) && c <= QChar(0x202e)) || (c >= QChar(0x2066) && c <= QChar(0x2069)))
            continue;
        out += c.isSpace() || c.category() == QChar::Other_Control ? QChar(u' ') : c;
    }
    out = out.simplified();
    if (out.size() <= max)
        return out;
    out.truncate(max - 1);
    if (out.back().isHighSurrogate())
        out.chop(1);
    return out + QChar(0x2026);
}

// ---- position

double NowPlaying::lengthOf(const Player &p)
{
    const double s = p.metadata.value(u"mpris:length"_s).toLongLong() / 1e6;
    return s > 0 && s < 100 * 3600 ? s : 0;   // live streams: missing, 0 or as long as the number goes
}

double NowPlaying::positionOf(const Player &p) const
{
    const double at = p.posBase + (p.status == u"Playing" ? (m_time.elapsed() - p.posAt) / 1000.0 * p.rate : 0);
    const double end = lengthOf(p);
    return qMax(0.0, end > 0 ? qMin(at, end) : at);
}

void NowPlaying::setPosition(Player &p, double seconds)
{
    p.posBase = seconds;
    p.posAt = m_time.elapsed();
}

void NowPlaying::fetchPosition(int delayMs)
{
    if (m_watchers.isEmpty() || m_current.isEmpty())
        return;
    if (delayMs > 0) {
        m_posDelay.start(delayMs);
        return;
    }
    auto msg = QDBusMessage::createMethodCall(m_current, kPath, kProps, u"Get"_s);
    msg << kPlayer << u"Position"_s;
    const QString service = m_current;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, kCallMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> r = *w;
        const auto it = m_players.find(service);
        if (r.isError() || it == m_players.end())
            return;
        setPosition(*it, r.value().variant().toLongLong() / 1e6);
        Q_EMIT positionChanged();
    });
}

void NowPlaying::onSeeked(qlonglong position, const QDBusMessage &msg)
{
    for (Player &p : m_players)
        if (p.owner == msg.service()) {
            setPosition(p, position / 1e6);
            Q_EMIT positionChanged();
            return;
        }
}

void NowPlaying::watchPosition(QObject *who, bool on, bool tick)
{
    if (!who)
        return;
    const bool had = m_watchers.contains(who);
    if (on) {
        m_watchers.insert(who, tick);
        if (!had) {
            connect(who, &QObject::destroyed, this, [this, who] { m_watchers.remove(who); tickWhileWatched(); });
            fetchPosition();
        }
    } else if (had) {
        m_watchers.remove(who);
        disconnect(who, &QObject::destroyed, this, nullptr);
    }
    tickWhileWatched();
}

void NowPlaying::tickWhileWatched()
{
    const bool on = playing() && std::any_of(m_watchers.cbegin(), m_watchers.cend(), [](bool tick) { return tick; });
    if (on != m_tick.isActive())
        on ? m_tick.start() : m_tick.stop();
}

void NowPlaying::seek(qreal seconds)
{
    const auto it = m_players.find(m_current);
    if (it == m_players.end() || !canSeek())
        return;
    const qreal to = qBound(0.0, seconds, length());
    const QString track = it->metadata.value(u"mpris:trackid"_s).toString();
    if (track.startsWith(u'/') && track != u"/org/mpris/MediaPlayer2/TrackList/NoTrack")
        call(m_current, u"SetPosition"_s, {QVariant::fromValue(QDBusObjectPath(track)), qlonglong(to * 1e6)});
    else
        call(m_current, u"Seek"_s, {qlonglong((to - position()) * 1e6)});
    setPosition(*it, to);
    Q_EMIT positionChanged();
    fetchPosition(800);
}

// ---- artwork

bool NowPlaying::loadArt(Player &p, const QString &file)
{
    constexpr qint64 kMax = 16 * 1024 * 1024;
    const QFileInfo info(file);
    if (m_artDir.isEmpty() || !info.isFile() || info.size() <= 0 || info.size() > kMax)
        return false;
    const QString key = file + u'|' + QString::number(info.lastModified().toMSecsSinceEpoch()) + u'|' + QString::number(info.size());
    if (key == p.artKey && !p.art.isEmpty())
        return true;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = f.read(kMax);
    if (data.isEmpty() || !QDir().mkpath(m_artDir))
        return false;
    QFile::setPermissions(m_artDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString copy = m_artDir + u"/art-"_s + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex().left(20));
    if (!QFile::exists(copy)) {
        QSaveFile out(copy);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit())
            return false;
        // the newest few stay: another surface may still be loading the one before
        const QFileInfoList all = QDir(m_artDir).entryInfoList({u"art-*"_s}, QDir::Files, QDir::Time);
        for (qsizetype i = 8; i < all.size(); ++i)
            if (std::none_of(m_players.cbegin(), m_players.cend(), [&](const Player &o) { return o.art.toLocalFile() == all[i].filePath(); }))
                QFile::remove(all[i].filePath());
    }
    p.artKey = key;
    p.art = QUrl::fromLocalFile(copy);
    return true;
}

void NowPlaying::updateArt(Player &p)
{
    const QUrl url = parseMetadata(p.metadata).value(u"artUrl"_s).toUrl();
    const bool remote = url.scheme() == u"https" || url.scheme() == u"http" || url.scheme() == u"data";
    if (remote)
        p.art = url;
    if (remote || (url.isLocalFile() && loadArt(p, url.toLocalFile()))) {
        p.artTicks = -1;
        return;
    }
    // Zen names the new song first and its picture a moment later: the old one stays that long (artTick)
    p.artTicks = 0;
    m_artWait.start();
}

void NowPlaying::artTick()
{
    bool waiting = false, gone = false;
    for (Player &p : m_players) {
        if (p.artTicks < 0)
            continue;
        const QUrl url = parseMetadata(p.metadata).value(u"artUrl"_s).toUrl();
        if (url.isLocalFile() && loadArt(p, url.toLocalFile())) {
            p.artTicks = -1;
            gone = true;
            continue;
        }
        if (++p.artTicks == 4 && !p.art.isEmpty()) {
            p.art.clear();
            p.artKey.clear();
            gone = true;
        }
        if (p.artTicks >= 15)
            p.artTicks = -1;
        else
            waiting = true;
    }
    if (!waiting)
        m_artWait.stop();
    if (gone)
        Q_EMIT changed();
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
    return {{u"title"_s, oneLine(md.value(u"xesam:title"_s).toString())},
            {u"artist"_s, oneLine(artist)},
            {u"album"_s, oneLine(md.value(u"xesam:album"_s).toString())},
            {u"artUrl"_s, art.isEmpty() ? QUrl() : QUrl(art.startsWith(u'/') ? u"file://"_s + art : art)}};
}

QString NowPlaying::title() const { return parseMetadata(cur().metadata).value(u"title"_s).toString(); }
QString NowPlaying::artist() const { return parseMetadata(cur().metadata).value(u"artist"_s).toString(); }
QString NowPlaying::album() const { return parseMetadata(cur().metadata).value(u"album"_s).toString(); }
QUrl NowPlaying::artUrl() const { return cur().art; }

// ---- commands

void NowPlaying::call(const QString &service, const QString &method, const QVariantList &args)
{
    if (service.isEmpty() || method.isEmpty())
        return;
    auto msg = QDBusMessage::createMethodCall(service, kPath, method == u"Raise" ? kRoot : kPlayer, method);
    msg.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, kCallMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w] {
        w->deleteLater();
        answered(service, !w->isError() || !timedOut(w->error()));
    });
}

void NowPlaying::answered(const QString &service, bool ok)
{
    const auto it = m_players.find(service);
    if (it == m_players.end() || it->hung == !ok)
        return;
    it->hung = !ok;
    if (ok)
        it->retries = 0;
    else
        m_hung.start(5000);
    update();
}

void NowPlaying::recheckHung()
{
    // a few times only: a player that comes back later says so with its next signal
    int next = 0;
    for (auto it = m_players.begin(); it != m_players.end(); ++it)
        if (it->hung && it->retries < 5) {
            next = qMax(next, 5000 << ++it->retries);
            fetch(it.key());
        }
    if (next)
        m_hung.start(next);
}

void NowPlaying::playPause() { call(m_current, u"PlayPause"_s); }
void NowPlaying::next() { call(m_current, u"Next"_s); }
void NowPlaying::previous() { call(m_current, u"Previous"_s); }
void NowPlaying::pause() { call(m_current, u"Pause"_s); }
void NowPlaying::stop()
{
    // Firefox takes its player off the bus after Stop, and nothing could start it again: pause there
    call(m_current, cur().browser ? u"Pause"_s : u"Stop"_s);
}
void NowPlaying::raise() { call(m_current, u"Raise"_s); }
void NowPlaying::musicCommand(const QString &what)
{
    call(musicService(), what == u"playpause" ? u"PlayPause"_s : what == u"next" ? u"Next"_s : what == u"previous" ? u"Previous"_s : QString());
}
