// Settings > Wi-Fi's backend against tools/dev/netmock/mock-nm.py on a private stand-in system bus (run through
// tools/dev/netmock/private-system-bus.sh; refuses to run on the real bus).
#include "netmock.h"
#include "wifi.h"
#include "wifijoin.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestWifi : public QObject
{
    Q_OBJECT
    QProcess *m_nm = nullptr;
    const QString NM = u"org.freedesktop.NetworkManager"_s;
    static QVariantMap find(const QVariantList &l, const QString &ssid)
    {
        for (const QVariant &v : l)
            if (v.toMap().value(u"ssid"_s).toString() == ssid)
                return v.toMap();
        return {};
    }
    static bool connectedTo(const Wifi &w, const QString &ssid)
    {
        return w.current().value(u"ssid"_s).toString() == ssid && w.current().value(u"connected"_s).toBool();
    }

private Q_SLOTS:
    void init()   // a fresh NetworkManager for every test
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real NetworkManager");
        m_nm = netmock::start(u"mock-nm.py"_s);
    }
    void cleanup()
    {
        netmock::stop(m_nm);
        m_nm = nullptr;
    }

    void lists()
    {
        Wifi w(QDBusConnection::systemBus());
        QTest::qWait(100);
        QVERIFY(netmock::calls(NM, u"GetManagedObjects"_s).isEmpty());   // idle until the pane is open
        w.setActive(true);
        QTRY_VERIFY(w.available());
        QVERIFY(w.enabled());
        QVERIFY(w.current().isEmpty());
        QCOMPARE(w.known().size(), 3);
        QVERIFY(find(w.known(), u"Home"_s).value(u"inRange"_s).toBool());
        QVERIFY(!find(w.known(), u"Cabin"_s).value(u"inRange"_s).toBool());   // saved, but far away
        QCOMPARE(w.known().last().toMap().value(u"ssid"_s).toString(), u"Cabin"_s);
        QVERIFY(find(w.others(), u"Home"_s).isEmpty());
        QVERIFY(find(w.others(), u"Campus"_s).value(u"enterprise"_s).toBool());
        QVERIFY(!find(w.others(), u"Cafe Guest"_s).value(u"secure"_s).toBool());
        QCOMPARE(find(w.others(), u"Birchwood-5G"_s).value(u"security"_s).toString(), u"WPA3"_s);
        QTRY_COMPARE(netmock::calls(NM, u"RequestScan"_s).size(), 1);
    }
    void joinDetailsDisconnect()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        QSignalSpy joined(&w, &Wifi::joined);
        w.join(u"Birchwood"_s, u"hunter22"_s);
        QCOMPARE(w.joiningSsid(), u"Birchwood"_s);
        QTRY_COMPARE(joined.size(), 1);
        QVERIFY(w.joiningSsid().isEmpty());
        QTRY_VERIFY(connectedTo(w, u"Birchwood"_s));
        const QVariantMap c = w.current();
        QCOMPARE(c[u"ip"_s].toString(), u"192.168.1.42"_s);
        QCOMPARE(c[u"subnet"_s].toString(), u"255.255.255.0"_s);
        QCOMPARE(c[u"router"_s].toString(), u"192.168.1.1"_s);
        QCOMPARE(c[u"dns"_s].toString(), u"192.168.1.1, 9.9.9.9"_s);
        QCOMPARE(c[u"channel"_s].toString(), u"36 (5 GHz)"_s);
        QCOMPARE(c[u"speed"_s].toString(), u"866 Mbps"_s);
        QVERIFY(find(w.known(), u"Birchwood"_s).value(u"active"_s).toBool());
        w.disconnectCurrent();
        QTRY_VERIFY(w.current().isEmpty());
        QVERIFY(!find(w.known(), u"Birchwood"_s).isEmpty());   // disconnecting keeps it saved
    }
    void savedAndOpenNeedNoPassword()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        w.join(u"Home"_s);
        QTRY_VERIFY(connectedTo(w, u"Home"_s));
        w.join(u"Cafe Guest"_s);
        QTRY_VERIFY(connectedTo(w, u"Cafe Guest"_s));
        QCOMPARE(netmock::calls(NM, u"AddAndActivateConnection"_s).size(), 1);
    }
    void adapterInAnotherPort()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        w.join(u"Home"_s);   // saved for an adapter name that is gone
        QTRY_VERIFY(connectedTo(w, u"Home"_s));
        QCOMPARE(netmock::calls(NM, u"Update"_s).size(), 1);
        const QJsonObject s = netmock::calls(NM, u"Update"_s).last()[u"body"][0].toObject();
        QVERIFY(!s[u"connection"].toObject().contains(u"interface-name"_s));
        QCOMPARE(s[u"connection"][u"id"].toString(), u"Home"_s);
        QVERIFY(QJsonDocument(s[u"ipv4"].toObject()).toJson().contains("10.0.0.5"));
        w.join(u"Cafe Guest"_s);   // a new one isn't tied to this port either, once it works
        QTRY_VERIFY(connectedTo(w, u"Cafe Guest"_s));
        QTRY_COMPARE(netmock::calls(NM, u"Update"_s).size(), 2);
        QVERIFY(!netmock::calls(NM, u"Update"_s).last()[u"body"][0][u"connection"].toObject().contains(u"interface-name"_s));
        w.join(u"Home"_s);         // nothing left to change
        QTRY_VERIFY(connectedTo(w, u"Home"_s));
        QCOMPARE(netmock::calls(NM, u"Update"_s).size(), 2);
    }
    void wrongPasswordAsksAgain()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        QSignalSpy ask(&w, &Wifi::passwordNeeded);
        w.join(u"Studio"_s, u"wrongpass"_s);
        QTRY_COMPARE(ask.size(), 1);
        QCOMPARE(w.errorSsid(), u"Studio"_s);
        QVERIFY(w.error().contains(u"password"_s));
        w.join(u"Studio"_s, u"right123"_s);
        QVERIFY(w.error().isEmpty());
        QTRY_VERIFY(connectedTo(w, u"Studio"_s));
    }
    void enterprise()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        QSignalSpy ask(&w, &Wifi::passwordNeeded);
        w.join(u"Campus"_s, u"pw"_s);   // no user name: ask, don't create a profile
        QTRY_COMPARE(ask.size(), 1);
        QVERIFY(netmock::calls(NM, u"AddAndActivateConnection"_s).isEmpty());

        w.join(u"Campus"_s, u"wrongpass"_s, u"taylor"_s);
        QTRY_COMPARE(ask.size(), 2);
        QVERIFY(w.error().contains(u"user name"_s));
        QTRY_VERIFY(find(w.known(), u"Campus"_s).isEmpty());   // the refused profile is gone again

        w.join(u"Campus"_s, u"secret12"_s, u"taylor"_s, u"wifi.school.edu"_s);
        QTRY_VERIFY(connectedTo(w, u"Campus"_s));
        const QJsonObject s = netmock::calls(NM, u"AddAndActivateConnection"_s).last()[u"body"][0].toObject();
        QCOMPARE(s[u"802-11-wireless-security"][u"key-mgmt"].toString(), u"wpa-eap"_s);
        const QJsonObject x = s[u"802-1x"].toObject();
        QCOMPARE(x[u"identity"].toString(), u"taylor"_s);
        QCOMPARE(x[u"password"].toString(), u"secret12"_s);
        QCOMPARE(x[u"eap"].toArray().first().toString(), u"peap"_s);
        QCOMPARE(x[u"phase2-auth"].toString(), u"mschapv2"_s);
        QCOMPARE(x[u"domain-suffix-match"].toString(), u"wifi.school.edu"_s);
        QVERIFY(x[u"system-ca-certs"].toBool());
        // without a server name nothing claims the certificate is checked
        QVERIFY(!WifiJoin::newConnection("Campus", u"8021x"_s, u"p"_s, u"u"_s)[u"802-1x"_s].contains(u"system-ca-certs"_s));
    }
    void forget()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        w.join(u"Home"_s);
        QTRY_VERIFY(connectedTo(w, u"Home"_s));
        w.forget(u"Home"_s);
        QTRY_VERIFY(find(w.known(), u"Home"_s).isEmpty());
        QTRY_VERIFY(w.current().isEmpty());
        QVERIFY(!find(w.others(), u"Home"_s).isEmpty());   // still in range, now a stranger
        QCOMPARE(netmock::calls(NM, u"Delete"_s).size(), 1);
        w.forget({});
        w.forget(u"Nowhere"_s);
        QTest::qWait(200);
        QCOMPARE(netmock::calls(NM, u"Delete"_s).size(), 1);
    }
    void power()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.enabled());
        w.setEnabled(false);
        QTRY_VERIFY(!w.enabled());
        QTRY_VERIFY(w.others().isEmpty());
        QCOMPARE(w.known().size(), 3);   // forgetting works with Wi-Fi off
        w.setEnabled(true);
        QTRY_VERIFY(!w.others().isEmpty());
    }
    void serviceGone()
    {
        Wifi w(QDBusConnection::systemBus());
        w.setActive(true);
        QTRY_VERIFY(w.available());
        netmock::stop(m_nm);
        m_nm = nullptr;
        w.refresh();
        QTRY_VERIFY(!w.serviceRunning());
        QVERIFY(!w.available());
        QVERIFY(w.known().isEmpty());
        w.setActive(false);
    }
    void helpers()
    {
        QCOMPARE(Wifi::channelFor(2412), 1);
        QCOMPARE(Wifi::channelFor(2484), 14);
        QCOMPARE(Wifi::channelFor(5180), 36);
        QCOMPARE(Wifi::channelFor(5955), 1);
        QCOMPARE(Wifi::channelFor(0), 0);
        QCOMPARE(Wifi::subnetMask(24), u"255.255.255.0"_s);
        QCOMPARE(Wifi::subnetMask(0), u"0.0.0.0"_s);
        QCOMPARE(Wifi::subnetMask(32), u"255.255.255.255"_s);
    }
};

QTEST_GUILESS_MAIN(TestWifi)
#include "tst_wifi.moc"
