#pragma once
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <functional>

class NotificationsModel;
class NowPlaying;

// Music's "When song changes" (Settings > Notifications > Music; ShellSettings::songBanners, off by default): a silent banner
// with title, artist, album and artwork. Only for the Music app, never for another player, and only when `wanted` says so
// (switched on, Music not in front, screen not locked). The song that is on when the shell or Music starts is no change, and
// neither is a pause. YouTube's adverts can't be skipped with Next: nothing is shown for them (nor for a queue's last song).
class SongBanner : public QObject
{
    Q_OBJECT
public:
    SongBanner(NowPlaying *player, NotificationsModel *notes, std::function<bool()> wanted, QObject *parent = nullptr);
    void setArtWait(int ms) { m_wait.setInterval(ms); }   // tests

Q_SIGNALS:
    void openRequested();   // the banner was clicked

private:
    void look();
    void show();

    NowPlaying *m_player;
    NotificationsModel *m_notes;
    std::function<bool()> m_wanted;
    QString m_song;       // title and artist, "" = none seen yet
    QUrl m_oldArt;        // the song before's: Zen names the new song first and its picture a moment later
    QTimer m_wait;
    uint m_id = 0;
};
