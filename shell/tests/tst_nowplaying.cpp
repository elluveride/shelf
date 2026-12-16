// Now Playing over MPRIS against fake players (shell/tests/fake-mpris.py) on a PRIVATE bus: CTest runs this under
// dbus-run-session with SHELF_PRIVATE_BUS=1; without that marker the bus tests skip, so a stray manual run never
// registers fake players on a real session.
#include "nowplaying.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QElapsedTimer>
#include <QProcess>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestNowPlaying : public QObject
{
    Q_OBJECT

    QList<QProcess *> m_procs;

    QProcess *startPlayer(const QStringList &args)
    {
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::SeparateChannels);
        p->setStandardInputFile(QProcess::nullDevice());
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
};

QTEST_GUILESS_MAIN(TestNowPlaying)
#include "tst_nowplaying.moc"
