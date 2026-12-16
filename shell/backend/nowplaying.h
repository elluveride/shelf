#pragma once
#include <QDBusConnection>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantMap>

// Now Playing (widget + Control Center module): MPRIS media players on the session bus
// (org.mpris.MediaPlayer2.* at /org/mpris/MediaPlayer2). Follows players appearing/leaving (NameOwnerChanged) and
// their PropertiesChanged; shows the most recently active one: a playing player beats a paused one, and among those
// the one whose state or track changed last wins. Transport calls go to that player.
class NowPlaying : public QObject
{
    Q_OBJECT
    // QML name "Media": "NowPlaying" is already Control Center's module (controlcenter/NowPlaying.qml)
    QML_NAMED_ELEMENT(Media)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)   // a player is on the bus
    Q_PROPERTY(QString player READ player NOTIFY changed)      // bus name of the shown player
    Q_PROPERTY(QString identity READ identity NOTIFY changed)  // "Spotify", "Firefox", ...
    Q_PROPERTY(QString desktopEntry READ desktopEntry NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(QUrl artUrl READ artUrl NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(bool canNext READ canNext NOTIFY changed)
    Q_PROPERTY(bool canPrevious READ canPrevious NOTIFY changed)
    Q_PROPERTY(int playerCount READ playerCount NOTIFY changed)

public:
    explicit NowPlaying(QObject *parent = nullptr);
    // tests: a specific bus (a private dbus-run-session bus)
    NowPlaying(const QDBusConnection &bus, QObject *parent);
    static NowPlaying *create(QQmlEngine *, QJSEngine *);

    struct Player {
        QString service;      // org.mpris.MediaPlayer2.<name>
        QString owner;        // unique name (signals come from it)
        QString identity, desktopEntry;
        QString status;       // Playing | Paused | Stopped
        QVariantMap metadata;
        bool canNext = false, canPrevious = false, canPlay = true, canPause = true;
        quint64 activeStamp = 0;
    };
    // MPRIS metadata -> {title, artist (joined), album, artUrl}
    static QVariantMap parseMetadata(const QVariantMap &metadata);
    // the player to show: playing ones first, then by last activity
    static QString pick(const QHash<QString, Player> &players);

    bool available() const { return !m_current.isEmpty(); }
    QString player() const { return m_current; }
    QString identity() const { return cur().identity; }
    QString desktopEntry() const { return cur().desktopEntry; }
    QString title() const;
    QString artist() const;
    QString album() const;
    QUrl artUrl() const;
    bool playing() const { return cur().status == u"Playing"; }
    bool canNext() const { return cur().canNext; }
    bool canPrevious() const { return cur().canPrevious; }
    int playerCount() const { return int(m_players.size()); }

    Q_INVOKABLE void playPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void raise();   // bring the player app forward
    Q_INVOKABLE void rescan();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                             const QDBusMessage &msg);

private:
    void init();
    void addPlayer(const QString &service, const QString &owner);
    void fetch(const QString &service);
    void apply(Player &p, const QVariantMap &props, bool fromSignal);
    void call(const QString &method);
    void update();
    const Player &cur() const;

    QDBusConnection m_bus;
    QHash<QString, Player> m_players;   // by service name
    QString m_current;
    quint64 m_clock = 0;
};
