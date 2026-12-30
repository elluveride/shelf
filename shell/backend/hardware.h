#pragma once
#include <QDir>
#include <QFile>
#include <QString>
#include <QStringList>

#include <cmath>

// What this computer has, read from the kernel (/sys). Shell and System Settings ask the same questions here.
// SHELF_SYS=<dir> stands in for /sys in tests.
namespace Hardware
{
inline QString sys()
{
    return qEnvironmentVariableIsSet("SHELF_SYS") ? qEnvironmentVariable("SHELF_SYS") : QStringLiteral("/sys");
}

inline QString text(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

inline QStringList entries(const QString &dir, const QStringList &names = {})
{
    return QDir(dir).entryList(names, QDir::Dirs | QDir::Files | QDir::System | QDir::NoDotAndDotDot);
}

// The computer's own batteries. Not every one is called BAT0 (CMB0, macsmc-battery), and a wireless mouse or keyboard has a
// "Battery" here too: its scope is "Device".
inline QStringList batteries(const QString &supplies = sys() + QStringLiteral("/class/power_supply"))
{
    QStringList out;
    for (const QString &e : entries(supplies)) {
        const QString dir = supplies + u'/' + e, type = text(dir + QStringLiteral("/type"));
        if ((type == u"Battery" || (type.isEmpty() && e.startsWith(u"BAT"))) && text(dir + QStringLiteral("/scope")) != u"Device"
            && text(dir + QStringLiteral("/present")) != u"0")
            out << dir;
    }
    return out;
}

struct Charge {
    bool present = false, charging = false;
    int percent = 0;
    QString state;   // the kernel's word: Charging, Discharging, Full, Not charging, Unknown
};

// All of them together: some laptops have two and empty one after the other
inline Charge charge(const QStringList &dirs = batteries())
{
    Charge c;
    double now = 0, full = 0, sum = 0;
    int n = 0;
    bool weighed = true;
    for (const QString &d : dirs) {
        bool ok = false;
        const int percent = text(d + QStringLiteral("/capacity")).toInt(&ok);
        if (!ok)
            continue;
        ++n;
        sum += percent;
        const double f = text(d + QStringLiteral("/energy_full")).toDouble();
        weighed = weighed && f > 0;
        full += f;
        now += f * percent / 100;
        const QString state = text(d + QStringLiteral("/status"));
        // one that is being emptied or filled says more than one that rests
        if (c.state.isEmpty() || state == u"Discharging" || (state == u"Charging" && c.state != u"Discharging"))
            c.state = state;
    }
    c.present = n > 0;
    if (n)
        c.percent = int(std::lround(weighed ? 100 * now / full : sum / n));
    c.charging = c.present && c.state != u"Discharging";
    return c;
}

inline bool hasWifi()
{
    const QString net = sys() + QStringLiteral("/class/net/");
    for (const QString &e : entries(net))
        if (QFile::exists(net + e + QStringLiteral("/phy80211")) || QFile::exists(net + e + QStringLiteral("/wireless")))
            return true;
    return false;
}

inline bool hasBluetooth()
{
    return !entries(sys() + QStringLiteral("/class/bluetooth"), {QStringLiteral("hci*")}).isEmpty();
}

// A touchpad moves the pointer (INPUT_PROP_POINTER), isn't touched on the picture (INPUT_PROP_DIRECT) and tells where the
// fingers are (ABS_MT_POSITION_X, 0x35)
inline bool hasTouchpad()
{
    const QString input = sys() + QStringLiteral("/class/input/");
    for (const QString &e : entries(input, {QStringLiteral("event*")})) {
        const quint64 props = text(input + e + QStringLiteral("/device/properties")).section(u' ', -1).toULongLong(nullptr, 16);
        const quint64 abs = text(input + e + QStringLiteral("/device/capabilities/abs")).section(u' ', -1).toULongLong(nullptr, 16);
        if ((props & 1) && !(props & 2) && (abs >> 0x35 & 1))
            return true;
    }
    return false;
}

// Lights under the keys: an LED called <maker>::kbd_backlight. The Caps Lock and Kana lamps are LEDs too and don't count.
struct KeyLight { QString name; int level = 0, max = 0; };
inline QList<KeyLight> keyLights()
{
    QList<KeyLight> out;
    const QString leds = sys() + QStringLiteral("/class/leds/");
    for (const QString &e : entries(leds, {QStringLiteral("*kbd_backlight*")})) {
        const KeyLight k{e, text(leds + e + QStringLiteral("/brightness")).toInt(), text(leds + e + QStringLiteral("/max_brightness")).toInt()};
        if (k.max > 0)
            out << k;
    }
    return out;
}

// `nmcli -t -f TYPE,STATE,CONNECTION device`. A Wi-Fi card is "unavailable" when Wi-Fi is switched off: still there, and the
// switch has to stay. "unmanaged": another program runs it, NetworkManager can't.
struct Network { bool wifi = false, ethernet = false; QString ssid; };
inline Network network(const QString &nmcli)
{
    Network n;
    for (const QString &line : nmcli.split(u'\n', Qt::SkipEmptyParts)) {
        const QString type = line.section(u':', 0, 0), state = line.section(u':', 1, 1);
        if (type == u"wifi" && state != u"unmanaged")
            n.wifi = true;
        if (state != u"connected")
            continue;
        if (type == u"wifi")
            n.ssid = line.section(u':', 2).replace(QStringLiteral("\\:"), QStringLiteral(":"));   // -t escapes it
        if (type == u"ethernet")
            n.ethernet = true;
    }
    return n;
}
}
