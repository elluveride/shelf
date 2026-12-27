// The lock screen's feed file (backend/lockfeed.h) on a PRIVATE bus (CTest: dbus-run-session, SHELF_PRIVATE_BUS=1) with
// fake-mpris.py as the player.
#include "lockfeed.h"
#include "notifications.h"
#include "nowplaying.h"

#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestLockFeed : public QObject
{
    Q_OBJECT

    static QJsonObject written(const QString &dir)
    {
        return QJsonDocument::fromJson(QSettings(dir + u"/feed.ini"_s, QSettings::IniFormat).value(u"Lock/feed"_s).toString().toUtf8()).object();
    }
    static QByteArray all(const QString &dir)
    {
        QFile f(dir + u"/feed.ini"_s);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private Q_SLOTS:
    void manyChangesStillGetWritten()   // each change used to push the writing back a little further
    {
        QTemporaryDir tmp;
        const QString dir = tmp.path() + u"/lock"_s;
        LockFeed feed(nullptr, nullptr, {}, {}, dir);
        feed.setLocked(true);
        QVERIFY(QFile::remove(dir + u"/feed.ini"_s));
        for (int i = 0; i < 20; ++i) {
            feed.clockJumped();
            QTest::qWait(20);
        }
        QVERIFY(QFile::exists(dir + u"/feed.ini"_s));
    }

    void plainText()
    {
        QCOMPARE(LockFeed::plain(u"<b>Hi</b> <img src=\"http://x/y.png\"/>there<br/>5 &lt; 6 &amp;&amp; a"_s, 100), u"Hi there 5 < 6 && a"_s);
        QCOMPARE(LockFeed::plain(QString(500, u'x'), 10).size(), 10);
    }

    void onlyWhatArrivesWhileLocked()
    {
        QTemporaryDir tmp;
        const QString dir = tmp.path() + u"/shelf-lock"_s;
        NotificationsModel notes(false, nullptr);
        const auto prefs = [] { return QVariantMap{{u"show"_s, true}, {u"previews"_s, u"always"_s}}; };
        const auto icon = [](const QString &) { QImage i(300, 300, QImage::Format_ARGB32); i.fill(Qt::red); return i; };
        LockFeed feed(&notes, nullptr, prefs, icon, dir);
        notes.notify(u"Mail"_s, 0, u"mail"_s, u"Before"_s, u"b"_s, {}, {}, -1);
        QVERIFY(!QFile::exists(dir));   // nothing is written while the screen is unlocked
        feed.setLocked(true);
        QVERIFY(!(QFile::permissions(dir) & (QFile::ReadGroup | QFile::ReadOther | QFile::ExeOther)));
        QCOMPARE(written(dir)[u"notifications"_s].toArray().size(), 0);
        const uint id = notes.notify(u"Messages"_s, 0, u"msg"_s, u"Coach <b>B</b>"_s, u"6:15 &amp; spikes"_s, {}, {}, -1);
        QTRY_COMPARE(written(dir)[u"notifications"_s].toArray().size(), 1);
        const QJsonObject n = written(dir)[u"notifications"_s].toArray()[0].toObject();
        QCOMPARE(n[u"title"_s].toString(), u"Coach B"_s);
        QCOMPARE(n[u"body"_s].toString(), u"6:15 & spikes"_s);
        QCOMPARE(QImage(n[u"icon"_s].toString()).width(), 160);
        notes.dismiss(id);
        QTRY_COMPARE(written(dir)[u"notifications"_s].toArray().size(), 0);
        notes.setDoNotDisturb(true);
        notes.notify(u"Messages"_s, 0, {}, u"quiet"_s, {}, {}, {}, -1);
        QTest::qWait(150);
        QCOMPARE(written(dir)[u"notifications"_s].toArray().size(), 0);
        QFile guard(dir + u"/guard.ini"_s);
        QVERIFY(guard.open(QIODevice::WriteOnly));
        feed.setLocked(false);
        QVERIFY(QDir(dir).entryList(QDir::Files).isEmpty());
    }

    void screenSaverNoteOutlivesTheLock()   // written before the lock, read by the greeter after it
    {
        QTemporaryDir tmp;
        LockFeed feed(nullptr, nullptr, {}, {}, tmp.path());
        QSettings(tmp.path() + u"/saver.ini"_s, QSettings::IniFormat).setValue(u"Saver/start"_s, 1);
        feed.setLocked(true);
        QVERIFY(QFile::exists(tmp.path() + u"/saver.ini"_s));
        feed.setLocked(false);
        QVERIFY(!QFile::exists(tmp.path() + u"/saver.ini"_s));
    }

    void hiddenPreviewsNeverReachTheFile_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("when unlocked") << u"unlocked"_s;
        QTest::newRow("never") << u"never"_s;
    }
    void hiddenPreviewsNeverReachTheFile()
    {
        QFETCH(QString, mode);
        QTemporaryDir tmp;
        NotificationsModel notes(false, nullptr);
        QVariantMap prefs{{u"show"_s, true}, {u"previews"_s, mode}};
        LockFeed feed(&notes, nullptr, [&] { return prefs; }, {}, tmp.path());
        feed.setLocked(true);
        notes.notify(u"Messages"_s, 0, {}, u"SECRETTITLE"_s, u"SECRETBODY"_s, {}, {}, -1);
        QTRY_COMPARE(written(tmp.path())[u"notifications"_s].toArray().size(), 1);
        QCOMPARE(written(tmp.path())[u"notifications"_s].toArray()[0].toObject()[u"app"_s].toString(), u"Messages"_s);
        QVERIFY(!all(tmp.path()).contains("SECRET"));
        prefs[u"show"_s] = false;   // "when screen is locked" off
        notes.notify(u"Messages"_s, 0, {}, u"x"_s, {}, {}, {}, -1);
        QTRY_COMPARE(written(tmp.path())[u"notifications"_s].toArray().size(), 0);
    }

    void playerAndCommands()
    {
        if (!qEnvironmentVariableIsSet("SHELF_PRIVATE_BUS"))
            QSKIP("needs a private bus");
        QTemporaryDir tmp;
        qputenv("XDG_RUNTIME_DIR", tmp.path().toUtf8());   // NowPlaying's artwork copies
        const QString art = tmp.path() + u"/cover.png"_s;
        QImage cover(600, 600, QImage::Format_RGB32);
        cover.fill(Qt::blue);
        QVERIFY(cover.save(art));
        QProcess p;
        p.start(u"python3"_s, {QStringLiteral(SHELF_FAKE_MPRIS), u"--name"_s, u"lock"_s, u"--art"_s, art, u"--track"_s,
                               u"One|A|X"_s, u"--track"_s, u"Two <3|B|X"_s});
        QVERIFY(p.waitForStarted());
        NowPlaying player(QDBusConnection::sessionBus(), nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(player.available() && !player.title().isEmpty(), 8000);
        const QString dir = tmp.path() + u"/lock"_s;
        LockFeed feed(nullptr, &player, {}, {}, dir);
        feed.setLocked(true);
        const QJsonObject now = written(dir)[u"player"_s].toObject();
        QCOMPARE(now[u"title"_s].toString(), u"One"_s);
        QCOMPARE(QImage(now[u"art"_s].toString()).width(), 160);   // re-encoded, not the app's file
        QVERIFY(now[u"art"_s].toString().startsWith(dir));
        const bool playing = player.playing();
        const auto send = [&](const QString &c) {
            QSettings s(dir + u"/command.ini"_s, QSettings::IniFormat);
            s.setValue(u"Lock/command"_s, c);
            s.sync();
        };
        send(u"1:playpause"_s);
        QTRY_COMPARE(player.playing(), !playing);
        QTRY_COMPARE(written(dir)[u"player"_s].toObject()[u"playing"_s].toBool(), !playing);
        send(u"2:next"_s);
        QTRY_COMPARE(written(dir)[u"player"_s].toObject()[u"title"_s].toString(), u"Two <3"_s);
        const QJsonObject two = written(dir)[u"player"_s].toObject();
        QCOMPARE(two[u"length"_s].toDouble(), 200.0);
        QVERIFY(qAbs(QDateTime::currentMSecsSinceEpoch() - two[u"at"_s].toDouble()) < 10000);
        const QImage round(two[u"art"_s].toString());   // the greeter can't round it itself
        QCOMPARE(qAlpha(round.pixel(0, 0)), 0);
        QCOMPARE(QColor(round.pixel(80, 80)), QColor(Qt::blue));
        send(u"3:anything else"_s);   // ignored
        send(u"4:seek:nan"_s);
        QTest::qWait(100);
        send(u"5:seek:120.5"_s);
        QTRY_VERIFY(qAbs(player.position() - 120.5) < 2);
        QTRY_VERIFY(written(dir)[u"player"_s].toObject()[u"position"_s].toDouble() > 119);
        feed.setLocked(false);
        p.kill();
        p.waitForFinished();
    }
};

QTEST_GUILESS_MAIN(TestLockFeed)
#include "tst_lockfeed.moc"
