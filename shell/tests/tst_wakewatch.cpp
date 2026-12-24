// WakeWatch on the private stand-in system bus (tools/dev/netmock/private-system-bus.sh): this test plays logind itself.
#include "wakewatch.h"

#include <QDBusMessage>
#include <QSignalSpy>
#include <QTest>

class TestWakeWatch : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void onlyWakingCounts()
    {
        const QByteArray addr = qgetenv("DBUS_SYSTEM_BUS_ADDRESS");
        if (addr.isEmpty() || addr != qgetenv("NETMOCK_PRIVATE_SYSTEM_BUS"))
            QSKIP("needs the private system bus");
        auto logind = QDBusConnection::connectToBus(QString::fromLocal8Bit(addr), QStringLiteral("logind"));
        QVERIFY(logind.registerService(QStringLiteral("org.freedesktop.login1")));
        WakeWatch w;
        QSignalSpy woke(&w, &WakeWatch::woke);
        const auto say = [&](const QString &name, bool on) {
            auto m = QDBusMessage::createSignal(QStringLiteral("/org/freedesktop/login1"), QStringLiteral("org.freedesktop.login1.Manager"), name);
            m << on;
            QVERIFY(logind.send(m));
        };
        say(QStringLiteral("PrepareForSleep"), true);
        say(QStringLiteral("PrepareForShutdown"), false);
        QTest::qWait(150);
        QCOMPARE(woke.count(), 0);
        say(QStringLiteral("PrepareForSleep"), false);
        QTRY_COMPARE(woke.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestWakeWatch)
#include "tst_wakewatch.moc"
