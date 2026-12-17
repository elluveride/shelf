#include "controldetails.h"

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
    }
    void bluetooth()
    {
        const QVariantList d = ControlDetails::parseBluetooth(
            u"Device 11:22:33:44:55:66 Keyboard K380\nDevice AA:BB:CC:DD:EE:FF AirPods Pro\nDevice 01:02:03:04:05:06 01-02-03-04-05-06\n"_s,
            u"Device AA:BB:CC:DD:EE:FF AirPods Pro\n"_s);
        QCOMPARE(d.size(), 2);   // the unnamed beacon is left out
        QCOMPARE(d[0].toMap()[u"name"_s].toString(), u"AirPods Pro"_s);   // connected first
        QVERIFY(d[0].toMap()[u"connected"_s].toBool());
        QVERIFY(!d[1].toMap()[u"connected"_s].toBool());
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
