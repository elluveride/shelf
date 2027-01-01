// Menu bar extras and Dock badges against fake apps (fake-statusitem.py) on a private bus.
#include "launcherentries.h"
#include "statusitems.h"

#include <QBuffer>
#include <QImage>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QProcess>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestStatusItems : public QObject
{
    Q_OBJECT
    static bool privateBus() { return qEnvironmentVariableIntValue("SHELF_PRIVATE_BUS") == 1; }
    static bool start(QProcess &p, const QStringList &args)
    {
        p.start(u"python3"_s, QStringList{QStringLiteral(SHELF_FAKE_ITEM)} + args);
        return p.waitForStarted() && QTest::qWaitFor([&p, seen = QByteArray()]() mutable {
            seen += p.peek(4096);
            return seen.contains("READY");
        }, 8000);
    }

private Q_SLOTS:
    void addresses()
    {
        using P = QPair<QString, QString>;
        QCOMPARE(StatusItems::splitAddress(u":1.5"_s), (P{u":1.5"_s, u"/StatusNotifierItem"_s}));
        QCOMPARE(StatusItems::splitAddress(u":1.5/org/ayatana/x"_s), (P{u":1.5"_s, u"/org/ayatana/x"_s}));
        QVERIFY(!StatusItems::keyFor(u":1.5"_s, u"/a/b"_s).contains(u'/'));
    }

    void templates()
    {
        QImage flat(8, 8, QImage::Format_ARGB32);
        flat.fill(qRgba(20, 20, 20, 255));
        flat.setPixel(0, 0, 0);
        const QImage t = StatusItems::templated(flat, QColor(255, 255, 255));
        QCOMPARE(t.pixel(4, 4), qRgba(255, 255, 255, 255));   // black art turns into the bar's ink
        QCOMPARE(qAlpha(t.pixel(0, 0)), 0);
        QImage art(8, 8, QImage::Format_ARGB32);
        art.fill(qRgb(88, 101, 242));
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 4; ++x)
                art.setPixel(x, y, qRgb(255, 255, 255));
        const QImage g = StatusItems::templated(art, QColor(255, 255, 255));
        QCOMPARE(qRed(g.pixel(6, 2)), qBlue(g.pixel(6, 2)));   // grey, and the two parts still differ
        QVERIFY(qRed(g.pixel(1, 2)) - qRed(g.pixel(6, 2)) > 60);
    }

    void itemsFromTheWatcher()
    {
        if (!privateBus())
            QSKIP("needs dbus-run-session");
        QProcess app;
        QVERIFY(start(app, {u"--watcher"_s, u"--item"_s, u"Chat:colour"_s, u"--item"_s, u"Sync"_s}));
        StatusItems s(nullptr);
        QTRY_COMPARE(s.items().size(), 2);
        const QVariantMap chat = s.items().first().toMap();
        const QString key = chat.value(u"key"_s).toString();
        QCOMPARE(chat.value(u"title"_s).toString(), u"Chat"_s);
        QVERIFY(chat.value(u"hasMenu"_s).toBool());
        QCOMPARE(s.iconFor(key).size(), QSize(32, 32));
        // network byte order: the disc's side is blue, not red
        QVERIFY(qBlue(s.iconFor(key).pixel(4, 16)) > qRed(s.iconFor(key).pixel(4, 16)));

        const QVariantList menu = s.openMenu(key);
        QCOMPARE(menu.size(), 3);
        QCOMPARE(menu.first().toMap().value(u"text"_s).toString(), u"Open Chat"_s);
        s.activateMenu(1);
        s.activate(key, 1, 2);
        QByteArray log;
        QTRY_VERIFY((log += app.readAll(), log.contains("CALL Chat menu 1 clicked") && log.contains("CALL Chat Activate")));
        QVERIFY(log.contains("CALL watcher RegisterStatusNotifierHost"));

        // hidden while passive, marked while it wants attention
        const auto status = [&](const QString &v) {
            const auto names = QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/"_s, u"org.freedesktop.DBus"_s, u"GetNameOwner"_s)
                                                                  << u"org.kde.StatusNotifierWatcher"_s).arguments();
            QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(names.value(0).toString(), u"/item0"_s, u"org.kde.StatusNotifierItem"_s, u"SetStatus"_s) << v);
        };
        status(u"Passive"_s);
        QTRY_COMPARE(s.items().size(), 1);
        status(u"NeedsAttention"_s);
        QTRY_VERIFY(s.items().first().toMap().value(u"attention"_s).toBool());

        app.kill();   // a crash takes its items with it
        QTRY_VERIFY(s.items().isEmpty());
    }

    // a menu that comes on the bus after the click, goes away and comes back; and no line in the log about any of it
    void lateAndVanishingMenu()
    {
        if (!privateBus())
            QSKIP("needs dbus-run-session");
        QProcess app;
        QVERIFY(start(app, {u"--watcher"_s, u"--item"_s, u"Chat:late"_s}));
        StatusItems s(nullptr);
        QTRY_COMPARE(s.items().size(), 1);
        const QString key = s.items().first().toMap().value(u"key"_s).toString();
        const QString owner = QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/"_s, u"org.freedesktop.DBus"_s, u"GetNameOwner"_s)
                                                                 << u"org.kde.StatusNotifierWatcher"_s).arguments().value(0).toString();
        const auto tell = [&](const QString &what) {
            QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(owner, u"/item0"_s, u"org.kde.StatusNotifierItem"_s, u"SetStatus"_s) << what);
        };
        static int warnings;
        warnings = 0;
        const auto before = qInstallMessageHandler([](QtMsgType t, const QMessageLogContext &, const QString &) { warnings += t != QtDebugMsg; });
        QSignalSpy arrived(&s, &StatusItems::menuArrived);
        const QVariantList none = s.openMenu(key);
        for (int i = 0; i < 20; ++i) { tell(u"burst"_s); QTest::qWait(20); }
        QTest::qWait(2500);                                    // past the quick retries
        const int early = arrived.size();
        tell(u"menu-on"_s);
        const bool came = arrived.size() > early || arrived.wait(4000);
        const qsizetype rows = s.menuItems(0).size();
        tell(u"menu-off"_s);
        const bool stale = !s.openMenu(key).isEmpty();
        QTest::qWait(300);
        tell(u"menu-on"_s);
        const bool back = QTest::qWaitFor([&] { return s.openMenu(key).size() == 3; }, 4000);
        app.kill();
        app.waitForFinished();
        QTest::qWait(1500);
        qInstallMessageHandler(before);
        QVERIFY(none.isEmpty());
        QCOMPARE(early, 0);
        QVERIFY(came);
        QCOMPARE(rows, 3);
        QVERIFY(!stale);
        QVERIFY(back);
        QCOMPARE(warnings, 0);
    }

    void aBrokenPictureIsLeftOut()
    {
        if (!privateBus())
            QSKIP("needs dbus-run-session");
        QProcess app;
        QVERIFY(start(app, {u"--watcher"_s, u"--item"_s, u"Odd:broken"_s, u"--item"_s, u"Sync"_s}));
        StatusItems s(nullptr);
        QTRY_COMPARE(s.items().size(), 2);
        QVERIFY(!s.items().first().toMap().value(u"hasIcon"_s).toBool());
        QVERIFY(s.items().last().toMap().value(u"hasIcon"_s).toBool());
    }

    void badgeState()
    {
        QCOMPARE(LauncherEntries::idFromUri(u"application://org.mozilla.firefox.desktop"_s), u"org.mozilla.firefox"_s);
        LauncherEntries e(nullptr);
        QStringList shown;
        connect(&e, &LauncherEntries::badgeShown, this, [&](const QString &id) { shown << id; });
        e.apply(u":1.7"_s, u"application://b.desktop"_s, {{u"progress"_s, 0.4}, {u"progress-visible"_s, true}});   // no badge
        e.apply(u":1.7"_s, u"application://a.desktop"_s, {{u"count"_s, 3}, {u"count-visible"_s, true}});
        e.apply(u":1.7"_s, u"application://a.desktop"_s, {{u"count"_s, 4}});
        QCOMPARE(shown, QStringList{u"a"_s});   // told once, not at every count
        e.apply(u":1.7"_s, u"application://a.desktop"_s, {{u"count"_s, 3}});
        QCOMPARE(e.badge(u"a"_s), u"3"_s);
        QCOMPARE(e.progress(u"a"_s), -1.0);
        const int rev = e.revision();
        e.apply(u":1.7"_s, u"application://a.desktop"_s, {{u"count"_s, 3}});
        QCOMPARE(e.revision(), rev);   // nothing changed
        e.apply(u":1.7"_s, u"application://a.desktop"_s, {{u"progress"_s, 0.4}, {u"progress-visible"_s, true}, {u"count"_s, 250}});
        QCOMPARE(e.badge(u"a"_s), u"99+"_s);
        QCOMPARE(e.progress(u"a"_s), 0.4);
        e.forget(u":1.7"_s);
        QVERIFY(e.badge(u"a"_s).isEmpty());
    }

    // Activity Monitor's Monitors and Dock Icon in its tile's menu
    void menuOfTheApp()
    {
        LauncherEntries e(nullptr);
        const auto send = [&e](const QString &json) { e.apply(u":1.9"_s, u"application://a.desktop"_s, {{u"shelf-menu"_s, json}}); };
        QVERIFY(e.menu(u"a"_s).isEmpty());
        send(uR"([{"text":"Icon","children":[{"text":"CPU","id":"1.0","checked":true,"action":"shutdown"},{"separator":true},{"text":"No id"}]},{"text":"Alone"},7])"_s);
        const QVariantList items = e.menu(u"a"_s);
        QCOMPARE(items.size(), 1);
        const QVariantList children = items[0].toMap()[u"children"_s].toList();
        QCOMPARE(children.size(), 2);
        QCOMPARE(children[0].toMap()[u"action"_s].toString(), u"dock-menu:a:1.0"_s);   // never an action of its own choice
        QVERIFY(children[0].toMap()[u"checked"_s].toBool() && children[1].toMap()[u"separator"_s].toBool());
        for (const QString &bad : {u"nonsense"_s, u"{}"_s, QString(u"[\""_s + QString(17000, u'x') + u"\"]"_s)}) {
            send(bad);
            QVERIFY(e.menu(u"a"_s).isEmpty());
        }
    }

    // Activity Monitor > View > Dock Icon
    void pictureInsteadOfTheIcon()
    {
        const auto png = [](int w, int h) {
            QImage i(w, h, QImage::Format_ARGB32);
            i.fill(Qt::red);
            QByteArray out;
            QBuffer b(&out);
            i.save(&b, "PNG");
            return out;
        };
        LauncherEntries e(nullptr);
        const auto send = [&e](const QByteArray &p) { e.apply(u":1.8"_s, u"application://a.desktop"_s, {{u"shelf-picture"_s, p}}); };
        QVERIFY(e.picture(u"a"_s).isEmpty());
        const QByteArray good = png(64, 64);
        send(good);
        QCOMPARE(e.picture(u"a"_s), u"data:image/png;base64,"_s + QString::fromLatin1(good.toBase64()));
        QVERIFY(e.picture(u"b"_s).isEmpty());
        const QByteArrayList wrong{png(64, 32), png(1025, 1025), "GIF89a, or something else entirely", good.left(20), QByteArray(good + QByteArray(512 * 1024, 'x'))};
        for (const QByteArray &bad : wrong) {
            send(bad);
            QVERIFY(e.picture(u"a"_s).isEmpty());
        }
        send(good);
        send({});   // Show Application Icon
        QVERIFY(e.picture(u"a"_s).isEmpty());
        send(good);
        e.forget(u":1.8"_s);   // the app quit
        QVERIFY(e.picture(u"a"_s).isEmpty());
    }

    void badgeFromTheBus()
    {
        if (!privateBus())
            QSKIP("needs dbus-run-session");
        LauncherEntries e(nullptr);
        QProcess app;
        QVERIFY(start(app, {u"--badge"_s, u"org.mozilla.firefox:2:0.5"_s}));
        QTRY_COMPARE(e.badge(u"org.mozilla.firefox"_s), u"2"_s);
        app.kill();
        QTRY_VERIFY(e.badge(u"org.mozilla.firefox"_s).isEmpty());
    }
};

QTEST_MAIN(TestStatusItems)
#include "tst_statusitems.moc"
