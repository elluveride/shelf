// Notification server policy (Settings > Notifications per-app options) without a session bus.
#include "notifications.h"
#include "settings.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestNotifications : public QObject
{
    Q_OBJECT
private Q_SLOTS:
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
};

QTEST_GUILESS_MAIN(TestNotifications)
#include "tst_notifications.moc"
