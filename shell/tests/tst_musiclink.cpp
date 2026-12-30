// The shell's end of the line to Music (backend/musiclink.h) against a socket of the test's own, and the banner for a new song
// (backend/songbanner.h) with a player of tests/fake-mpris.py on a private bus.
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "musiclink.h"
#include "musicservice.h"
#include "notifications.h"
#include "nowplaying.h"
#include "songbanner.h"

using namespace Qt::StringLiterals;

class TestMusicLink : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QLocalServer *m_server = nullptr;
    QLocalSocket *m_music = nullptr;
    QByteArray m_text;

    QString path() const { return m_dir.filePath(u"shelf-music.sock"_s); }
    void listen()
    {
        m_server = new QLocalServer(this);
        QLocalServer::removeServer(path());
        QVERIFY2(m_server->listen(path()), qPrintable(m_server->errorString()));
        connect(m_server, &QLocalServer::newConnection, this, [this] { m_music = m_server->nextPendingConnection(); });
    }
    void say(const QByteArray &line) { m_music->write(line + '\n'); m_music->flush(); }
    QList<QByteArray> asked()
    {
        QTest::qWait(60);
        QList<QByteArray> lines = m_music->readAll().split('\n');
        lines.removeAll(QByteArray());
        return lines;
    }

private Q_SLOTS:
    void cleanup() { delete m_server; m_server = nullptr; m_music = nullptr; }

    void parse()
    {
        const auto o = [](const char *json) { return QJsonDocument::fromJson(json).object(); };
        QCOMPARE(MusicLink::parseState({}), QVariantMap());
        const QVariantMap all = MusicLink::parseState(o("{\"signedIn\":true,\"page\":\"library\",\"shuffle\":false,\"repeat\":\"one\",\"liked\":true,\"lyrics\":false,\"upNext\":true,\"volume\":41.6,\"fullPlayer\":false}"));
        QCOMPARE(all.size(), 10);
        QCOMPARE(all.value(u"volume"_s), 42);
        QCOMPARE(all.value(u"repeat"_s), u"one"_s);
        // unknown and nonsense are missing, extra fields don't come along
        QCOMPARE(MusicLink::parseState(o("{\"signedIn\":null,\"page\":\"https://evil.example/\",\"shuffle\":\"yes\",\"repeat\":1,\"liked\":{},\"volume\":1e9,\"title\":\"x\"}")),
                 (QVariantMap{{u"ready"_s, true}}));
    }

    void connectsWhenMusicRuns()
    {
        MusicLink link({m_dir.filePath(u"nowhere"_s), path()}, nullptr);
        QSignalSpy changed(&link, &MusicLink::changed);
        listen();
        QTest::qWait(100);
        QVERIFY(!link.connected());
        link.setRunning(true);   // the first place has nothing, the second has it
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 3000);
        say("{\"state\":{\"shuffle\":true,\"repeat\":\"off\"}}");
        QTRY_COMPARE(link.state().value(u"shuffle"_s), true);
        say("{\"state\":null}");
        QTRY_COMPARE(link.state(), QVariantMap());
        say("{\"state\":{\"shuffle\":true}}");
        QTRY_VERIFY(!link.state().isEmpty());
        link.setMini(true);
        QVERIFY(link.mini());
        // Zen crashes: nothing is known any more; it is there again and so is the line
        delete m_server; m_server = nullptr; m_music = nullptr;
        QTRY_VERIFY(!link.connected());
        QCOMPARE(link.state(), QVariantMap());
        listen();
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 4000);
        link.setRunning(false);   // it quit
        QVERIFY(!link.connected() && !link.mini());
        link.setMini(true);
        QVERIFY(!link.mini());    // no MiniPlayer without Music
    }

    void messages()
    {
        MusicLink link({path()}, nullptr);
        listen();
        link.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 3000);
        QSignalSpy close(&link, &MusicLink::closeRequested), show(&link, &MusicLink::showRequested), mini(&link, &MusicLink::miniRequested), quit(&link, &MusicLink::quitRequested);
        for (const char *bad : {"", "null", "[]", "{", "\xff\xfe", "{\"do\":\"quit\"}", "{\"do\":[\"close\"]}", "{\"do\":{\"close\":1}}", "{\"state\":[1]}"})
            say(bad);
        say("{\"do\":\"close\"}");
        say("{\"do\":\"show\"}");
        say("{\"do\":\"mini\"}");
        QTRY_COMPARE(mini.count(), 1);
        QCOMPARE(close.count() + show.count() * 10 + quit.count() * 100, 11);
        link.page(u"search"_s);
        link.app(u"sign-in"_s);
        link.closed();
        QCOMPARE(asked(), (QList<QByteArray>{"{\"page\":\"search\"}", "{\"app\":\"sign-in\"}", "{\"did\":\"close\"}"}));
        m_music->write(QByteArray(100000, 'x'));   // a line without an end
        m_music->flush();
        QTRY_VERIFY(!link.connected());
        QTRY_VERIFY_WITH_TIMEOUT(link.connected(), 3000);
    }

    void anotherService()
    {
        const auto back = qScopeGuard([] { MusicService::chosen() = u"youtube"_s; });
        const QStringList tube = MusicLink::defaultPaths();
        QCOMPARE(tube.size(), 2);
        QVERIFY(tube[0].endsWith(u"/app/app.zen_browser.zen/shelf-music.sock") && tube[1].endsWith(u"/shelf-music.sock"));
        MusicService::chosen() = u"apple"_s;
        QVERIFY(MusicLink::defaultPaths()[0].endsWith(u"/shelf-music-apple.sock"));
        MusicService::chosen() = u"spotify"_s;
        QVERIFY(MusicLink::defaultPaths().isEmpty());

        MusicLink link({path()}, nullptr);
        listen();
        link.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 3000);
        say("{\"state\":{\"shuffle\":true}}");
        QTRY_VERIFY(!link.state().isEmpty());
        link.setMini(true);
        link.setPaths({});               // Spotify: the MiniPlayer works without the line, the page's state is gone
        QTRY_VERIFY(!link.connected() && link.state().isEmpty() && !link.mini());
        link.setMini(true);
        QVERIFY(link.mini());
        QTest::qWait(700);
        QVERIFY(!link.connected());
        m_music = nullptr;
        link.setPaths({path()});
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 3000);
    }

    void aCoveredWindowIsToldOnceAndAgainToANewOne()
    {
        MusicLink link({path()}, nullptr);
        listen();
        link.setCovered(true);
        QVERIFY(!link.covered());   // Music doesn't run
        link.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 3000);
        link.setCovered(true);
        link.setCovered(true);
        link.setCovered(false);
        link.setCovered(true);
        QCOMPARE(asked(), (QList<QByteArray>{"{\"app\":\"covered\"}", "{\"app\":\"seen\"}", "{\"app\":\"covered\"}"}));
        delete m_server; m_server = nullptr; m_music = nullptr;
        QTRY_VERIFY(!link.connected());
        listen();
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 4000);   // Zen's companion was restarted: it knows nothing
        QCOMPARE(asked(), (QList<QByteArray>{"{\"app\":\"covered\"}"}));
        link.setRunning(false);
        QVERIFY(!link.covered());
    }

    void repeatIsPressedUntilItIsThere()
    {
        MusicLink link({path()}, nullptr);
        listen();
        link.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(link.connected() && m_music, 3000);
        link.setRepeat(u"one"_s);
        QVERIFY(asked().isEmpty());   // it isn't known what the button would do
        say("{\"state\":{\"repeat\":\"off\",\"shuffle\":false,\"volume\":10}}");
        QTRY_VERIFY(!link.state().isEmpty());
        link.setRepeat(u"off"_s);
        link.setShuffle(false);
        QVERIFY(asked().isEmpty());
        link.setRepeat(u"one"_s);
        QCOMPARE(asked(), QList<QByteArray>{"{\"page\":\"repeat\"}"});
        say("{\"state\":{\"repeat\":\"off\",\"shuffle\":false,\"volume\":20}}");   // something else changed
        QVERIFY(asked().isEmpty());
        say("{\"state\":{\"repeat\":\"all\",\"shuffle\":false,\"volume\":20}}");
        QCOMPARE(asked(), QList<QByteArray>{"{\"page\":\"repeat\"}"});
        say("{\"state\":{\"repeat\":\"one\",\"shuffle\":false,\"volume\":20}}");
        QVERIFY(asked().isEmpty());
        say("{\"state\":{\"repeat\":\"off\",\"shuffle\":false,\"volume\":20}}");   // he presses it himself later
        QVERIFY(asked().isEmpty());
        link.setShuffle(true);
        QCOMPARE(asked(), QList<QByteArray>{"{\"page\":\"shuffle\"}"});
    }

    void songBanner()
    {
        if (qEnvironmentVariable("SHELF_PRIVATE_BUS") != u"1")
            QSKIP("needs a private bus");
        const auto start = [this](QProcess &p, const QString &name, const QString &profile, const QStringList &more) {
            p.start(u"python3"_s, QStringList{QStringLiteral(SHELF_FAKE_MPRIS), u"--name"_s, name, u"--profile"_s, profile} + more);
            QVERIFY(p.waitForStarted());
        };
        QProcess music, web;
        NowPlaying player(QDBusConnection::sessionBus(), nullptr);
        NotificationsModel notes(false, nullptr);
        bool wanted = true;
        SongBanner banner(&player, &notes, [&] { return wanted; });
        banner.setArtWait(300);
        QSignalSpy open(&banner, &SongBanner::openRequested), sound(&notes, &NotificationsModel::soundRequested);
        const auto text = [&](int role) { return notes.data(notes.index(0), role).toString(); };
        start(music, u"firefox.instance_1_2"_s, u"/x/shelf-music"_s, {u"--track"_s, u"One|Ann|LP"_s, u"--track"_s, u"Two <b>|Ann & Bob|LP"_s, u"--track"_s, u"Three|Ann|"_s});
        QTRY_COMPARE(player.music().value(u"title"_s), u"One"_s);
        QTest::qWait(500);
        QCOMPARE(notes.rowCount(), 0);          // it was on already
        music.write("track 1\n");
        QTRY_COMPARE(notes.rowCount(), 1);
        QCOMPARE(text(NotificationsModel::SummaryRole), u"Two <b>"_s);
        QCOMPARE(text(NotificationsModel::BodyRole), u"Ann &amp; Bob \u2014 LP"_s);
        QCOMPARE(text(NotificationsModel::AppNameRole), u"Music"_s);
        QCOMPARE(sound.count(), 0);
        music.write("status Paused\nstatus Playing\n");
        QTest::qWait(600);
        QCOMPARE(notes.rowCount(), 1);
        music.write("track 2\n");
        QTRY_COMPARE(text(NotificationsModel::SummaryRole), u"Three"_s);
        QCOMPARE(notes.rowCount(), 1);          // one at a time
        QCOMPARE(text(NotificationsModel::BodyRole), u"Ann"_s);
        notes.invoke(notes.data(notes.index(0), NotificationsModel::IdRole).toUInt(), u"default"_s);
        QCOMPARE(open.count(), 1);
        QCOMPARE(notes.rowCount(), 0);
        wanted = false;                         // Music is in front, or it is switched off
        music.write("track 0\n");
        QTest::qWait(600);
        QCOMPARE(notes.rowCount(), 0);
        wanted = true;
        QTest::qWait(400);
        QCOMPARE(notes.rowCount(), 0);          // nor later
        music.write("prop CanGoNext false\ntrack 1\n");   // an advert
        QTest::qWait(600);
        QCOMPARE(notes.rowCount(), 0);
        start(web, u"firefox.instance_1_9"_s, u"/x/browser"_s, {u"--track"_s, u"Video|Channel|"_s, u"--track"_s, u"Another|Channel|"_s});
        QTRY_COMPARE(player.playerCount(), 2);
        web.write("track 1\n");
        QTest::qWait(600);
        QCOMPARE(notes.rowCount(), 0);          // never for another player
        for (QProcess *p : {&music, &web}) {
            p->kill();
            p->waitForFinished();
        }
    }
};

QTEST_GUILESS_MAIN(TestMusicLink)
#include "tst_musiclink.moc"
