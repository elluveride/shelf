// Date & Time > "Set time and date automatically" against tools/dev/netmock/mock-timedate.py; never the real timedated
#include "netmock.h"
#include "networktime.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

static const QString kTime = u"org.freedesktop.timedate1"_s;

class TestNetworkTime : public QObject
{
    Q_OBJECT
    QProcess *m_mock = nullptr;
    static void mode(const QString &m) { netmock::control(kTime, u"Set"_s, {u"mode"_s, m}); }

private Q_SLOTS:
    void initTestCase()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real timedated");
    }
    void cleanupTestCase() { netmock::stop(m_mock); }

    void noService()
    {
        NetworkTime t(QDBusConnection::systemBus(), nullptr);
        QSignalSpy spy(&t, &NetworkTime::changed);
        QVERIFY(spy.wait());
        QVERIFY(!t.available());
        t.set(true);
        QVERIFY(!t.busy());
    }
    void offAndOn()
    {
        m_mock = netmock::start(u"mock-timedate.py"_s);
        NetworkTime t(QDBusConnection::systemBus(), nullptr);
        QTRY_VERIFY(t.available());
        QVERIFY(t.on());
        t.set(false);
        QVERIFY(t.busy());
        t.set(false);   // one dialog, not two
        QTRY_VERIFY(!t.busy());
        QTRY_VERIFY(!t.on());
        QCOMPARE(netmock::calls(kTime, u"SetNTP"_s).size(), 1);
        QCOMPARE(t.problem(), QString());
        t.set(true);
        QTRY_VERIFY(t.on());
    }
    void refused()
    {
        NetworkTime t(QDBusConnection::systemBus(), nullptr);
        QTRY_VERIFY(t.available() && t.on());
        mode(u"deny"_s);   // Cancel in the password dialog: nothing changes and nothing is wrong
        t.set(false);
        QTRY_VERIFY(!t.busy());
        QVERIFY(t.on());
        QCOMPARE(t.problem(), QString());
        mode(u"broken"_s);
        t.set(false);
        QTRY_VERIFY(!t.busy());
        QVERIFY(t.on());
        QVERIFY2(t.problem().contains(u"timesyncd"_s), qPrintable(t.problem()));
        mode({});
    }
};

QTEST_GUILESS_MAIN(TestNetworkTime)
#include "tst_networktime.moc"
