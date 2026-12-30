#pragma once
#include <QDBusConnection>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// Now Playing (widget + Control Center module): MPRIS media players on the session bus
// (org.mpris.MediaPlayer2.* at /org/mpris/MediaPlayer2). Follows players appearing/leaving (NameOwnerChanged) and
// their PropertiesChanged and shows one of them; transport calls go to that player.
// Which one (pick): a playing player beats a paused one, and of two playing ones the one that was started last wins; the
// next song of a player is no new start, so Music never pushes away a video that is being watched. A player that was
// shown and gets paused stays for a while (kHoldMs), so that it can be resumed; after that a paused browser tab is behind
// every other player. One that doesn't answer is last.
// Which player is Music depends on the service that was chosen (musicservice.h): Spotify's is known by its name.
// A web player is Zen with a profile of its own (`shelf-music`), and Zen calls itself "Mozilla zen" either way. The same
// bus connection owns org.mozilla.zen.<base64 of the profile path>; without that name the sandbox's command line tells.
// Artwork is copied when it arrives (artUrl is the copy, named after its content): Zen writes <pid>_<n>.png, the pid is 2
// in every sandbox and all of them share one folder, so names repeat, and files are replaced and deleted. A web address
// (Spotify) is fetched here, once and with limits: QML and the lock screen only ever get a checked file of ours.
// Players are other people's programs: their signals are gathered for kGatherMs, what they say is cut to size.
// Position isn't announced over MPRIS: it is asked for when something changes and counted on from there, and only while
// somebody shows it (watchPosition).
class QNetworkAccessManager;
class QNetworkReply;

class NowPlaying : public QObject
{
    Q_OBJECT
    // QML name "Media": "NowPlaying" is already Control Center's module (controlcenter/NowPlaying.qml)
    QML_NAMED_ELEMENT(Media)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)   // a player is on the bus
    Q_PROPERTY(QString player READ player NOTIFY changed)      // bus name of the shown player
    Q_PROPERTY(QString identity READ identity NOTIFY changed)  // "Music", "Spotify", "Zen", ...
    Q_PROPERTY(QString desktopEntry READ desktopEntry NOTIFY changed)
    Q_PROPERTY(QString appId READ appId NOTIFY changed)        // org.shelf.music, the Flatpak's id or the desktop entry
    Q_PROPERTY(bool isMusic READ isMusic NOTIFY changed)
    // the Music app's own player, shown or not (its menus): {available, title, artist, album, playing, canPlayPause, canNext, canPrevious,
    // artUrl, length, canSeek, service}; the MiniPlayer shows it with musicPosition and musicSeek()
    Q_PROPERTY(QVariantMap music READ music NOTIFY changed)
    Q_PROPERTY(qreal musicPosition READ musicPosition NOTIFY positionChanged)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(QUrl artUrl READ artUrl NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(bool canNext READ canNext NOTIFY changed)
    Q_PROPERTY(bool canPrevious READ canPrevious NOTIFY changed)
    Q_PROPERTY(bool canPlayPause READ canPlayPause NOTIFY changed)
    Q_PROPERTY(bool canSeek READ canSeek NOTIFY changed)
    Q_PROPERTY(qreal length READ length NOTIFY changed)             // seconds, 0 = unknown or a live stream
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)  // seconds; ticks only while watched
    Q_PROPERTY(int playerCount READ playerCount NOTIFY changed)

public:
    explicit NowPlaying(QObject *parent);
    // tests: a specific bus (a private dbus-run-session bus)
    NowPlaying(const QDBusConnection &bus, QObject *parent);
    static NowPlaying *create(QQmlEngine *, QJSEngine *);

    static constexpr int kHoldMs = 5 * 60 * 1000;
    static constexpr int kSameRunMs = 5000;        // paused between two songs for less than this: still the same run
    static constexpr int kCallMs = 2000;
    static constexpr int kGatherMs = 100;
    struct Player {
        QString service;      // org.mpris.MediaPlayer2.<name>
        QString owner;        // unique name (signals come from it)
        QString identity, desktopEntry;
        QString flatpak;      // app id of its sandbox
        QString musicService; // the music service it belongs to (musicservice.h), "" = none
        bool music = false;   // the Music app: that service is the chosen one
        bool browser = false;
        bool held = false;    // was shown when it was paused
        bool hung = false;    // didn't answer
        int retries = 0;
        QString status;       // Playing | Paused | Stopped
        QVariantMap metadata;
        bool canNext = false, canPrevious = false, canPlay = true, canPause = true, canSeek = false;
        double rate = 1;
        quint64 activeStamp = 0;
        quint64 runStamp = 0;     // activeStamp before it was paused
        QString pausedTrack;      // what was on when it last stopped playing
        qint64 pausedAt = -1;
        double posBase = 0;       // seconds at posAt
        qint64 posAt = 0;
        QUrl art;                 // what is shown: a copy
        QString artKey;           // what it was copied from: path, time and size, or the web address
        QPointer<QNetworkReply> artReply;
        QVariantMap changes;      // said since the last look, see gather()
        bool refetch = false;
        int artTicks = -1;        // >= 0: waiting for artwork
    };
    struct Origin { QString flatpak, service; };   // service: of a Music profile
    // the process behind a bus connection (a Flatpak's is its xdg-dbus-proxy): app id and profile of its sandbox
    static Origin originOf(qint64 pid, const QString &proc = QStringLiteral("/proc"));
    static QString profileService(const QString &path);   // youtube, apple or ""
    static QString remoteService(const QString &busName);   // the same from org.mozilla.<app>.<base64 of the profile path>
    static bool isBrowser(const QString &service);
    static QString displayName(const Player &p);
    static QString oneLine(const QString &text, int max = 300);   // titles come from web pages
    // MPRIS metadata -> {title, artist (joined), album, artUrl}
    static QVariantMap parseMetadata(const QVariantMap &metadata);
    // what is kept of a player's metadata: the fields used here, cut to a sane length
    static QVariantMap clean(const QVariantMap &metadata);
    // the player to show, see above
    static QString pick(const QHash<QString, Player> &players);

    bool available() const { return !m_current.isEmpty(); }
    QString player() const { return m_current; }
    QString identity() const { return displayName(cur()); }
    QString desktopEntry() const { return cur().desktopEntry; }
    QString appId() const;
    bool isMusic() const { return cur().music; }
    QVariantMap music() const;
    qreal musicPosition() const;
    QString title() const;
    QString artist() const;
    QString album() const;
    QUrl artUrl() const;
    bool playing() const { return cur().status == u"Playing"; }
    bool canNext() const { return cur().canNext; }
    bool canPrevious() const { return cur().canPrevious; }
    bool canPlayPause() const { return canPlayPause(cur()); }
    bool canSeek() const { return cur().canSeek && length() > 0; }
    qreal length() const { return lengthOf(cur()); }
    qreal position() const { return positionOf(cur()); }
    int playerCount() const { return int(m_players.size()); }

    Q_INVOKABLE void playPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qreal seconds);
    Q_INVOKABLE void musicCommand(const QString &what);   // playpause | next | previous, to the Music app only
    Q_INVOKABLE void musicSeek(qreal seconds) { seekIn(musicService(), seconds); }
    // The artwork or title was clicked: Main.qml brings the app forward (a Wayland window can't raise itself), or opens
    // Music when nothing plays
    Q_INVOKABLE void open() { Q_EMIT openRequested(available() ? QStringList{cur().music ? kMusicApp : cur().flatpak, cur().desktopEntry} : QStringList{kMusicApp}); }
    Q_INVOKABLE void raise();   // ask the player itself (X11 players)
    Q_INVOKABLE void rescan();
    void serviceChanged();   // MusicService::chosen() is another one
    // who shows the position; `tick` = every second (else only when something changes). Ends with the object.
    Q_INVOKABLE void watchPosition(QObject *who, bool on, bool tick = true);
    void setTimes(int holdMs) { m_hold.setInterval(holdMs); }
    static inline const QString kMusicApp = QStringLiteral("org.shelf.music");

Q_SIGNALS:
    void changed();
    void positionChanged();
    void openRequested(const QStringList &appIds);

private Q_SLOTS:
    void onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                             const QDBusMessage &msg);
    void onSeeked(qlonglong position, const QDBusMessage &msg);

private:
    void init();
    void addPlayer(const QString &service, const QString &owner);
    void fetch(const QString &service);
    void apply(Player &p, const QVariantMap &props, bool fromSignal);
    void call(const QString &service, const QString &method, const QVariantList &args = {});
    void answered(const QString &service, bool ok);
    void recheckHung();
    void update();
    void findOrigin(const QString &service);
    static bool setService(Player &p, const QString &service);   // whether that changed anything
    void fetchPosition(int delayMs = 0);
    void seekIn(const QString &service, qreal seconds);
    void setPosition(Player &p, double seconds);
    double positionOf(const Player &p) const;
    static double lengthOf(const Player &p);
    static bool canPlayPause(const Player &p) { return p.status == u"Playing" ? p.canPause : p.canPlay; }
    static QString trackOf(const Player &p);
    void gather();
    void applyChanges();
    bool loadArt(Player &p, const QString &file);
    bool storeArt(Player &p, const QByteArray &data, const QString &key);
    void fetchArt(Player &p, const QUrl &url);
    void updateArt(Player &p);
    void artTick();
    void tickWhileWatched();
    QString musicService() const;
    const Player &cur() const;

    QDBusConnection m_bus;
    QHash<QString, Player> m_players;   // by service name
    QString m_current;
    quint64 m_clock = 0;
    QHash<QString, QString> m_musicOwners;   // connections that own a Music profile's remote name -> its service
    QElapsedTimer m_time;
    QTimer m_hold, m_hung, m_artWait, m_tick, m_posDelay, m_gather;
    bool m_moved = false;   // a Seeked since the last look
    QNetworkAccessManager *m_net = nullptr;
    QHash<QObject *, bool> m_watchers;
    int m_ticks = 0;
    QString m_artDir;
};
