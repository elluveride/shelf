// Now Playing over MPRIS against fake players (shell/tests/fake-mpris.py) on a PRIVATE bus: CTest runs this under
// dbus-run-session with SHELF_PRIVATE_BUS=1; without that marker the bus tests skip, so a stray manual run never
// registers fake players on a real session.
#include "musicservice.h"
#include "nowplaying.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <cmath>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

class TestNowPlaying : public QObject
{
    Q_OBJECT

    QList<QProcess *> m_procs;
    QTemporaryDir m_run;

    static void tell(QProcess *p, const QByteArray &line)
    {
        p->write(line + '\n');
        p->waitForBytesWritten(1000);
    }
    QProcess *music(const QStringList &more = {})   // Zen with the Music app's profile
    {
        return startPlayer(QStringList{u"--name"_s, u"firefox.instance_1_12"_s, u"--identity"_s, u"Mozilla zen"_s, u"--desktop"_s, u"zen"_s,
                                       u"--zen-trackid"_s, u"--profile"_s, u"/home/x/.var/app/app.zen_browser.zen/shelf-music"_s} + more);
    }
    QProcess *browser(const QStringList &more = {})
    {
        return startPlayer(QStringList{u"--name"_s, u"firefox.instance_1_15"_s, u"--identity"_s, u"Mozilla zen"_s, u"--desktop"_s, u"zen"_s,
                                       u"--zen-trackid"_s, u"--profile"_s, u"/home/x/.var/app/app.zen_browser.zen/.zen/ab12.Default"_s} + more);
    }
    static void write(const QString &file, const QByteArray &data)
    {
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }
    static QByteArray read(const QUrl &url)
    {
        QFile f(url.toLocalFile());
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

    QProcess *startPlayer(const QStringList &args)
    {
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::SeparateChannels);
        p->start(u"python3"_s, QStringList{QStringLiteral(SHELF_FAKE_MPRIS)} + args);
        m_procs << p;
        if (!p->waitForStarted(5000))
            return nullptr;
        // READY once the bus name is owned
        QElapsedTimer t;
        t.start();
        QByteArray out;
        while (t.elapsed() < 8000 && !out.contains("READY")) {
            p->waitForReadyRead(200);
            out += p->readAllStandardOutput();
        }
        return out.contains("READY") ? p : nullptr;
    }
    static bool waitFor(const std::function<bool()> &cond, int ms = 5000)
    {
        QElapsedTimer t;
        t.start();
        while (!cond() && t.elapsed() < ms)
            QTest::qWait(30);
        return cond();
    }
    static QByteArray drain(QProcess *p, const QByteArray &want)
    {
        QByteArray out;
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 4000 && !out.contains(want)) {
            p->waitForReadyRead(100);
            out += p->readAllStandardOutput();
        }
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        if (qgetenv("SHELF_PRIVATE_BUS") != "1")
            QSKIP("needs a private bus (CTest runs this under dbus-run-session)");
        if (QProcess::execute(u"python3"_s, {u"-c"_s, u"from gi.repository import Gio"_s}) != 0)
            QSKIP("python3-gobject (gi) not installed: no fake MPRIS player");
        QVERIFY(QDBusConnection::sessionBus().isConnected());
        qputenv("XDG_RUNTIME_DIR", m_run.path().toUtf8());   // artwork copies: never beside the running shell's
    }
    void cleanup()
    {
        for (QProcess *p : std::as_const(m_procs)) {
            p->kill();
            p->waitForFinished(2000);
            delete p;
        }
        m_procs.clear();
    }

    void metadataParsing()
    {
        const QVariantMap md{{u"xesam:title"_s, u"Song"_s},
                             {u"xesam:artist"_s, QStringList{u"A"_s, u"B"_s}},
                             {u"mpris:artUrl"_s, u"/tmp/art.png"_s}};
        const QVariantMap r = NowPlaying::parseMetadata(md);
        QCOMPARE(r.value(u"title"_s).toString(), u"Song"_s);
        QCOMPARE(r.value(u"artist"_s).toString(), u"A, B"_s);
        QCOMPARE(r.value(u"artUrl"_s).toUrl(), QUrl(u"file:///tmp/art.png"_s));
    }

    void pickPrefersPlayingThenRecent()
    {
        QHash<QString, NowPlaying::Player> ps;
        ps[u"a"_s].status = u"Paused"_s;  ps[u"a"_s].activeStamp = 5;
        ps[u"b"_s].status = u"Playing"_s; ps[u"b"_s].activeStamp = 1;
        ps[u"c"_s].status = u"Playing"_s; ps[u"c"_s].activeStamp = 3;
        QCOMPARE(NowPlaying::pick(ps), u"c"_s);
        ps[u"c"_s].status = u"Paused"_s;
        QCOMPARE(NowPlaying::pick(ps), u"b"_s);
        ps[u"b"_s].status = u"Stopped"_s;
        QCOMPARE(NowPlaying::pick(ps), u"a"_s);   // nothing plays: the most recently active
        QCOMPARE(NowPlaying::pick({}), QString());
    }

    void followsPlayersOnTheBus()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QVERIFY(!np.available());

        QProcess *one = startPlayer({u"--name"_s, u"one"_s, u"--identity"_s, u"Player One"_s, u"--status"_s, u"Playing"_s,
                                     u"--track"_s, u"First|Ann|LP"_s, u"--track"_s, u"Second|Bob|LP"_s});
        QVERIFY(one);
        QVERIFY(waitFor([&] { return np.title() == u"First"; }));
        QCOMPARE(np.player(), u"org.mpris.MediaPlayer2.one"_s);
        QCOMPARE(np.identity(), u"Player One"_s);
        QCOMPARE(np.artist(), u"Ann"_s);
        QVERIFY(np.playing());
        QVERIFY(np.canNext());

        // transport goes to the player; its PropertiesChanged comes back
        np.next();
        QVERIFY(drain(one, "CALL Next").contains("CALL Next"));
        QVERIFY(waitFor([&] { return np.title() == u"Second"; }));
        np.playPause();
        QVERIFY(waitFor([&] { return !np.playing(); }));

        // a second player appears (paused): nothing plays, so the newest activity wins and it is shown
        QProcess *two = startPlayer({u"--name"_s, u"two"_s, u"--identity"_s, u"Player Two"_s, u"--status"_s, u"Paused"_s,
                                     u"--track"_s, u"Other|Cy|EP"_s});
        QVERIFY(two);
        QVERIFY(waitFor([&] { return np.playerCount() == 2 && np.title() == u"Other"; }));
        QCOMPARE(np.player(), u"org.mpris.MediaPlayer2.two"_s);
        // the transport controls the shown player
        np.playPause();
        QVERIFY(drain(two, "CALL PlayPause").contains("CALL PlayPause"));
        QVERIFY(waitFor([&] { return np.playing() && np.player() == u"org.mpris.MediaPlayer2.two"_s; }));

        // the user starts player one elsewhere: the most recently started playing player wins
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(u"org.mpris.MediaPlayer2.one"_s,
            u"/org/mpris/MediaPlayer2"_s, u"org.mpris.MediaPlayer2.Player"_s, u"Play"_s));
        QVERIFY(waitFor([&] { return np.player() == u"org.mpris.MediaPlayer2.one"_s; }));
        QCOMPARE(np.title(), u"Second"_s);
        // one pauses while two still plays: a playing player beats a paused one
        np.playPause();
        QVERIFY(waitFor([&] { return np.player() == u"org.mpris.MediaPlayer2.two"_s && np.playing(); }));

        // player two quits: back to player one
        two->kill();
        two->waitForFinished(2000);
        QVERIFY(waitFor([&] { return np.player() == u"org.mpris.MediaPlayer2.one"_s; }));
        QCOMPARE(np.playerCount(), 1);
        one->kill();
        one->waitForFinished(2000);
        QVERIFY(waitFor([&] { return !np.available(); }));
    }

    // ---- Music and the ordinary browser

    void musicIsKnownByItsProfile()
    {
        // as seen on the bus with Zen 1.28 in Flatpak
        QCOMPARE(NowPlaying::remoteService(u"org.mozilla.zen.L2hvbWUvZWx1Ly52YXIvYXBwL2FwcC56ZW5fYnJvd3Nlci56ZW4vc2hlbGYtbXVzaWM_"_s), u"youtube"_s);
        QVERIFY(NowPlaying::remoteService(u"org.mozilla.zen.L2hvbWUvZWx1Ly52YXIvYXBwL2FwcC56ZW5fYnJvd3Nlci56ZW4vc2hlbGYtbXVzaWMtc2hlbGx0ZXN0LWJyb3dzZXI_"_s).isEmpty());
        QVERIFY(NowPlaying::remoteService(u"org.mozilla.zen"_s).isEmpty());
        QVERIFY(NowPlaying::remoteService(u"org.mpris.MediaPlayer2.x"_s).isEmpty());
        QCOMPARE(NowPlaying::profileService(u"/a/shelf-music/"_s), u"youtube"_s);
        QCOMPARE(NowPlaying::profileService(u"/home/x/.local/share/shelf/music"_s), u"youtube"_s);
        QVERIFY(NowPlaying::profileService(u"/a/not-shelf-music"_s).isEmpty());
        QCOMPARE(NowPlaying::profileService(u"/home/x/.var/app/app.zen_browser.zen/shelf-music-apple"_s), u"apple"_s);
        QCOMPARE(NowPlaying::profileService(u"/home/x/.local/share/shelf/music-apple"_s), u"apple"_s);
    }

    void musicIsKnownByItsSandbox()
    {
        QTemporaryDir proc;
        const QString scope = u"/user.slice/app.slice/app-flatpak-app.zen_browser.zen-4173201039.scope"_s;
        const auto process = [&](const QString &pid, const QByteArray &cmdline, const QString &cgroup) {
            QDir().mkpath(proc.path() + u'/' + pid);
            write(proc.path() + u'/' + pid + u"/cmdline"_s, cmdline);
            write(proc.path() + u'/' + pid + u"/cgroup"_s, u"0::%1\n"_s.arg(cgroup).toUtf8());
        };
        process(u"50"_s, QByteArray("xdg-dbus-proxy\0--args=74\0", 27), scope);
        process(u"51"_s, QByteArray("/app/zen/zen\0--profile\0/h/shelf-music\0--no-remote\0", 53), scope);
        process(u"60"_s, QByteArray("spotify\0", 8), u"/user.slice/session.slice/x.service"_s);
        QDir().mkpath(proc.path() + scope);
        write(proc.path() + scope + u"/cgroup.procs"_s, "50\n51\n");
        QCOMPARE(NowPlaying::originOf(50, proc.path()).flatpak, u"app.zen_browser.zen"_s);
        QCOMPARE(NowPlaying::originOf(50, proc.path()).service, u"youtube"_s);
        write(proc.path() + scope + u"/cgroup.procs"_s, "50\n");
        QVERIFY(NowPlaying::originOf(50, proc.path()).service.isEmpty());
        QVERIFY(NowPlaying::originOf(60, proc.path()).flatpak.isEmpty());
        QVERIFY(NowPlaying::originOf(999, proc.path()).service.isEmpty());
    }

    // The service that was chosen decides which player is Music, also while they run
    void oneMusic()
    {
        const auto choose = [](NowPlaying &np, const QString &service) { MusicService::chosen() = service; np.serviceChanged(); };
        const auto back = qScopeGuard([] { MusicService::chosen() = u"youtube"_s; });
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *zen = music({u"--status"_s, u"Paused"_s, u"--track"_s, u"Tube|Ann|LP"_s});
        QProcess *apple = startPlayer({u"--name"_s, u"firefox.instance_1_18"_s, u"--identity"_s, u"Mozilla zen"_s, u"--profile"_s,
                                       u"/home/x/.var/app/app.zen_browser.zen/shelf-music-apple"_s, u"--status"_s, u"Paused"_s, u"--track"_s, u"Core|Cy|LP"_s});
        QProcess *spotify = startPlayer({u"--name"_s, u"spotify"_s, u"--identity"_s, u"Spotify"_s, u"--desktop"_s, u"spotify"_s, u"--track"_s, u"Spot|Bob|LP"_s});
        QVERIFY(zen && apple && spotify);
        QTRY_COMPARE(np.playerCount(), 3);
        // YouTube Music: Spotify is a player like any other
        QTRY_COMPARE(np.music()[u"title"_s].toString(), u"Tube"_s);
        QTRY_COMPARE(np.title(), u"Spot"_s);
        QCOMPARE(np.identity(), u"Spotify"_s);
        QCOMPARE(np.appId(), u"spotify"_s);
        QVERIFY(!np.isMusic());

        choose(np, u"spotify"_s);
        QVERIFY(np.isMusic());
        QCOMPARE(np.identity(), u"Music"_s);
        QCOMPARE(np.appId(), u"org.shelf.music"_s);
        QCOMPARE(np.music()[u"title"_s].toString(), u"Spot"_s);
        QCOMPARE(np.music()[u"service"_s].toString(), u"spotify"_s);
        spotify->readAllStandardOutput();
        np.musicCommand(u"next"_s);
        QByteArray said;
        QTRY_VERIFY((said += spotify->readAllStandardOutput()).contains("CALL Next"));
        QVERIFY(!zen->readAllStandardOutput().contains("CALL") && !apple->readAllStandardOutput().contains("CALL"));

        choose(np, u"apple"_s);
        QCOMPARE(np.music()[u"title"_s].toString(), u"Core"_s);
        QCOMPARE(np.identity(), u"Spotify"_s);      // it plays, so it is shown, as itself
        choose(np, u"none"_s);
        QVERIFY(!np.music()[u"available"_s].toBool());
        QVERIFY(!np.isMusic() && np.available());   // the media keys go on working
        choose(np, u"youtube"_s);
        QCOMPARE(np.music()[u"title"_s].toString(), u"Tube"_s);
        // the name is Spotify's, not its beginning
        QVERIFY(MusicService::ofPlayer(u"org.mpris.MediaPlayer2.spotifyd"_s).isEmpty());
        QCOMPARE(MusicService::ofPlayer(u"org.mpris.MediaPlayer2.spotify.instance42"_s), u"spotify"_s);
    }

    void musicBesideTheBrowser()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *web = browser({u"--status"_s, u"Playing"_s, u"--track"_s, u"Video|Channel|"_s});
        QVERIFY(web);
        QVERIFY(waitFor([&] { return np.title() == u"Video"; }));
        QCOMPARE(np.identity(), u"Zen"_s);
        QVERIFY(!np.isMusic());
        QVERIFY(!np.music()[u"available"_s].toBool());

        // Music has a song ready, the video goes on
        QProcess *app = music({u"--status"_s, u"Paused"_s, u"--track"_s, u"Song|Ann|LP"_s, u"--track"_s, u"Song 2|Ann|LP"_s});
        QVERIFY(app);
        QVERIFY(waitFor([&] { return np.music()[u"title"_s].toString() == u"Song"; }));
        QCOMPARE(np.title(), u"Video"_s);

        // started in Music: that is what he chose last
        np.musicCommand(u"playpause"_s);
        QVERIFY(waitFor([&] { return np.isMusic() && np.playing(); }));
        QCOMPARE(np.identity(), u"Music"_s);
        QCOMPARE(np.appId(), u"org.shelf.music"_s);

        // the video is started again: it wins, and Music's next song doesn't take the place back
        tell(web, "status Paused");
        QTest::qWait(200);
        tell(web, "status Playing");
        QVERIFY(waitFor([&] { return np.title() == u"Video"; }));
        tell(app, "track 1");
        QVERIFY(waitFor([&] { return np.music()[u"title"_s].toString() == u"Song 2"; }));
        QCOMPARE(np.title(), u"Video"_s);
        tell(app, "status Paused");
        QTest::qWait(100);
        tell(app, "track 0");
        QTest::qWait(100);
        tell(app, "status Playing");   // a short pause between two songs
        QTest::qWait(300);
        QCOMPARE(np.title(), u"Video"_s);

        // Music's own controls stay Music's
        np.musicCommand(u"next"_s);
        QVERIFY(drain(app, "CALL Next").contains("CALL Next"));
        QVERIFY(!drain(web, "CALL").contains("CALL Next"));

        tell(web, "status Paused");
        QVERIFY(waitFor([&] { return np.isMusic(); }));
    }

    void pausedTabGivesWayToMusic()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        np.setTimes(700);
        QVERIFY(music({u"--status"_s, u"Paused"_s, u"--track"_s, u"Song|Ann|LP"_s}));
        QVERIFY(waitFor([&] { return np.title() == u"Song"; }));
        QProcess *web = browser({u"--status"_s, u"Paused"_s, u"--track"_s, u"Video|Channel|"_s});
        QVERIFY(waitFor([&] { return np.playerCount() == 2; }));
        QTest::qWait(300);
        QVERIFY(np.isMusic());   // a paused tab never pushes Music away
        tell(web, "status Playing");
        QVERIFY(waitFor([&] { return np.title() == u"Video"; }));
        np.playPause();          // paused from the widget: it stays there to be resumed, for a while
        QVERIFY(waitFor([&] { return !np.playing(); }));
        QCOMPARE(np.title(), u"Video"_s);
        QVERIFY(waitFor([&] { return np.isMusic(); }, 2000));
    }

    void openAsksForTheRightApp()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QSignalSpy asked(&np, &NowPlaying::openRequested);
        np.open();
        QCOMPARE(asked.takeFirst()[0].toStringList(), QStringList{u"org.shelf.music"_s});
        QProcess *web = browser();
        QVERIFY(waitFor([&] { return np.desktopEntry() == u"zen"; }));
        np.open();
        QVERIFY(asked.takeFirst()[0].toStringList().contains(u"zen"_s));
        QVERIFY(music());
        QVERIFY(waitFor([&] { return np.isMusic(); }));
        np.open();
        QCOMPARE(asked.takeFirst()[0].toStringList()[0], u"org.shelf.music"_s);
        QVERIFY(web);
    }

    // ---- artwork

    void artworkIsCopiedAndFollowsTheTrack()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + u"/2_0.png"_s;   // every sandbox writes this name
        write(file, "first picture");
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s, u"--track"_s, u"B|x|"_s, u"--track"_s, u"C|x|"_s, u"--track"_s, u"D|x|"_s,
                               u"--art"_s, file, u"--art"_s, file, u"--art"_s, u""_s, u"--art"_s, dir.path() + u"/late.png"_s});
        QVERIFY(app);
        QVERIFY(waitFor([&] { return read(np.artUrl()) == "first picture"; }));
        const QUrl first = np.artUrl();
        QVERIFY(first.toLocalFile().startsWith(m_run.path()));
        // the same name, another picture: a new address, or QML's image cache would keep the old one
        QTest::qWait(20);
        write(file, "second picture");
        tell(app, "track 1");
        QVERIFY(waitFor([&] { return read(np.artUrl()) == "second picture"; }));
        QVERIFY(np.artUrl() != first);
        // deleted by another sandbox: the copy stays
        QFile::remove(file);
        QTest::qWait(300);
        QCOMPARE(read(np.artUrl()), QByteArray("second picture"));
        // no picture: gone after a moment
        tell(app, "track 2");
        QVERIFY(waitFor([&] { return np.title() == u"C"; }));
        QVERIFY(waitFor([&] { return np.artUrl().isEmpty(); }, 2000));
        // the picture comes after the song
        tell(app, "track 3");
        QVERIFY(waitFor([&] { return np.title() == u"D"; }));
        write(dir.path() + u"/late.png"_s, "late");
        QVERIFY(waitFor([&] { return read(np.artUrl()) == "late"; }, 3000));
        QVERIFY(QDir(m_run.path() + u"/shelf-nowplaying"_s).entryList(QDir::Files).size() <= 9);
    }

    // ---- position

    void positionOnlyWhileWatched()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s, u"--track"_s, u"B|x|"_s});
        QVERIFY(app);
        QVERIFY(waitFor([&] { return np.playing() && np.length() == 200; }));
        QSignalSpy ticks(&np, &NowPlaying::positionChanged);
        QTest::qWait(1500);
        QCOMPARE(ticks.size(), 0);   // nobody looks: nothing wakes up
        QObject panel;
        np.watchPosition(&panel, true);
        QVERIFY(waitFor([&] { return ticks.size() >= 2; }));
        QVERIFY(np.position() > 1);
        np.seek(100);
        QVERIFY(drain(app, "CALL SetPosition").contains("CALL SetPosition /org/mpris/MediaPlayer2/firefox 100000000"));
        QVERIFY(qAbs(np.position() - 100) < 1.5);
        np.seek(9999);               // never past the end
        QVERIFY(drain(app, "CALL SetPosition").contains(" 200000000"));
        np.next();                   // Zen gives every song the same track id
        QVERIFY(waitFor([&] { return np.title() == u"B"; }));
        QVERIFY(np.position() < 2);
        np.playPause();
        QVERIFY(waitFor([&] { return !np.playing(); }));
        QTest::qWait(1000);          // the check 0.8 s after the change
        const qreal at = np.position();
        ticks.clear();
        QTest::qWait(1500);
        QCOMPARE(ticks.size(), 0);
        QCOMPARE(np.position(), at);
        np.watchPosition(&panel, false);
        np.playPause();
        QVERIFY(waitFor([&] { return np.playing(); }));
        QTest::qWait(200);
        ticks.clear();
        QTest::qWait(1300);
        QCOMPARE(ticks.size(), 0);
    }

    void liveStream()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--live"_s, u"--track"_s, u"Radio|Live|"_s});
        QVERIFY(waitFor([&] { return np.title() == u"Radio"; }));
        QCOMPARE(np.length(), 0);
        QVERIFY(!np.canSeek());
        np.seek(10);
        QVERIFY(!drain(app, "CALL").contains("CALL"));
    }

    // ---- what players say and do

    void advertisementsDimTheControls()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music();
        QVERIFY(waitFor([&] { return np.canNext(); }));
        tell(app, "prop CanGoNext false");
        QVERIFY(waitFor([&] { return !np.canNext() && !np.music()[u"canNext"_s].toBool(); }));
        tell(app, "prop CanPause false");
        QVERIFY(waitFor([&] { return !np.canPlayPause(); }));
        tell(app, "prop CanGoNext true");
        QVERIFY(waitFor([&] { return np.canNext(); }));
    }

    void titles()
    {
        QCOMPARE(NowPlaying::oneLine(u"I <3 U <b>&amp;</b>"_s), u"I <3 U <b>&amp;</b>"_s);   // text, not markup
        QCOMPARE(NowPlaying::oneLine(u" a\n\tb\u0007 c "_s), u"a b c"_s);
        QCOMPARE(NowPlaying::oneLine(u"\u202eabc\u2066d"_s), u"abcd"_s);
        QCOMPARE(NowPlaying::oneLine(u"\u05e9\u05d9\u05e8"_s), u"\u05e9\u05d9\u05e8"_s);
        QCOMPARE(NowPlaying::oneLine(QString(5000, u'x')).size(), 300);
        QVERIFY(QString(NowPlaying::oneLine(u"\U0001F600"_s.repeated(400))).isValidUtf16());
    }

    void hangsAndDies()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *other = startPlayer({u"--name"_s, u"other"_s, u"--status"_s, u"Paused"_s, u"--track"_s, u"Other|o|"_s});
        QVERIFY(waitFor([&] { return np.title() == u"Other"; }));
        QProcess *app = music({u"--track"_s, u"Song|a|"_s});
        QVERIFY(waitFor([&] { return np.isMusic() && np.playing(); }));
        ::kill(pid_t(app->processId()), SIGSTOP);
        np.playPause();
        QVERIFY(np.isMusic());                 // asked, nothing blocks
        QVERIFY(waitFor([&] { return np.title() == u"Other"; }, 4000));   // no answer: the next one
        ::kill(pid_t(app->processId()), SIGCONT);
        tell(app, "status Playing");
        QVERIFY(waitFor([&] { return np.isMusic(); }, 8000));
        app->kill();
        QVERIFY(waitFor([&] { return np.title() == u"Other"; }));
        QVERIFY(!np.music()[u"available"_s].toBool());
        QVERIFY(other);
    }

    void floodOfChanges()   // a broken player: the shell must not redraw for each of thousands
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s});
        QVERIFY(waitFor([&] { return np.title() == u"A"; }));
        QObject panel;
        np.watchPosition(&panel, true);
        QTest::qWait(300);
        QSignalSpy changed(&np, &NowPlaying::changed), moved(&np, &NowPlaying::positionChanged);
        tell(app, "flood 5000");
        QVERIFY(waitFor([&] { return np.title() == u"Flood 5000"; }, 20000));
        qInfo("%lld changed, %lld positionChanged", qlonglong(changed.size()), qlonglong(moved.size()));
        QVERIFY(changed.size() < 200);
        QVERIFY(moved.size() < 400);
    }

    void hugeMetadata()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s});
        QVERIFY(waitFor([&] { return np.title() == u"A"; }));
        tell(app, "big 8000000");
        QVERIFY(waitFor([&] { return np.title().size() == 300; }, 60000));   // 8 MB through D-Bus and Python: over 10 s beside three builds
        QVERIFY(np.artist().size() <= 300);
        QVariantMap md{{u"xesam:title"_s, QString(5'000'000, u'x')}, {u"xesam:lyrics"_s, QString(5'000'000, u'x')}, {u"mpris:trackid"_s, u"/a"_s},
                       {u"xesam:artist"_s, QStringList(100'000, u"y"_s)}, {u"mpris:length"_s, qlonglong(5)}};
        md = NowPlaying::clean(md);   // what is kept
        QVERIFY(!md.contains(u"xesam:lyrics"_s));
        QVERIFY(md[u"xesam:title"_s].toString().size() < 5000 && md[u"xesam:artist"_s].toStringList().size() < 100);
        QCOMPARE(md[u"mpris:length"_s].toLongLong(), 5);
        QCOMPARE(md[u"mpris:trackid"_s].toString(), u"/a"_s);
    }

    void oddValues()
    {
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = startPlayer({u"--name"_s, u"odd"_s, u"--desktop"_s, u"/home/x/evil name"_s, u"--live"_s});
        QVERIFY(waitFor([&] { return np.playing(); }));
        QCOMPARE(np.desktopEntry(), QString());   // it is used to look up icons and windows
        for (const char *rate : {"rate inf", "rate 1e300", "rate nan", "rate -5"}) {
            tell(app, rate);
            QTest::qWait(200);
            QVERIFY2(std::isfinite(np.position()) && np.position() < 1000, rate);
        }
    }

    void hostileArtwork()
    {
        QTemporaryDir dir;
        const QString good = dir.path() + u"/good.png"_s, svg = dir.path() + u"/evil"_s, big = dir.path() + u"/big.png"_s, pipe = dir.path() + u"/pipe"_s;
        QImage image(64, 64, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(good));
        write(svg, "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'><rect width='10' height='10'/></svg>");
        QImage huge(20000, 20000, QImage::Format_Mono);
        huge.fill(0);
        QVERIFY(huge.save(big));
        QCOMPARE(::mkfifo(QFile::encodeName(pipe).constData(), 0600), 0);
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s, u"--art"_s, good});
        QVERIFY(app);
        QVERIFY(waitFor([&] { return !np.artUrl().isEmpty(); }));
        QVERIFY(!QImageReader(np.artUrl().toLocalFile()).read().isNull());
        for (const QString &file : {svg, big, pipe, u"/dev/zero"_s, dir.path(), u"file://otherhost/etc/passwd"_s, u"javascript:alert(1)"_s, u"image://icons/x"_s}) {
            tell(app, "art 0 " + good.toUtf8());
            QVERIFY(waitFor([&] { return !np.artUrl().isEmpty(); }));
            QElapsedTimer t;
            t.start();
            tell(app, "art 0 " + file.toUtf8());
            QVERIFY2(waitFor([&] { return np.artUrl().isEmpty(); }, 3000), qPrintable(file));
            QVERIFY2(t.elapsed() < 3000, qPrintable(file));
        }
    }

    // Spotify gives a web address. The shell fetches it once, with limits, and never hands QML an address from outside.
    void remoteArtwork()
    {
        QByteArray png;
        QBuffer buffer(&png);
        QImage image(64, 64, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(&buffer, "PNG"));
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        int asked = 0;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *s = server.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [&, s] {
                const QByteArray request = s->readAll();
                ++asked;
                if (request.startsWith("GET /endless")) {
                    s->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\n\r\n");
                    auto *more = new QTimer(s);
                    connect(more, &QTimer::timeout, s, [s] { if (s->bytesToWrite() < 4'000'000) s->write(QByteArray(1'000'000, 'x')); });
                    more->start(5);
                    return;
                }
                s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(png.size()) + "\r\nConnection: close\r\n\r\n" + png);
                s->disconnectFromHost();
            });
        });
        const QByteArray base = "http://127.0.0.1:" + QByteArray::number(server.serverPort());
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s, u"--art"_s, QString::fromLatin1(base + "/cover")});
        QVERIFY(app);
        QVERIFY(waitFor([&] { return np.artUrl().isLocalFile(); }));
        QCOMPARE(read(np.artUrl()), png);
        tell(app, "status Paused");
        tell(app, "track 0");
        QTest::qWait(300);
        QCOMPARE(asked, 1);
        tell(app, "art 0 " + base + "/endless");
        QVERIFY(waitFor([&] { return np.artUrl().isEmpty(); }, 10000));
        tell(app, "art 0 data:image/png;base64," + png.toBase64());
        QVERIFY(waitFor([&] { return read(np.artUrl()) == png; }));
    }

    void artworkDoesNotPileUp()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + u"/a.png"_s;
        write(file, "x");
        NowPlaying np(QDBusConnection::sessionBus(), nullptr);
        QProcess *app = music({u"--track"_s, u"A|x|"_s, u"--art"_s, file});
        QVERIFY(app);
        for (int i = 0; i < 6; ++i) {   // it lives in memory (tmpfs)
            const QByteArray data = QByteArray::number(i) + QByteArray(12'000'000, 'x');
            write(file, data);
            tell(app, "art 0 " + file.toUtf8());
            QVERIFY(waitFor([&] { return read(np.artUrl()) == data; }));
        }
        qint64 all = 0;
        for (const QFileInfo &f : QDir(m_run.path() + u"/shelf-nowplaying"_s).entryInfoList(QDir::Files))
            all += f.size();
        QVERIFY2(all < 40'000'000, qPrintable(QString::number(all)));
    }

    void stopIsLast()
    {
        QHash<QString, NowPlaying::Player> ps;
        ps[u"web"_s].status = u"Paused"_s;   ps[u"web"_s].browser = true; ps[u"web"_s].activeStamp = 9;
        ps[u"music"_s].status = u"Paused"_s; ps[u"music"_s].music = true; ps[u"music"_s].browser = true; ps[u"music"_s].activeStamp = 1;
        QCOMPARE(NowPlaying::pick(ps), u"music"_s);
        ps[u"web"_s].held = true;
        QCOMPARE(NowPlaying::pick(ps), u"web"_s);
        ps[u"web"_s].hung = true;
        QCOMPARE(NowPlaying::pick(ps), u"music"_s);
        ps[u"web"_s].hung = ps[u"web"_s].held = false;
        ps[u"music"_s].status = u"Stopped"_s;
        QCOMPARE(NowPlaying::pick(ps), u"web"_s);
    }
};

QTEST_GUILESS_MAIN(TestNowPlaying)
#include "tst_nowplaying.moc"
