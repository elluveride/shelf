// Notification server policy (Settings > Notifications per-app options) without a session bus.
#include "displaywake.h"
#include "notifications.h"
#include "settings.h"
#include "screenshare.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusServer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// image-data as programs send it, and with a type of their own
struct Picture { int w, h, stride; bool alpha; int bps, channels; QByteArray data; };
struct Odd { QString s; };
Q_DECLARE_METATYPE(Picture)
Q_DECLARE_METATYPE(Odd)
QDBusArgument &operator<<(QDBusArgument &a, const Picture &p)
{
    a.beginStructure();
    a << p.w << p.h << p.stride << p.alpha << p.bps << p.channels << p.data;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, Picture &) { return a; }
QDBusArgument &operator<<(QDBusArgument &a, const Odd &o)
{
    a.beginStructure();
    a << o.s;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, Odd &) { return a; }

class HintsReceiver : public QObject
{
    Q_OBJECT
public:
    QList<QVariantMap> got;
public Q_SLOTS:
    void hints(const QVariantMap &h) { got << h; }
};

class TestNotifications : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    // Settings > Notifications > when display is sleeping, against a display made of two counters
    void whenTheDisplaySleeps()
    {
        NotificationsModel m(false, nullptr);
        bool may = true;
        DisplayWake w([&] { return may; }, nullptr, 300);
        int lit = 0, dark = 0;
        connect(&m, &NotificationsModel::arrived, &w, &DisplayWake::arrived);
        connect(&w, &DisplayWake::light, this, [&] { ++lit; w.setAsleep(false); });
        connect(&w, &DisplayWake::dark, this, [&] { ++dark; w.setAsleep(true); });
        const auto tell = [&m](uint id = 0) { return m.notify(QStringLiteral("App"), id, {}, QStringLiteral("Hello"), {}, {}, {}, 0); };
        tell();
        QCOMPARE(lit, 0);                       // the display is on
        w.setAsleep(true);
        const uint id = tell();
        QCOMPARE(lit, 1);
        QTRY_COMPARE(dark, 1);                  // and off again by itself
        tell(id);
        QCOMPARE(lit, 1);                       // an update is no news
        m.setDoNotDisturb(true);
        tell();
        QCOMPARE(lit, 1);                       // quiet
        m.setDoNotDisturb(false);
        may = false;
        tell();
        QCOMPARE(lit, 1);                       // switched off in Settings
        may = true;
        tell();
        QCOMPARE(lit, 2);
        w.setUsed();                            // somebody came: theirs now
        QTest::qWait(450);
        QCOMPARE(dark, 1);
        w.setAsleep(true);
        tell();
        QTest::qWait(200);
        tell();                                 // a second one keeps it on for its own time
        QCOMPARE(lit, 3);
        QTest::qWait(200);
        QCOMPARE(dark, 1);
        QTRY_COMPARE(dark, 2);
        tell();
        w.setAsleep(true);                      // turned off by hand while lit
        QTest::qWait(450);
        QCOMPARE(dark, 2);
    }
    // the clock was hours off at login: what came a moment ago is still "now" once it is right
    void clockSetMeanwhile()
    {
        NotificationsModel m(false, nullptr);
        m.notify(QStringLiteral("App"), 0, {}, QStringLiteral("Hello"), {}, {}, {}, 0);
        const auto time = [&m] { return m.groups().first().toMap().value(QStringLiteral("items")).toList().first().toMap().value(QStringLiteral("time")).toDateTime(); };
        const QDateTime before = time();
        QVERIFY(before.isValid());
        for (const qint64 ms : {qint64(7 * 3600'000), qint64(-14 * 3600'000)}) {
            const QDateTime was = time();
            m.clockJumped(ms);
            QCOMPARE(was.msecsTo(time()), ms);
        }
    }
    // any program can send any picture: none of them may take the shell down
    void picturesFromTheBus()
    {
        qDBusRegisterMetaType<Picture>();
        qDBusRegisterMetaType<Odd>();
        QDBusServer server;
        HintsReceiver rx;
        std::optional<QDBusConnection> in;
        connect(&server, &QDBusServer::newConnection, this, [&](const QDBusConnection &c) {
            in = c;
            in->registerObject(QStringLiteral("/"), &rx, QDBusConnection::ExportAllSlots);
        });
        QDBusConnection out = QDBusConnection::connectToPeer(server.address(), QStringLiteral("pictures"));
        QTRY_VERIFY(in.has_value());
        const QByteArray px(4 * 4 * 4, char(200));
        const QVariantList pictures{QVariant::fromValue(Picture{4, 4, 16, true, 8, 4, px}),
                                    QVariant::fromValue(Odd{QStringLiteral("x")}),
                                    QVariant::fromValue(Picture{4, 4, -16, true, 8, 4, px}),            // negative stride
                                    QVariant::fromValue(Picture{8000, 8000, 0, true, 8, 4, px}),        // rows of nothing
                                    QVariant::fromValue(Picture{4, 4, 16, true, 8, 3, px})};
        for (const QVariant &p : pictures) {
            QDBusMessage m = QDBusMessage::createMethodCall(QString(), QStringLiteral("/"), QString(), QStringLiteral("hints"));
            m << QVariantMap{{QStringLiteral("image-data"), p}};
            QVERIFY(out.send(m));
        }
        QTRY_COMPARE(rx.got.size(), pictures.size());
        NotificationsModel n(false, nullptr);
        for (qsizetype i = 0; i < rx.got.size(); ++i) {
            n.notify(QStringLiteral("App"), 0, QString(), QStringLiteral("a"), QString(), {}, rx.got.at(i), -1);
            QCOMPARE(n.data(n.index(0), NotificationsModel::ImageRole).toUrl().isEmpty(), i != 0);
        }
        QDBusConnection::disconnectFromPeer(QStringLiteral("pictures"));
    }

    void defaultsWithoutPolicy()
    {
        NotificationsModel m(false, nullptr);
        QVERIFY(!m.serverActive());
        QSignalSpy sound(&m, &NotificationsModel::soundRequested);
        const uint id = m.notify(QStringLiteral("Kate"), 0, QString(), QStringLiteral("Saved"), QStringLiteral("body"), {}, {}, -1);
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.bannerCount(), 1);
        QCOMPARE(sound.count(), 1);
        QVERIFY(m.data(m.index(0), NotificationsModel::PreviewRole).toBool());
        m.hideBanner(id);
        QCOMPARE(m.rowCount(), 1);   // stays in Notification Center
        QCOMPARE(m.bannerCount(), 0);
    }

    // a click on one of Jarvis' alerts; the hint is anybody's to send
    void whatAClickOpensInJarvis()
    {
        NotificationsModel m(false, nullptr);
        QSignalSpy wanted(&m, &NotificationsModel::jarvisWanted), invoked(&m, &NotificationsModel::actionInvoked);
        const auto notify = [&m](const char *what, bool resident = false) {
            return m.notify(QStringLiteral("Jarvis"), 0, {}, QStringLiteral("Track"), {}, {}, {{QStringLiteral("x-shelf-jarvis"), QString::fromLatin1(what)}, {QStringLiteral("resident"), resident}}, 0);
        };
        for (const char *what : {"event:7", "event:7@2026-12-30", "event:7@1767000000", "app"}) {
            m.invoke(notify(what), QStringLiteral("default"));
            QCOMPARE(wanted.size(), 1);
            QCOMPARE(wanted.takeFirst().at(0).toString(), QString::fromLatin1(what));
            QCOMPARE(m.rowCount(), 0);
        }
        const uint kept = notify("event:7", true);
        QVERIFY(!m.trigger(kept, QStringLiteral("default")));      // Notification Center's way
        QCOMPARE(wanted.size(), 1);
        m.invoke(kept, QStringLiteral("snooze"));                  // a button is not the page
        m.dismiss(kept);
        QCOMPARE(wanted.size(), 1);
        wanted.clear();
        invoked.clear();
        for (const char *what : {"", "event:", "event:7@", "event:--ask", "event:7\n", "--grab /tmp/x", "event:7@2026-12-30 --ask", "application", "event:99999999999999999999"})
            m.invoke(notify(what), QStringLiteral("default"));
        QCOMPARE(wanted.size(), 0);
        QCOMPARE(invoked.size(), 9);
    }

    // what shelf-phone-link mirrors (docs/phone.md)
    void fromThePhone()
    {
        NotificationsModel m(false, nullptr);
        QStringList recorded;
        m.setPolicy([&recorded](const QString &key, const QString &name, const QString &icon) {
            recorded << key + u'|' + name + u'|' + icon;
            return QVariantMap();
        });
        QSignalSpy wanted(&m, &NotificationsModel::phoneWanted);
        const auto notify = [&m](const char *app, const char *pkg, const char *open = "messages", bool old = false) {
            return m.notify(QString::fromLatin1(app), 0, QStringLiteral("/run/x/icon.png"), QStringLiteral("t"), {}, {},
                            {{QStringLiteral("desktop-entry"), QStringLiteral("org.shelf.phone")}, {QStringLiteral("x-shelf-phone"), QString::fromLatin1(pkg)},
                             {QStringLiteral("x-shelf-phone-name"), QStringLiteral("Galaxy")}, {QStringLiteral("x-shelf-phone-open"), QString::fromLatin1(open)},
                             {QStringLiteral("x-shelf-center-only"), old}}, -1);
        };
        const uint a = notify("WhatsApp", "com.whatsapp");
        notify("WhatsApp", "com.whatsapp");
        notify("Bank", "com.bank");
        QCOMPARE(m.groups().size(), 2);   // a stack for each of its apps
        QCOMPARE(m.groups().at(0).toMap().value(QStringLiteral("appName")).toString(), QStringLiteral("Bank"));
        QCOMPARE(m.data(m.index(0), NotificationsModel::PhoneRole).toString(), QStringLiteral("Galaxy"));
        QCOMPARE(QSet<QString>(recorded.begin(), recorded.end()), QSet<QString>{QStringLiteral("org.shelf.phone|Phone|phone")});   // not which apps it has
        m.invoke(a, QStringLiteral("default"));
        QCOMPARE(wanted.takeFirst().at(0).toString(), QStringLiteral("messages"));
        m.clearAll();
        notify("WhatsApp", "com.whatsapp", "messages", true);
        QCOMPARE(m.bannerCount(), 0);
        QCOMPARE(m.rowCount(), 1);
        // a Focus that lets this computer's Calendar through: the phone's "Calendar" isn't that one, "Phone" is
        m.setDoNotDisturb(true);
        m.setFocusAllowed({QStringLiteral("calendar")});
        notify("Calendar", "com.evil");
        QCOMPARE(m.bannerCount(), 0);
        m.setFocusAllowed({QStringLiteral("org.shelf.phone")});
        notify("Calendar", "com.calendar");
        QCOMPARE(m.bannerCount(), 1);
        for (const char *what : {"", "page:file:///etc/passwd", "page:javascript:x", "page:https://", "page:https://a b", "messages\n", "--grab", "app"})
            m.invoke(notify("x", "y", what), QStringLiteral("default"));
        QCOMPARE(wanted.size(), 0);
        m.invoke(notify("x", "y", "page:https://example.com/a?b"), QStringLiteral("default"));
        QCOMPARE(wanted.size(), 1);
    }

    void perAppPolicyFromShellSettings()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        NotificationsModel m(false, nullptr);
        m.setPolicy([&s](const QString &key, const QString &name, const QString &icon) {
            s.noteNotificationApp(key, name, icon);
            return s.notificationPolicy(key);
        });
        QSignalSpy sound(&m, &NotificationsModel::soundRequested);
        QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("org.kde.dolphin")}};

        // first notification records the app (by desktop-entry) with default options
        m.notify(QStringLiteral("Dolphin"), 0, QStringLiteral("system-file-manager"), QStringLiteral("a"), QString(), {}, hints, -1);
        QCOMPARE(s.notificationApps().size(), 1);
        QCOMPARE(s.notificationApps()[0].toMap().value(QStringLiteral("key")).toString(), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(sound.count(), 1);

        // sound off: banner, no sound
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("sound"), false);
        m.notify(QStringLiteral("Dolphin"), 0, QString(), QStringLiteral("b"), QString(), {}, hints, -1);
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(sound.count(), 1);

        // style None: straight to Notification Center
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("style"), QStringLiteral("none"));
        m.notify(QStringLiteral("Dolphin"), 0, QString(), QStringLiteral("c"), QString(), {}, hints, -1);
        QCOMPARE(m.rowCount(), 3);
        QVERIFY(!m.data(m.index(0), NotificationsModel::BannerRole).toBool());

        // previews off for the app
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("previews"), false);
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("style"), QStringLiteral("alerts"));
        const uint alert = m.notify(QStringLiteral("Dolphin"), 0, QString(), QStringLiteral("d"), QString(), {}, hints, -1);
        QVERIFY(!m.data(m.index(0), NotificationsModel::PreviewRole).toBool());
        QVERIFY(m.data(m.index(0), NotificationsModel::BannerRole).toBool());
        QTest::qWait(50);
        QVERIFY(m.data(m.index(0), NotificationsModel::BannerRole).toBool());   // Alerts: no timer armed
        Q_UNUSED(alert)

        // not in Notification Center: the entry goes when its banner does
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("style"), QStringLiteral("banners"));
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("center"), false);
        const uint gone = m.notify(QStringLiteral("Dolphin"), 0, QString(), QStringLiteral("e"), QString(), {}, hints, -1);
        QCOMPARE(m.rowCount(), 5);
        m.hideBanner(gone);
        QCOMPARE(m.rowCount(), 4);

        // not allowed: dropped, but an id is still returned
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("allow"), false);
        QVERIFY(m.notify(QStringLiteral("Dolphin"), 0, QString(), QStringLiteral("f"), QString(), {}, hints, -1) > 0);
        QCOMPARE(m.rowCount(), 4);

        // another app (keyed by its name) is unaffected
        m.notify(QStringLiteral("Firefox"), 0, QString(), QStringLiteral("g"), QString(), {}, {}, -1);
        QCOMPARE(m.rowCount(), 5);
        QCOMPARE(s.notificationApps().size(), 2);
    }

    void whatIsSharing()
    {
        QVERIFY(ScreenShare::isScreencast(QStringLiteral("kwin_wayland"), QStringLiteral("Stream/Output/Video")));
        QVERIFY(!ScreenShare::isScreencast(QStringLiteral("shelf-screenshot"), QStringLiteral("Stream/Input/Video")));   // who watches
        QVERIFY(!ScreenShare::isScreencast(QStringLiteral("webcam"), QStringLiteral("Video/Source")));
        QVERIFY(!ScreenShare::isScreencast(QStringLiteral("kwin_wayland"), QStringLiteral("Stream/Output/Audio")));
        QVERIFY(!ScreenShare::mirrored({QRect(0, 0, 1920, 1080), QRect(0, 1080, 1920, 1080)}));   // his two, one above the other
        QVERIFY(ScreenShare::mirrored({QRect(0, 0, 1920, 1080), QRect(0, 0, 1280, 720)}));
        QVERIFY(!ScreenShare::mirrored({QRect(0, 0, 1920, 1080)}));
    }

    void whileTheDisplayIsShared()
    {
        NotificationsModel m(false, nullptr);
        QSignalSpy sound(&m, &NotificationsModel::soundRequested);
        m.notify(QStringLiteral("Mail"), 0, {}, QStringLiteral("before"), {}, {}, {}, 0);
        QCOMPARE(m.bannerCount(), 1);
        m.setBannersHidden(true);
        QCOMPARE(m.bannerCount(), 0);   // what is on the screen goes too
        m.notify(QStringLiteral("Mail"), 0, {}, QStringLiteral("private"), {}, {}, {{QStringLiteral("urgency"), 2}}, -1);
        QCOMPARE(m.bannerCount(), 0);
        QCOMPARE(sound.count(), 1);
        QCOMPARE(m.rowCount(), 2);      // both wait in Notification Center
        m.setBannersHidden(false);
        QCOMPARE(m.bannerCount(), 0);   // and don't all come up at once
        m.notify(QStringLiteral("Mail"), 0, {}, QStringLiteral("after"), {}, {}, {}, -1);
        QCOMPARE(m.bannerCount(), 1);
    }

    // Focus (Settings > Focus): quiet for everyone but the allowed apps and critical notifications
    void focusAllowedApps()
    {
        NotificationsModel m(false, nullptr);
        QSignalSpy sound(&m, &NotificationsModel::soundRequested);
        m.setDoNotDisturb(true);
        m.setFocusAllowed({QStringLiteral("org.mozilla.firefox"), QStringLiteral("Firefox Web Browser"), QStringLiteral("Signal")});
        const auto banner = [&m](const QString &app, const QString &entry, int urgency = 1) {
            QVariantMap hints{{QStringLiteral("urgency"), urgency}};
            if (!entry.isEmpty())
                hints.insert(QStringLiteral("desktop-entry"), entry);
            m.notify(app, 0, QString(), QStringLiteral("x"), QString(), {}, hints, -1);
            return m.data(m.index(0), NotificationsModel::BannerRole).toBool();
        };
        QVERIFY(banner(QStringLiteral("Firefox"), QStringLiteral("org.mozilla.Firefox.desktop")));
        QVERIFY(banner(QStringLiteral("Firefox Web Browser"), QString()));   // no desktop entry: by its name
        QVERIFY(banner(QStringLiteral("signal"), QStringLiteral("some-wrapper")));
        QCOMPARE(sound.count(), 3);
        QVERIFY(!banner(QStringLiteral("Kate"), QStringLiteral("org.kde.kate")));
        QVERIFY(!banner(QString(), QString()));
        QCOMPARE(sound.count(), 3);
        QVERIFY(banner(QStringLiteral("Power"), QString(), 2));
        QCOMPARE(m.rowCount(), 6);   // the quiet ones wait in Notification Center
        m.setFocusAllowed({});       // Do Not Disturb without exceptions, as before
        QVERIFY(!banner(QStringLiteral("Signal"), QString()));
        m.setDoNotDisturb(false);
        QVERIFY(banner(QStringLiteral("Kate"), QStringLiteral("org.kde.kate")));
    }

    // Notification Center stacks (macOS): one group per app (desktop-entry hint, else the app name), groups ordered
    // by their newest notification, items newest first; expand / collapse / clear one group.
    void groupsByApp()
    {
        NotificationsModel m(false, nullptr);
        QSignalSpy changed(&m, &NotificationsModel::groupsChanged);
        const QVariantMap kate{{QStringLiteral("desktop-entry"), QStringLiteral("org.kde.kate")}};
        const uint k1 = m.notify(QStringLiteral("Kate"), 0, QString(), QStringLiteral("k1"), QString(), {}, kate, -1);
        const uint mail = m.notify(QStringLiteral("Mail"), 0, QString(), QStringLiteral("m1"), QString(), {}, {}, -1);
        const uint k2 = m.notify(QStringLiteral("Kate"), 0, QString(), QStringLiteral("k2"), QString(), {}, kate, -1);
        // same app name but a different desktop entry is a different app
        m.notify(QStringLiteral("Kate"), 0, QString(), QStringLiteral("other"), QString(), {}, {}, -1);
        QVERIFY(changed.count() >= 4);

        QVariantList g = m.groups();
        QCOMPARE(g.size(), 3);
        QCOMPARE(g[0].toMap().value(QStringLiteral("key")).toString(), QStringLiteral("Kate"));   // newest group first
        const QVariantMap kg = g[1].toMap();
        QCOMPARE(kg.value(QStringLiteral("key")).toString(), QStringLiteral("org.kde.kate"));
        QCOMPARE(kg.value(QStringLiteral("count")).toInt(), 2);
        QCOMPARE(kg.value(QStringLiteral("appName")).toString(), QStringLiteral("Kate"));
        QVERIFY(!kg.value(QStringLiteral("expanded")).toBool());
        const QVariantList items = kg.value(QStringLiteral("items")).toList();
        QCOMPARE(items[0].toMap().value(QStringLiteral("notificationId")).toUInt(), k2);   // newest on top
        QCOMPARE(items[1].toMap().value(QStringLiteral("notificationId")).toUInt(), k1);
        QCOMPARE(items[0].toMap().value(QStringLiteral("summary")).toString(), QStringLiteral("k2"));
        QCOMPARE(g[2].toMap().value(QStringLiteral("count")).toInt(), 1);

        // the group key is also a model role (banners / QML)
        QCOMPARE(m.data(m.index(1), NotificationsModel::GroupKeyRole).toString(), QStringLiteral("org.kde.kate"));

        // expand / collapse
        m.setGroupExpanded(QStringLiteral("org.kde.kate"), true);
        QVERIFY(m.groups()[1].toMap().value(QStringLiteral("expanded")).toBool());
        m.collapseAll();
        QVERIFY(!m.groups()[1].toMap().value(QStringLiteral("expanded")).toBool());

        // an update in place (replaces_id) keeps the group, moves nothing
        m.notify(QStringLiteral("Mail"), mail, QString(), QStringLiteral("m1b"), QString(), {}, {}, -1);
        QCOMPARE(m.groups().size(), 3);

        // clear one group: only its notifications close (reason 2 = dismissed)
        QSignalSpy closed(&m, &NotificationsModel::notificationClosed);
        m.setGroupExpanded(QStringLiteral("org.kde.kate"), true);
        m.clearGroup(QStringLiteral("org.kde.kate"));
        QCOMPARE(closed.count(), 2);
        QCOMPARE(closed[0][1].toUInt(), 2u);
        QCOMPARE(m.rowCount(), 2);
        g = m.groups();
        QCOMPARE(g.size(), 2);
        // a group that comes back starts collapsed again
        m.notify(QStringLiteral("Kate"), 0, QString(), QStringLiteral("k3"), QString(), {}, kate, -1);
        QVERIFY(!m.groups()[0].toMap().value(QStringLiteral("expanded")).toBool());

        // dismissing the last one of a group removes the group
        m.dismiss(mail);
        QCOMPARE(m.groups().size(), 2);
        m.clearAll();
        QCOMPARE(m.groups().size(), 0);
    }

    void inlineReply()
    {
        NotificationsModel m(false, nullptr);
        QSignalSpy replied(&m, &NotificationsModel::replied);
        const QStringList actions{QStringLiteral("inline-reply"), QStringLiteral("Reply")};
        const uint a = m.notify(QStringLiteral("Chat"), 0, QString(), QStringLiteral("Sam"), QStringLiteral("Practice at 6?"), actions,
                                {{QStringLiteral("x-kde-reply-placeholder-text"), QStringLiteral("Message Sam")}}, -1);
        QCOMPARE(m.data(m.index(0), NotificationsModel::ReplyPlaceholderRole).toString(), QStringLiteral("Message Sam"));
        QVERIFY(!m.reply(a, QStringLiteral("  ")));   // nothing typed: nothing sent
        QCOMPARE(replied.count(), 0);
        QVERIFY(m.reply(a, QStringLiteral("On my way")));
        QCOMPARE(replied.count(), 1);
        QCOMPARE(replied[0][0].toUInt(), a);
        QCOMPARE(replied[0][1].toString(), QStringLiteral("On my way"));
        const uint b = m.notify(QStringLiteral("Chat"), 0, QString(), QStringLiteral("Sam"), QString(), actions,
                                {{QStringLiteral("resident"), true}}, -1);
        QVERIFY(!m.reply(b, QStringLiteral("ok")));   // resident: stays
        QCOMPARE(replied.count(), 2);
        QVERIFY(!m.reply(9999, QStringLiteral("ok")));
    }
};

QTEST_GUILESS_MAIN(TestNotifications)
#include "tst_notifications.moc"
