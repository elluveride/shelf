#include "bluetooth.h"
#include "controldetails.h"
#include "wifijoin.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestControlDetails : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void wifi()
    {
        // `nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list` from the owner's box (one SSID on many APs, hidden
        // networks), plus an escaped colon and a connected open network
        const QString list = u" :Brookwood:100:WPA2\n ::100:WPA2\n :Brookwood:87:WPA2\n ::84:WPA2 WPA3\n"
                             " :Starlinked2.5:84:WPA2\n :Cafe\\:Guest:40:\n*:Home:62:WPA2\n"_s;
        const QStringList known = ControlDetails::parseKnownWifi(u"Wired connection 1:802-3-ethernet\nHome:802-11-wireless\n"
                                                                 "Starlinked2.5:802-11-wireless\nlo:loopback\n"_s);
        QCOMPARE(known, (QStringList{u"Home"_s, u"Starlinked2.5"_s}));
        const QVariantList nets = ControlDetails::parseWifi(list, known);
        QCOMPARE(nets.size(), 4);                                        // hidden dropped, Brookwood once
        QCOMPARE(nets[0].toMap()[u"ssid"_s].toString(), u"Home"_s);       // connected first
        QVERIFY(nets[0].toMap()[u"active"_s].toBool());
        QCOMPARE(nets[1].toMap()[u"ssid"_s].toString(), u"Starlinked2.5"_s);   // then known
        QCOMPARE(nets[2].toMap()[u"ssid"_s].toString(), u"Brookwood"_s);       // then by signal
        QCOMPARE(nets[2].toMap()[u"signal"_s].toInt(), 100);
        QCOMPARE(nets[3].toMap()[u"ssid"_s].toString(), u"Cafe:Guest"_s);
        QVERIFY(!nets[3].toMap()[u"secure"_s].toBool());
        QVERIFY(!nets[2].toMap()[u"enterprise"_s].toBool());
        // 802.1X needs a user name: Control Center points to Settings instead of asking for a password only
        QVERIFY(ControlDetails::parseWifi(u" :Campus:40:WPA2 802.1X\n"_s, {})[0].toMap()[u"enterprise"_s].toBool());
        QVERIFY(ControlDetails::joinErrorText(u"enterprise"_s, {}).contains(u"Settings"_s));
    }
    void bluetooth()
    {
        using B = Bluetooth;
        B::ManagedObjects o;
        o[QDBusObjectPath(u"/org/bluez/hci0"_s)][u"org.bluez.Adapter1"_s] =
            QVariantMap{{u"Alias"_s, u"Tanner's PC"_s}, {u"Powered"_s, true}, {u"Discovering"_s, false}};
        auto dev = [&](const QString &mac, const QString &alias, bool paired, bool connected, QVariant rssi = {}) {
            QVariantMap m{{u"Address"_s, mac}, {u"Alias"_s, alias}, {u"Paired"_s, paired}, {u"Connected"_s, connected},
                          {u"Adapter"_s, QVariant::fromValue(QDBusObjectPath(u"/org/bluez/hci0"_s))}};
            if (rssi.isValid())
                m[u"RSSI"_s] = rssi;
            o[QDBusObjectPath(u"/org/bluez/hci0/dev_"_s + QString(mac).replace(u':', u'_'))][u"org.bluez.Device1"_s] = m;
        };
        dev(u"11:22:33:44:55:66"_s, u"Keyboard K380"_s, true, false);
        dev(u"AA:BB:CC:DD:EE:FF"_s, u"AirPods Pro"_s, true, true);
        dev(u"01:02:03:04:05:06"_s, u"01-02-03-04-05-06"_s, false, false, -40);   // unnamed beacon
        dev(u"0A:0B:0C:0D:0E:0F"_s, u"Speaker"_s, false, false, -70);
        dev(u"0A:0B:0C:0D:0E:01"_s, u"Mouse"_s, false, false, -50);
        dev(u"0A:0B:0C:0D:0E:02"_s, u"Out of range"_s, false, false);            // cached, no RSSI
        const B::State s = B::parse(o, {u"/org/bluez/hci0/dev_11_22_33_44_55_66"_s});
        QVERIFY(s.hasAdapter);
        QVERIFY(s.powered);
        QCOMPARE(s.adapterName, u"Tanner's PC"_s);
        QCOMPARE(s.devices.size(), 2);
        QCOMPARE(s.devices[0].toMap()[u"name"_s].toString(), u"AirPods Pro"_s);   // connected first
        QVERIFY(s.devices[1].toMap()[u"busy"_s].toBool());
        QCOMPARE(s.nearby.size(), 2);
        QCOMPARE(s.nearby[0].toMap()[u"name"_s].toString(), u"Mouse"_s);         // strongest first
        QCOMPARE(B::parse({}).hasAdapter, false);
    }
    void wifiSecurity()
    {
        QCOMPARE(WifiJoin::securityFor(0, 0, 0), QString());
        QCOMPARE(WifiJoin::securityFor(1, 0, 0), u"wep"_s);
        QCOMPARE(WifiJoin::securityFor(1, 0, 0x188), u"wpa-psk"_s);
        QCOMPARE(WifiJoin::securityFor(1, 0, 0x588), u"wpa-psk"_s);   // WPA2/WPA3 transition
        QCOMPARE(WifiJoin::securityFor(1, 0, 0x488), u"sae"_s);
        QCOMPARE(WifiJoin::securityFor(1, 0, 0x288), u"8021x"_s);
        QCOMPARE(WifiJoin::securityFor(0, 0, 0x800), u"owe"_s);
        const auto s = WifiJoin::newConnection("Home", u"wpa-psk"_s, u"hunter22"_s);
        QCOMPARE(s[u"802-11-wireless"_s][u"ssid"_s].toByteArray(), QByteArray("Home"));
        QCOMPARE(s[u"802-11-wireless-security"_s][u"psk"_s].toString(), u"hunter22"_s);
        const auto w = WifiJoin::newConnection("Old", u"wep"_s, u"abcde"_s);
        QCOMPARE(w[u"802-11-wireless-security"_s][u"key-mgmt"_s].toString(), u"none"_s);
        QCOMPARE(w[u"802-11-wireless-security"_s][u"wep-key-type"_s].toUInt(), 1u);
        QVERIFY(!WifiJoin::newConnection("Open", QString(), QString()).contains(u"802-11-wireless-security"_s));
        QVERIFY(ControlDetails::joinErrorText(u"activating"_s, {}).isEmpty());
        QVERIFY(!ControlDetails::joinErrorText(u"failed"_s, u"x"_s).isEmpty());
    }
    void bluetoothErrors()
    {
        QVERIFY(Bluetooth::errorTextFor(u"org.bluez.Error.AuthenticationCanceled: x"_s, u"Mouse"_s).isEmpty());
        QVERIFY(Bluetooth::errorTextFor(u"org.bluez.Error.AuthenticationRejected: x"_s, u"Mouse"_s).isEmpty());
        QVERIFY(Bluetooth::errorTextFor(u"org.bluez.Error.AuthenticationFailed: x"_s, u"Mouse"_s).contains(u"Mouse"_s));
        QVERIFY(Bluetooth::errorTextFor(u"org.bluez.Error.Failed: br-connection-page-timeout"_s, u"Mouse"_s).contains(u"in range"_s));
    }
    void sinks()
    {
        const QByteArray json = R"([
            {"name":"alsa_output.pci-0000_07_00.6.analog-stereo","description":"Ryzen HD Audio Controller Analog Stereo",
             "active_port":"analog-output-headphones","properties":{"device.description":"Ryzen HD Audio Controller"}},
            {"name":"alsa_output.pci-0000_01_00.1.hdmi-stereo","description":"GA106 HDMI","active_port":"hdmi-output-0","properties":{}},
            {"name":"x.monitor","description":"Monitor"}])";
        const QVariantList s = ControlDetails::parseSinks(json, u"alsa_output.pci-0000_07_00.6.analog-stereo"_s);
        QCOMPARE(s.size(), 2);
        QCOMPARE(s[0].toMap()[u"description"_s].toString(), u"Ryzen HD Audio Controller"_s);
        QVERIFY(s[0].toMap()[u"isDefault"_s].toBool());
        QCOMPARE(s[0].toMap()[u"kind"_s].toString(), u"headphones"_s);
        QCOMPARE(s[1].toMap()[u"kind"_s].toString(), u"display"_s);
        QVERIFY(!s[1].toMap()[u"isDefault"_s].toBool());
    }
};

QTEST_GUILESS_MAIN(TestControlDetails)
#include "tst_controldetails.moc"
