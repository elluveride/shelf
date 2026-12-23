// Wi-Fi join (WifiJoin -> NetworkManager) and Bluetooth (BlueZ) against tools/dev/netmock's mocks on a private
// stand-in system bus (run through tools/dev/netmock/private-system-bus.sh; refuses to run on the real bus).
#include "bluetooth.h"
#include "netmock.h"
#include "wifijoin.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestNetMock : public QObject
{
    Q_OBJECT
    QProcess *m_nm = nullptr;
    QProcess *m_bluez = nullptr;
    const QString NM = u"org.freedesktop.NetworkManager"_s;

    QJsonObject lastAdd()
    {
        const QJsonArray a = netmock::calls(NM, u"AddAndActivateConnection"_s);
        return a.isEmpty() ? QJsonObject() : a.last().toObject();
    }
    static QVariantMap find(const QVariantList &list, const QString &name)
    {
        for (const QVariant &v : list)
            if (v.toMap().value(u"name"_s).toString() == name)
                return v.toMap();
        return {};
    }

private Q_SLOTS:
    void initTestCase()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real NetworkManager/BlueZ");
        m_nm = netmock::start(u"mock-nm.py"_s);
        m_bluez = netmock::start(u"mock-bluez.py"_s);
        QVERIFY(QDBusConnection::systemBus().interface()->isServiceRegistered(NM));
        QVERIFY(QDBusConnection::systemBus().interface()->isServiceRegistered(u"org.bluez"_s));
    }
    void cleanupTestCase()
    {
        netmock::stop(m_nm);
        netmock::stop(m_bluez);
    }

    void joinNewWpa2()
    {
        const auto r = WifiJoin::joinBlocking(QDBusConnection::systemBus(), u"Brookwood"_s, u"hunter22"_s);
        QCOMPARE(r.code, u"activating"_s);
        const QJsonObject c = lastAdd();
        const QJsonArray body = c[u"body"].toArray();
        QCOMPARE(body[1].toString(), u"/org/freedesktop/NetworkManager/Devices/1"_s);   // the Wi-Fi device, not eth0
        QCOMPARE(body[2].toString(), u"/org/freedesktop/NetworkManager/AccessPoint/1"_s);
        const QJsonObject s = body[0].toObject();
        QCOMPARE(s[u"802-11-wireless"][u"ssid"].toString(), u"Brookwood"_s);
        QCOMPARE(s[u"802-11-wireless-security"][u"key-mgmt"].toString(), u"wpa-psk"_s);
        QCOMPARE(s[u"802-11-wireless-security"][u"psk"].toString(), u"hunter22"_s);
        QCOMPARE(s[u"connection"][u"type"].toString(), u"802-11-wireless"_s);
    }
    void joinNewWpa3()
    {
        QCOMPARE(WifiJoin::joinBlocking(QDBusConnection::systemBus(), u"Brookwood-5G"_s, u"pw123456"_s).code,
                 u"activating"_s);
        QCOMPARE(lastAdd()[u"body"][0][u"802-11-wireless-security"][u"key-mgmt"].toString(), u"sae"_s);
    }
    void joinOpen()
    {
        QCOMPARE(WifiJoin::joinBlocking(QDBusConnection::systemBus(), u"Cafe Guest"_s, {}).code, u"activating"_s);
        QVERIFY(!lastAdd()[u"body"][0].toObject().contains(u"802-11-wireless-security"));
    }
    void joinSavedActivatesIt()
    {
        const int adds = netmock::calls(NM, u"AddAndActivateConnection"_s).size();
        QCOMPARE(WifiJoin::joinBlocking(QDBusConnection::systemBus(), u"Home"_s, {}).code, u"activating"_s);
        const QJsonArray act = netmock::calls(NM, u"ActivateConnection"_s);
        QCOMPARE(act.size(), 1);
        QCOMPARE(act[0][u"body"][0].toString(), u"/org/freedesktop/NetworkManager/Settings/1"_s);
        QCOMPARE(netmock::calls(NM, u"AddAndActivateConnection"_s).size(), adds);   // no duplicate profile
    }
    void joinRefusals()
    {
        auto bus = QDBusConnection::systemBus();
        QCOMPARE(WifiJoin::joinBlocking(bus, u"Old Router"_s, {}).code, u"needs-password"_s);   // WEP
        QCOMPARE(WifiJoin::joinBlocking(bus, u"Campus"_s, u"x"_s).code, u"enterprise"_s);
        QCOMPARE(WifiJoin::joinBlocking(bus, u"Nowhere"_s, u"x"_s).code, u"not-found"_s);
    }
    // the attempt's end, as Control Center shows it
    void joinEndsConnected()
    {
        WifiJoin j;
        QSignalSpy ended(&j, &WifiJoin::ended);
        j.setInlineRetry(true);
        j.join(u"Brookwood"_s, u"hunter22"_s);
        QVERIFY(ended.wait(10000));
        QCOMPARE(ended.first().at(0).toString(), u"Brookwood"_s);
        QCOMPARE(ended.first().at(1).toString(), u"connected"_s);
    }
    void wrongPasswordAsksAgainAndCleansUp()
    {
        const int deletes = netmock::calls(NM, u"Delete"_s).size();
        WifiJoin j;
        QSignalSpy ended(&j, &WifiJoin::ended);
        j.setInlineRetry(true);
        j.join(u"Brookwood-5G"_s, u"wrongpass"_s);
        QVERIFY(ended.wait(10000));
        QCOMPARE(ended.first().at(1).toString(), u"wrong-password"_s);
        QTRY_COMPARE(netmock::calls(NM, u"Delete"_s).size(), deletes + 1);   // the profile just created
        const QString path = netmock::calls(NM, u"Delete"_s).last()[u"path"].toString();
        QVERIFY(path != u"/org/freedesktop/NetworkManager/Settings/1"_s);     // never a saved one
        QVERIFY(path != u"/org/freedesktop/NetworkManager/Settings/2"_s);
        ended.clear();
        j.join(u"Brookwood-5G"_s, u"right123"_s);   // the retry goes through as a new network, not the bad profile
        QVERIFY(ended.wait(10000));
        QCOMPARE(ended.first().at(1).toString(), u"connected"_s);
        QCOMPARE(lastAdd()[u"body"][0][u"802-11-wireless-security"][u"psk"].toString(), u"right123"_s);
    }
    void savedNetworkGoesToTheAgent()
    {
        const int deletes = netmock::calls(NM, u"Delete"_s).size();
        WifiJoin j;
        QSignalSpy ended(&j, &WifiJoin::ended);
        j.setInlineRetry(true);
        j.join(u"Old Home"_s, {});
        QTRY_COMPARE(ended.size(), 2);   // nobody registered an agent here, so NetworkManager gives up afterwards
        QCOMPARE(ended.at(0).at(1).toString(), u"agent"_s);
        QCOMPARE(ended.at(1).at(1).toString(), u"failed"_s);
        QCOMPARE(netmock::calls(NM, u"Delete"_s).size(), deletes);
    }
    void joinAsync()
    {
        WifiJoin j;
        QSignalSpy spy(&j, &WifiJoin::finished);
        j.join(u"Brookwood"_s, u"again123"_s);
        QVERIFY(j.busy());
        QVERIFY(spy.wait(10000));
        QCOMPARE(spy.first().at(1).toString(), u"activating"_s);
        QVERIFY(!j.busy());
    }

    void bluetoothList()
    {
        Bluetooth b(QDBusConnection::systemBus());
        b.setActive(true);
        QTRY_VERIFY(b.available());
        QVERIFY(b.powered());
        QCOMPARE(b.adapterName(), u"Tanner\u2019s PC"_s);
        QCOMPARE(b.devices().size(), 2);
        QCOMPARE(b.devices()[0].toMap()[u"name"_s].toString(), u"AirPods Pro"_s);
        QVERIFY(b.devices()[0].toMap()[u"connected"_s].toBool());
        QVERIFY(b.nearby().isEmpty());
    }
    void bluetoothConnectDisconnectForget()
    {
        Bluetooth b(QDBusConnection::systemBus());
        b.setActive(true);
        QTRY_VERIFY(b.available());
        const QString kb = find(b.devices(), u"Magic Keyboard"_s)[u"path"_s].toString();
        b.connectDevice(kb);
        QTRY_VERIFY(find(b.devices(), u"Magic Keyboard"_s)[u"connected"_s].toBool());
        b.disconnectDevice(kb);
        QTRY_VERIFY(!find(b.devices(), u"Magic Keyboard"_s)[u"connected"_s].toBool());
        b.setPowered(false);
        QTRY_VERIFY(!b.powered());
        b.setPowered(true);
        QTRY_VERIFY(b.powered());
        b.forgetDevice(kb);
        QTRY_COMPARE(b.devices().size(), 1);
        QCOMPARE(netmock::calls(u"org.bluez"_s, u"RemoveDevice"_s).last()[u"body"][0].toString(), kb);
    }
    void bluetoothDiscoveryAndPairWithoutAgent()
    {
        Bluetooth b(QDBusConnection::systemBus());
        b.setActive(true);
        QTRY_VERIFY(b.available());
        b.setDiscovering(true);
        QTRY_COMPARE(b.nearby().size(), 3);
        QVERIFY(b.discovering());
        QCOMPARE(b.nearby()[0].toMap()[u"name"_s].toString(), u"Bose QC45"_s);   // strongest signal first
        // no Agent1 registered here (shelf-net-agent's tests cover the alert): BlueZ fails the pairing
        b.pairDevice(find(b.nearby(), u"Bose QC45"_s)[u"path"_s].toString());
        QTRY_VERIFY(!b.lastError().isEmpty());
        QVERIFY(b.lastError().contains(u"AuthenticationFailed"_s));
        QVERIFY(b.errorText().contains(u"Bose QC45"_s));
        b.setActive(false);   // leaving the list stops discovery
        QTRY_VERIFY(!netmock::calls(u"org.bluez"_s, u"StopDiscovery"_s).isEmpty());
    }
    void bluetoothUnavailable()
    {
        Bluetooth b(QDBusConnection::systemBus());
        b.setActive(true);
        QTRY_VERIFY(b.available());
        netmock::stop(m_bluez);   // bluetooth.service stopped
        m_bluez = nullptr;
        QTRY_VERIFY(!b.available());
        QVERIFY(!b.serviceRunning());
        QVERIFY(b.devices().isEmpty());
        m_bluez = netmock::start(u"mock-bluez.py"_s, {u"--no-adapter"_s});   // bluetoothd without a controller
        b.refresh();
        QTRY_VERIFY(b.serviceRunning());   // the reason the pane gives differs
        QTest::qWait(300);
        QVERIFY(!b.available());
        // an idle (inactive) instance never touches the bus
        Bluetooth idle(QDBusConnection::systemBus());
        QTest::qWait(200);
        QVERIFY(!idle.available());
        QVERIFY(!idle.loading());
    }
};

QTEST_GUILESS_MAIN(TestNetMock)
#include "tst_netmock.moc"
