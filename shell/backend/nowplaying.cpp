#include "nowplaying.h"
#include "dbusarg.h"
#include "musicservice.h"

#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <tuple>
#include <utility>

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
    m_gather.setSingleShot(true);
    m_gather.setInterval(kGatherMs);
    connect(&m_gather, &QTimer::timeout, this, &NowPlaying::applyChanges);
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
        if (const QString kind = remoteService(n); !kind.isEmpty())
            if (const QString owner = m_bus.interface()->serviceOwner(n).value(); !owner.isEmpty())   // gone meanwhile
                m_musicOwners.insert(owner, kind);
    for (const QString &n : names)
        if (n.startsWith(kPrefix) && !m_players.contains(n))
            addPlayer(n, m_bus.interface()->serviceOwner(n).value());
}

void NowPlaying::onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    if (const QString kind = remoteService(name); !kind.isEmpty()) {
        m_musicOwners.remove(oldOwner);
        if (newOwner.isEmpty())
            return;
        m_musicOwners.insert(newOwner, kind);
        for (Player &p : m_players)
            if (p.owner == newOwner && setService(p, kind))
                update();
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
    const QString byName = MusicService::ofPlayer(service);
    setService(p, byName.isEmpty() ? m_musicOwners.value(owner) : byName);
    p.browser = isBrowser(service);
    p.activeStamp = ++m_clock;   // a player that just appeared counts as active
    m_players.insert(service, p);
    findOrigin(service);
    fetch(service);
    update();
}

// ---- whose player it is

bool NowPlaying::setService(Player &p, const QString &service)
{
    const bool music = !service.isEmpty() && service == MusicService::chosen();
    const bool changed = p.musicService != service || p.music != music;
    p.musicService = service;
    p.music = music;
    return changed;
}

void NowPlaying::serviceChanged()
{
    for (Player &p : m_players)
        setService(p, p.musicService);
    update();
}

QString NowPlaying::profileService(const QString &path) { return MusicService::ofProfile(QDir::cleanPath(path)); }

QString NowPlaying::remoteService(const QString &busName)
{
    if (!busName.startsWith(kMozilla))
        return {};
    // base64 with '+', '/' and '=' all written as '_'; the letters that matter here never encode to '+' or '/'
    QByteArray b = busName.section(u'.', 3).toLatin1();
    b.replace('_', '/');
    while (b.endsWith('/'))
        b.chop(1);
    return profileService(QString::fromUtf8(QByteArray::fromBase64(b)));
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
            if (args[i] == "--profile" || args[i] == "-profile")
                if (const QString service = profileService(QString::fromUtf8(args[i + 1])); !service.isEmpty())
                    return service;
        return QString();
    };
    Origin o;
    if (pid <= 1)
        return o;
    o.service = musicArgs(QString::number(pid));
    // "0::/user.slice/.../app-flatpak-app.zen_browser.zen-4173201039.scope": the proxy and the app are in one scope
    const QString cgroup = QString::fromUtf8(read(proc + u"/%1/cgroup"_s.arg(pid))).section(u"::"_s, 1).trimmed();
    QString scope = cgroup.section(u'/', -1);
    if (!scope.startsWith(u"app-flatpak-") || !scope.endsWith(u".scope"))
        return o;
    scope = scope.mid(12).chopped(6);
    o.flatpak = scope.left(scope.lastIndexOf(u'-')).replace(u"\\x2d"_s, u"-"_s);
    if (o.service.isEmpty()) {
        // the app is among the first of its sandbox; one with thousands of processes isn't read to the end
        const auto pids = read((proc == u"/proc" ? u"/sys/fs/cgroup"_s : proc) + cgroup + u"/cgroup.procs"_s).split('\n').mid(0, 64);
        for (const QByteArray &p : pids)
            if (!p.isEmpty() && o.service.isEmpty())
                o.service = musicArgs(QString::fromLatin1(p));
    }
    return o;
}

void NowPlaying::findOrigin(const QString &service)
{
    auto msg = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s,
                                              u"GetConnectionUnixProcessID"_s);
    msg << service;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, kCallMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w, owner = m_players.value(service).owner] {
        w->deleteLater();
        const QDBusPendingReply<uint> r = *w;
        const auto it = m_players.find(service);
        if (r.isError() || it == m_players.end() || it->owner != owner)   // the name may belong to another one by now
            return;
        const Origin o = originOf(r.value());
        it->flatpak = o.flatpak;
        if (it->musicService.isEmpty())
            setService(*it, o.service);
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
        return {{u"available"_s, false}, {u"service"_s, MusicService::chosen()}};
    const QVariantMap md = parseMetadata(it->metadata);
    return {{u"available"_s, true}, {u"service"_s, MusicService::chosen()}, {u"title"_s, md[u"title"_s]}, {u"artist"_s, md[u"artist"_s]}, {u"album"_s, md[u"album"_s]},
            {u"playing"_s, it->status == u"Playing"}, {u"canPlayPause"_s, canPlayPause(*it)},
            {u"canNext"_s, it->canNext}, {u"canPrevious"_s, it->canPrevious},
            {u"artUrl"_s, it->art}, {u"length"_s, lengthOf(*it)}, {u"canSeek"_s, it->canSeek && lengthOf(*it) > 0}};
}

qreal NowPlaying::musicPosition() const
{
    const auto it = m_players.constFind(musicService());
    return it == m_players.cend() ? 0 : positionOf(*it);
}

// ---- properties

void NowPlaying::fetch(const QString &service)
{
    for (const QString &iface : {kRoot, kPlayer}) {
        auto msg = QDBusMessage::createMethodCall(service, kPath, kProps, u"GetAll"_s);
        msg << iface;
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, kCallMs), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, w, owner = m_players.value(service).owner] {
            w->deleteLater();
            QDBusPendingReply<QVariantMap> r = *w;
            if (!m_players.contains(service) || m_players[service].owner != owner)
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
        p.metadata = clean(unwrap(*it).toMap());
        if (!first && trackOf(p) != before)
            setPosition(p, 0);
        updateArt(p);
    }
    for (auto it = props.cbegin(); it != props.cend(); ++it) {
        const QVariant v = unwrap(it.value());
        const QString &k = it.key();
        if (k == u"Identity") p.identity = v.toString().left(300);
        else if (k == u"DesktopEntry") {
            // looked up among icons and windows, so only what an id can look like
            static const QRegularExpression id(u"^[A-Za-z0-9_][A-Za-z0-9_.-]{0,254}$"_s);
            const QString entry = v.toString();
            p.desktopEntry = id.match(entry).hasMatch() ? entry : QString();
        }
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
            const double rate = v.toDouble();
            p.rate = rate > 0 ? qMin(rate, 16.0) : 1;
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
        it->changes.insert(changed);
        it->refetch |= !invalidated.isEmpty();   // a player may only say that something changed
        gather();
        return;
    }
}

// The first change counts at once; what follows within kGatherMs is looked at together
void NowPlaying::gather()
{
    if (!m_gather.isActive())
        applyChanges();
}

void NowPlaying::applyChanges()
{
    bool any = false, moved = false;
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it->changes.isEmpty() && !it->refetch)
            continue;
        any = true;
        const QString track = trackOf(*it), status = it->status;
        it->hung = false;
        apply(*it, std::exchange(it->changes, {}), true);
        if (std::exchange(it->refetch, false))
            fetch(it.key());
        moved |= track != trackOf(*it) || status != it->status;
    }
    if (any)
        update();
    else if (m_moved)
        Q_EMIT positionChanged();
    if (any || m_moved)
        m_gather.start();
    m_moved = false;
    if (moved)
        fetchPosition(800);   // right now many players still answer with the old song's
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
    for (const QString &service : QSet<QString>{m_current, musicService()}) {   // the MiniPlayer shows Music's, whatever else plays
        if (service.isEmpty())
            continue;
        auto msg = QDBusMessage::createMethodCall(service, kPath, kProps, u"Get"_s);
        msg << kPlayer << u"Position"_s;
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
}

void NowPlaying::onSeeked(qlonglong position, const QDBusMessage &msg)
{
    for (Player &p : m_players)
        if (p.owner == msg.service()) {
            setPosition(p, position / 1e6);
            m_moved = true;
            gather();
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
    const auto music = m_players.constFind(musicService());
    const bool on = (playing() || (music != m_players.cend() && music->status == u"Playing")) && std::any_of(m_watchers.cbegin(), m_watchers.cend(), [](bool tick) { return tick; });
    if (on != m_tick.isActive())
        on ? m_tick.start() : m_tick.stop();
}

void NowPlaying::seek(qreal seconds) { seekIn(m_current, seconds); }

void NowPlaying::seekIn(const QString &service, qreal seconds)
{
    const auto it = m_players.find(service);
    if (it == m_players.end() || !it->canSeek || lengthOf(*it) <= 0)
        return;
    const qreal to = qBound(0.0, seconds, lengthOf(*it));
    const QString track = it->metadata.value(u"mpris:trackid"_s).toString();
    if (track.startsWith(u'/') && track != u"/org/mpris/MediaPlayer2/TrackList/NoTrack")
        call(service, u"SetPosition"_s, {QVariant::fromValue(QDBusObjectPath(track)), qlonglong(to * 1e6)});
    else
        call(service, u"Seek"_s, {qlonglong((to - positionOf(*it)) * 1e6)});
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
    return storeArt(p, f.read(kMax), key);
}

// Whoever shows the picture may decode it as it is, so what is dangerous or absurdly large stops here
bool NowPlaying::storeArt(Player &p, const QByteArray &data, const QString &key)
{
    constexpr qint64 kMaxPixels = 25'000'000, kMaxFolder = 32 * 1024 * 1024;   // the folder is in memory
    if (m_artDir.isEmpty() || data.isEmpty() || !QDir().mkpath(m_artDir))
        return false;
    QBuffer buffer(const_cast<QByteArray *>(&data));
    QImageReader reader(&buffer);
    static const QList<QByteArray> pictures{"png", "jpg", "jpeg", "webp", "gif", "bmp", "avif", "heif", "heic", "jxl", "tif", "tiff", "ico"};
    if (const QByteArray format = reader.format(); !format.isEmpty()) {   // not SVG: a small one can keep a thread busy forever
        if (!pictures.contains(format.toLower()))
            return false;
        const QSize size = reader.size();
        if (size.isValid() && qint64(size.width()) * size.height() > kMaxPixels)
            return false;
    }
    if (const QByteArray start = data.left(64).trimmed(); start.startsWith('<') || start.startsWith("\x1f\x8b"))   // SVG, also where nothing reads it
        return false;
    QFile::setPermissions(m_artDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString copy = m_artDir + u"/art-"_s + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex().left(20));
    if (!QFile::exists(copy)) {
        QSaveFile out(copy);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit())
            return false;
        // the newest few stay: another surface may still be loading the one before
        const QFileInfoList all = QDir(m_artDir).entryInfoList({u"art-*"_s}, QDir::Files, QDir::Time);
        qint64 sum = 0;
        for (qsizetype i = 0; i < all.size(); ++i)
            if ((sum += all[i].size(), i >= 8 || (i > 0 && sum > kMaxFolder))
                && all[i].filePath() != copy && std::none_of(m_players.cbegin(), m_players.cend(), [&](const Player &o) { return o.art.toLocalFile() == all[i].filePath(); }))
                QFile::remove(all[i].filePath());
    }
    p.artKey = key;
    p.art = QUrl::fromLocalFile(copy);
    return true;
}

void NowPlaying::updateArt(Player &p)
{
    const QUrl url = parseMetadata(p.metadata).value(u"artUrl"_s).toUrl();
    if (p.artReply && p.artReply->request().url() != url)
        p.artReply->abort();
    if (url.scheme() == u"https" || url.scheme() == u"http") {
        p.artTicks = -1;
        if (p.artKey != url.toString() && !p.artReply)
            fetchArt(p, url);
        return;
    }
    if (url.scheme() == u"data") {
        const QString key = QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex());
        const QByteArray text = url.path(QUrl::FullyEncoded).toLatin1();
        const qsizetype comma = text.indexOf(',');
        const QByteArray body = QByteArray::fromPercentEncoding(text.mid(comma + 1));
        if (key == p.artKey || (comma >= 0 && storeArt(p, text.left(comma).endsWith(";base64") ? QByteArray::fromBase64(body) : body, key))) {
            p.artTicks = -1;
            return;
        }
    }
    if ((url.isLocalFile() && loadArt(p, url.toLocalFile()))) {
        p.artTicks = -1;
        return;
    }
    // Zen names the new song first and its picture a moment later: the old one stays that long (artTick)
    p.artTicks = 0;
    m_artWait.start();
}

void NowPlaying::fetchArt(Player &p, const QUrl &url)
{
    constexpr qint64 kMaxArt = 8 * 1024 * 1024;
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    QNetworkReply *reply = m_net->get(request);
    p.artReply = reply;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) { if (got > kMaxArt) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, service = p.service] {
        reply->deleteLater();
        const auto it = m_players.find(service);
        if (it == m_players.end() || it->artReply != reply)
            return;
        it->artReply.clear();
        const QUrl url = reply->request().url();
        if (parseMetadata(it->metadata).value(u"artUrl"_s).toUrl() != url)   // aborted: the next song has come
            return;
        if (reply->error() != QNetworkReply::NoError || !storeArt(*it, reply->readAll(), url.toString())) {
            it->art.clear();
            it->artKey = url.toString();   // not again for this song
        }
        Q_EMIT changed();
    });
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

QVariantMap NowPlaying::clean(const QVariantMap &metadata)
{
    constexpr qsizetype kText = 2000, kAddress = 4 * 1024 * 1024;   // artwork may be a data: address
    QVariantMap md;
    for (const auto *key : {u"xesam:title", u"xesam:album", u"mpris:trackid", u"mpris:artUrl"})
        if (const QString k = QString::fromUtf16(key), v = unwrap(metadata.value(k)).toString(); !v.isEmpty())
            md[k] = k == u"mpris:artUrl" ? (v.size() > (v.startsWith(u"data:") ? kAddress : 8 * kText) ? QString() : v) : v.left(kText);
    if (const auto it = metadata.constFind(u"mpris:length"_s); it != metadata.cend())
        md[it.key()] = unwrap(*it).toLongLong();
    const QVariant artist = unwrap(metadata.value(u"xesam:artist"_s));
    if (artist.typeId() == QMetaType::QStringList) {
        QStringList names;
        for (const QString &name : artist.toStringList().mid(0, 20))
            names << name.left(300);
        md[u"xesam:artist"_s] = names;
    } else if (artist.isValid()) {
        md[u"xesam:artist"_s] = artist.toString().left(kText);
    }
    return md;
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
