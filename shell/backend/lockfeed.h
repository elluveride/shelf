#pragma once
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

#include <functional>

class NotificationsModel;
class NowPlaying;
class UserSwitch;

// Now Playing and notifications for the lock screen (IDEA.md 5.9). The greeter is kscreenlocker's own process and must
// never depend on Shelf code to unlock, so nothing of Shelf's runs in it: the shell writes a small file under
// $XDG_RUNTIME_DIR/shelf-lock (0700, only while the screen is locked) that the lock screen's QML reads once a second,
// and picks up the transport buttons from a second file the greeter writes.
//   feed.ini     [Lock] feed = JSON {player: {title, artist, art, playing, next, previous, length, position, at, seek} | null,
//                                    (position in seconds at the time `at`, ms; the greeter counts on by itself)
//                                    notifications: [{app, title, body, icon, time}],
//                                    switchUser: a second person can log in, switchProblem: why it didn't work}
//   guard.ini    how often a greeter started during this lock (LockScreen.qml drops the feed after repeated crashes)
//   saver.ini    [Saver] start = when Start Screen Saver was chosen, ms (ShellState writes it just before it locks)
//   command.ini  [Lock] command = "<n>:playpause" | "<n>:next" | "<n>:previous" | "<n>:seek:<seconds>" | "<n>:switchuser"
// Hidden previews never reach the file, only the app's name does. Text is stripped of markup and pictures are
// re-encoded by the shell, so the greeter decodes nothing an app sent.
class LockFeed : public QObject
{
    Q_OBJECT
public:
    using IconFn = std::function<QImage(const QString &appIcon)>;
    using PrefsFn = std::function<QVariantMap()>;   // {show: bool, previews: "always" | "unlocked" | "never", dark: bool}
    LockFeed(NotificationsModel *notes, NowPlaying *player, PrefsFn prefs, IconFn icon, const QString &dir, QObject *parent = nullptr);
    ~LockFeed() override;
    static QString defaultDir();

    void setUserSwitch(UserSwitch *users);   // "Switch User" on the lock screen
    void watchScreenSaver();   // follow org.freedesktop.ScreenSaver on the session bus
    bool locked() const { return m_locked; }
    QJsonObject feed() const;
    void clockJumped() { if (m_locked) writeSoon(); }   // after sleep the greeter's count is off
    static QString plain(const QString &markup, int maxLength);

public Q_SLOTS:
    void setLocked(bool locked);

private:
    void write();
    void writeSoon();
    void readCommand();
    void updateArt();
    void saveArt(const QImage &img, const QUrl &source);
    void removeFiles(bool guardToo);
    QString savePicture(const QImage &img, const QString &name) const;

    NotificationsModel *m_notes;
    NowPlaying *m_player;
    QPointer<UserSwitch> m_users;
    PrefsFn m_prefs;
    IconFn m_icon;
    QString m_dir;
    bool m_locked = false;
    QSet<uint> m_arrived;   // ids that came in since the screen was locked
    QTimer m_write;
    mutable qreal m_position = 0;   // as last written
    mutable qint64 m_positionAt = 0;
    QFileSystemWatcher m_watch;
    QString m_lastCommand;
    QUrl m_artSource;
    QString m_artFile;
    static constexpr int kMaxNotifications = 6;
    static constexpr int kPicture = 160;   // px, @2x of what the lock screen shows
};
