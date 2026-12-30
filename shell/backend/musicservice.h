#pragma once
#include <QString>
#include <QStringList>

// Which music service is Shelf's Music app (ShellSettings::musicService, docs/music.md "Choosing the service"). To the shell there is
// one app, org.shelf.music, whatever plays behind it: this file is the only place that knows the services' own names.
//   youtube, apple   web players in a Zen window with a profile of their own, started by `shelf-music`
//   spotify          Spotify's own app: Flathub's, or one that is installed already
//   none             no Music at all
// A player belongs to a service by its name on the bus or its profile, a window by its app id. Both can be claimed by any program;
// that gets it Music's name and place in the menus, nothing more.
namespace MusicService
{
using namespace Qt::StringLiterals;

inline const QString kApp = u"org.shelf.music"_s;
inline const QStringList kAll{u"youtube"_s, u"spotify"_s, u"apple"_s, u"none"_s};

// what this process goes by; the shell sets it from its settings before anything shows, and again when they change
inline QString &chosen()
{
    static QString service = u"youtube"_s;
    return service;
}

inline QString title(const QString &service)
{
    return service == u"spotify" ? u"Spotify"_s : service == u"apple" ? u"Apple Music"_s : service == u"youtube" ? u"YouTube Music"_s : QString();
}

// Spotify's desktop files, the one to start first: Flathub's, Arch's launcher, the AUR's
inline const QStringList kSpotifyApps{u"com.spotify.Client"_s, u"spotify-launcher"_s, u"spotify"_s};

inline bool isSpotifyWindow(const QString &appId)
{
    // Wayland: "spotify", which KWin gives a Flatpak only below its own id; X11: "Spotify"
    return kSpotifyApps.contains(appId, Qt::CaseInsensitive) || appId.startsWith(u"com.spotify.Client.", Qt::CaseInsensitive);
}

// the service a window belongs to, "" = none. A Flatpak's window ids are below its own: app.zen_browser.zen.org.shelf.music
inline QString ofWindow(const QString &appId)
{
    const auto is = [&appId](QStringView id) {
        return appId.compare(id, Qt::CaseInsensitive) == 0 || (appId.endsWith(id, Qt::CaseInsensitive) && appId.at(appId.size() - id.size() - 1) == u'.');
    };
    return is(u"org.shelf.music") ? u"youtube"_s : is(u"org.shelf.applemusic") ? u"apple"_s : isSpotifyWindow(appId) ? u"spotify"_s : QString();
}
inline bool isMusicWindow(const QString &appId) { return !appId.isEmpty() && ofWindow(appId) == chosen(); }

// ... and a profile folder: ~/.var/app/app.zen_browser.zen/shelf-music, else ~/.local/share/shelf/music; Apple Music's end in -apple
inline QString ofProfile(const QString &path)
{
    return path.endsWith(u"/shelf-music") || path.endsWith(u"/shelf/music") ? u"youtube"_s
        : path.endsWith(u"/shelf-music-apple") || path.endsWith(u"/shelf/music-apple") ? u"apple"_s : QString();
}

// ... and a player on the bus, by its name alone
inline QString ofPlayer(const QString &busName)
{
    return busName == u"org.mpris.MediaPlayer2.spotify" || busName.startsWith(u"org.mpris.MediaPlayer2.spotify.instance") ? u"spotify"_s : QString();
}
} // namespace MusicService
