#include "widgetsources.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSharedPointer>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {
const QString upowerService = u"org.freedesktop.UPower"_s;
const QString upowerPath = u"/org/freedesktop/UPower"_s;
const QString upowerIface = u"org.freedesktop.UPower"_s;
const QString deviceIface = u"org.freedesktop.UPower.Device"_s;
} // namespace

// ---------------------------------------------------------------- BatteryDevices

BatteryDevices::BatteryDevices(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &BatteryDevices::refresh);
}

BatteryDevices *BatteryDevices::create(QQmlEngine *, QJSEngine *)
{
    static BatteryDevices *instance = new BatteryDevices(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

// UPower's UpDeviceKind values (up-types.h)
QString BatteryDevices::glyphForType(uint type, bool powerSupply)
{
    switch (type) {
    case 2: return powerSupply ? u"laptopcomputer"_s : u"battery.100"_s;   // battery
    case 5: return u"computermouse"_s;
    case 6: return u"keyboard"_s;
    case 8: return u"iphone"_s;                                   // phone
    case 10: return u"ipad"_s;                                    // tablet
    case 12: return u"gamecontroller"_s;
    case 13: return u"pencil.tip.crop.circle"_s;                  // pen
    case 14: return u"rectangle"_s;                               // touchpad
    case 17: case 19: case 21: return u"headphones"_s;            // headset, headphones, other audio
    case 18: return u"hifispeaker"_s;                             // speakers
    }
    return u"battery.100"_s;
}

QVariantMap BatteryDevices::deviceFromProperties(const QVariantMap &p)
{
    const uint type = p.value(u"Type"_s).toUInt();
    const bool powerSupply = p.value(u"PowerSupply"_s).toBool();
    if (type == 0 || type == 1)   // unknown, line power
        return {};
    if (type == 2 && !p.value(u"IsPresent"_s, true).toBool())
        return {};
    const uint state = p.value(u"State"_s).toUInt();
    const double pct = p.value(u"Percentage"_s).toDouble();
    // peripherals that only report a coarse level (BatteryLevel) still have a Percentage; 0 + unknown = no data
    if (pct <= 0 && state == 0)
        return {};
    QString name = p.value(u"Model"_s).toString().trimmed();
    if (name.isEmpty())
        name = type == 2 && powerSupply ? u"This Computer"_s : p.value(u"Vendor"_s).toString().trimmed();
    if (name.isEmpty())
        name = u"Device"_s;
    return {{u"name"_s, name}, {u"glyph"_s, glyphForType(type, powerSupply)},
            {u"percent"_s, int(std::lround(std::clamp(pct, 0.0, 100.0)))},
            {u"charging"_s, state == 1 || state == 5}, {u"full"_s, state == 4},
            {u"internal"_s, type == 2 && powerSupply}};
}

void BatteryDevices::sortDevices(QVariantList &devices)
{
    std::stable_sort(devices.begin(), devices.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value(u"internal"_s).toBool() != y.value(u"internal"_s).toBool())
            return x.value(u"internal"_s).toBool();
        return x.value(u"name"_s).toString().localeAwareCompare(y.value(u"name"_s).toString()) < 0;
    });
}

void BatteryDevices::acquire()
{
    if (m_users++ == 0) {
        if (!m_connected) {
            QDBusConnection bus = QDBusConnection::systemBus();
            bus.connect(upowerService, upowerPath, upowerIface, u"DeviceAdded"_s, this, SLOT(deviceListChanged()));
            bus.connect(upowerService, upowerPath, upowerIface, u"DeviceRemoved"_s, this, SLOT(deviceListChanged()));
            m_connected = true;
        }
        refresh();
        m_timer.start();
    }
}

void BatteryDevices::release()
{
    if (m_users > 0 && --m_users == 0)
        m_timer.stop();
}

void BatteryDevices::setPhone(const QVariantMap &row)
{
    if (row == m_phone)
        return;
    m_phone = row;
    Q_EMIT changed();
}

void BatteryDevices::deviceListChanged()
{
    refresh();
}

void BatteryDevices::refresh()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (m_busy || !bus.isConnected())
        return;
    m_busy = true;
    auto msg = QDBusMessage::createMethodCall(upowerService, upowerPath, upowerIface, u"EnumerateDevices"_s);
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(msg, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        QDBusPendingReply<QList<QDBusObjectPath>> reply = *w;
        if (reply.isError()) {
            m_busy = false;
            if (m_available || !m_devices.isEmpty()) {
                m_available = false;
                m_devices.clear();
                Q_EMIT changed();
            }
            return;
        }
        const QList<QDBusObjectPath> paths = reply.value();
        struct Pending { QVariantList rows; int left = 0; };
        auto pending = QSharedPointer<Pending>::create();
        pending->left = int(paths.size());
        const auto finish = [this, pending] {
            sortDevices(pending->rows);
            m_busy = false;
            m_available = true;
            m_devices = pending->rows;
            Q_EMIT changed();
        };
        if (paths.isEmpty()) {
            finish();
            return;
        }
        for (const QDBusObjectPath &p : paths) {
            auto get = QDBusMessage::createMethodCall(upowerService, p.path(), u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
            get << deviceIface;
            auto *gw = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get, 5000), this);
            connect(gw, &QDBusPendingCallWatcher::finished, this, [pending, gw, finish] {
                gw->deleteLater();
                QDBusPendingReply<QVariantMap> r = *gw;
                if (!r.isError()) {
                    const QVariantMap row = deviceFromProperties(r.value());
                    if (!row.isEmpty())
                        pending->rows.append(row);
                }
                if (--pending->left == 0)
                    finish();
            });
        }
    });
}

// ---------------------------------------------------------------- PhotoLibrary

PhotoLibrary::PhotoLibrary(QObject *parent)
    : PhotoLibrary(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), parent)
{
}

PhotoLibrary::PhotoLibrary(const QString &folder, QObject *parent)
    : QObject(parent), m_folder(folder)
{
    m_timer.setInterval(60 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { rescan(); });
}

PhotoLibrary *PhotoLibrary::create(QQmlEngine *, QJSEngine *)
{
    static PhotoLibrary *instance = new PhotoLibrary(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

bool PhotoLibrary::isPhoto(const QString &fileName)
{
    static const QStringList exts{u"jpg"_s, u"jpeg"_s, u"png"_s, u"webp"_s, u"avif"_s, u"heic"_s, u"tif"_s, u"tiff"_s};
    if (fileName.startsWith(u'.'))
        return false;
    return exts.contains(QFileInfo(fileName).suffix().toLower());
}

QStringList PhotoLibrary::scan(const QString &folder, int maxDepth, int limit)
{
    QStringList out;
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return out;
    const QString root = QDir(folder).absolutePath();
    QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext() && out.size() < limit) {
        const QString path = it.next();
        const QString rel = path.mid(root.size() + 1);
        if (rel.count(u'/') > maxDepth || rel.contains(u"/."_s) || rel.startsWith(u'.'))
            continue;
        if (isPhoto(it.fileName()))
            out.append(path);
    }
    out.sort();
    return out;
}

QUrl PhotoLibrary::photo(int slot) const
{
    if (m_files.isEmpty())
        return {};
    // a new photo every hour; mix in the slot so two widgets show different ones
    const quint64 hour = quint64(QDateTime::currentSecsSinceEpoch() / 3600);
    const quint64 h = (hour * 2654435761u + quint64(slot) * 40503u) ^ (hour >> 7);
    return QUrl::fromLocalFile(m_files.at(int(h % quint64(m_files.size()))));
}

void PhotoLibrary::acquire()
{
    if (m_users++ == 0) {
        rescan();
        m_timer.start();
    }
}

void PhotoLibrary::release()
{
    if (m_users > 0 && --m_users == 0)
        m_timer.stop();
}

void PhotoLibrary::rescan()
{
    m_files = scan(m_folder);
    ++m_epoch;
    Q_EMIT changed();
}
