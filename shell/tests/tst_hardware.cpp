// What the computer has, on made-up /sys trees (backend/hardware.h)
#include "hardware.h"

#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TstHardware : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    int m_n = 0;
    QString m_sys;
    void put(const QString &file, const QByteArray &text)
    {
        const QString p = m_sys + u"/class/"_s + file;
        QDir().mkpath(QFileInfo(p).path());
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text + '\n');
    }
    void battery(const QString &name, int percent, const char *state, const char *full = nullptr)
    {
        put(u"power_supply/"_s + name + u"/type"_s, "Battery");
        put(u"power_supply/"_s + name + u"/capacity"_s, QByteArray::number(percent));
        put(u"power_supply/"_s + name + u"/status"_s, state);
        if (full)
            put(u"power_supply/"_s + name + u"/energy_full"_s, full);
    }
private Q_SLOTS:
    void init()
    {
        m_sys = m_dir.filePath(QString::number(++m_n));
        QDir().mkpath(m_sys);
        qputenv("SHELF_SYS", m_sys.toUtf8());
    }
    void nothing()
    {
        QVERIFY(Hardware::batteries().isEmpty() && !Hardware::charge().present && !Hardware::charge().charging);
        QVERIFY(!Hardware::hasWifi() && !Hardware::hasBluetooth() && !Hardware::hasTouchpad());
    }
    void desktopWithWirelessMouse()
    {
        battery(u"hidpp_battery_0"_s, 40, "Discharging");
        put(u"power_supply/hidpp_battery_0/scope"_s, "Device");
        put(u"power_supply/AC/type"_s, "Mains");
        QVERIFY(!Hardware::charge().present);
    }
    void laptops()
    {
        battery(u"CMB0"_s, 81, "Not charging");
        Hardware::Charge c = Hardware::charge();
        QVERIFY(c.present && c.charging);
        QCOMPARE(c.percent, 81);
        init();
        battery(u"BAT0"_s, 0, "Unknown", "20000000");
        battery(u"BAT1"_s, 80, "Discharging", "60000000");
        c = Hardware::charge();
        QCOMPARE(c.percent, 60);
        QVERIFY(!c.charging);
        QCOMPARE(c.state, u"Discharging"_s);
        put(u"power_supply/BAT0/present"_s, "0");   // an empty bay
        QCOMPARE(Hardware::charge().percent, 80);
    }
    void radios()
    {
        put(u"net/enp5s0/address"_s, "00:00:00:00:00:01");
        QVERIFY(!Hardware::hasWifi());
        put(u"net/wlp2s0/phy80211/name"_s, "phy0");
        QVERIFY(Hardware::hasWifi());
        put(u"bluetooth/hci0/type"_s, "");
        QVERIFY(Hardware::hasBluetooth());
    }
    void touchpads()
    {
        put(u"input/event0/device/properties"_s, "0");
        put(u"input/event0/device/capabilities/abs"_s, "0");
        put(u"input/event1/device/properties"_s, "2");   // a touch screen
        put(u"input/event1/device/capabilities/abs"_s, "260800000000003");
        QVERIFY(!Hardware::hasTouchpad());
        put(u"input/event2/device/properties"_s, "5");
        put(u"input/event2/device/capabilities/abs"_s, "2e0800000000003");
        QVERIFY(Hardware::hasTouchpad());
    }
    void keyLights()
    {
        put(u"leds/input3::capslock/brightness"_s, "1");
        put(u"leds/input3::capslock/max_brightness"_s, "1");
        put(u"leds/input3::kana/max_brightness"_s, "1");
        QVERIFY(Hardware::keyLights().isEmpty());
        put(u"leds/tpacpi::kbd_backlight/brightness"_s, "1");
        put(u"leds/tpacpi::kbd_backlight/max_brightness"_s, "2");
        put(u"leds/broken::kbd_backlight/max_brightness"_s, "0");
        const auto k = Hardware::keyLights();
        QCOMPARE(k.size(), 1);
        QCOMPARE(k[0].name, u"tpacpi::kbd_backlight"_s);
        QVERIFY(k[0].level == 1 && k[0].max == 2);
    }
    void networkManager()
    {
        // Wi-Fi switched off: "unavailable", and it has to be possible to switch it on again
        Hardware::Network n = Hardware::network(u"wifi:unavailable:\nloopback:unmanaged:\n"_s);
        QVERIFY(n.wifi && !n.ethernet && n.ssid.isEmpty());
        n = Hardware::network(u"ethernet:connected:Wired connection 1\n"_s);
        QVERIFY(!n.wifi && n.ethernet);
        n = Hardware::network(u"wifi:connected:Cafe\\: upstairs\nethernet:unavailable:\n"_s);
        QCOMPARE(n.ssid, u"Cafe: upstairs"_s);
        QVERIFY(!Hardware::network(u"wifi:unmanaged:\n"_s).wifi);
    }
};

QTEST_GUILESS_MAIN(TstHardware)
#include "tst_hardware.moc"
