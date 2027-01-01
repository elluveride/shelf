#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

// Data for the Batteries and Photos widgets. Both run only while a widget holds them (acquire/release).

// Batteries: this computer's battery and Bluetooth / wireless peripherals from UPower
// (org.freedesktop.UPower on the system bus). Devices: [{name, glyph, percent, charging, internal}], internal battery
// first, then by name. Refreshed on UPower's DeviceAdded/DeviceRemoved and every minute.
class BatteryDevices : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Batteries)
    QML_SINGLETON
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)   // UPower answered

public:
    explicit BatteryDevices(QObject *parent);
    static BatteryDevices *create(QQmlEngine *, QJSEngine *);
    // one UPower device's properties -> a widget row, or an empty map for devices the widget doesn't show
    // (line power, absent batteries, devices without a level)
    static QVariantMap deviceFromProperties(const QVariantMap &props);
    static QString glyphForType(uint type, bool powerSupply);
    static void sortDevices(QVariantList &devices);

    QVariantList devices() const { return m_phone.isEmpty() ? m_devices : m_devices + QVariantList{m_phone}; }
    void setPhone(const QVariantMap &row);   // the connected phone (PhoneState::battery), last in the list
    bool available() const { return m_available; }
    Q_INVOKABLE void acquire();
    Q_INVOKABLE void release();
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void deviceListChanged();

private:
    QTimer m_timer;
    int m_users = 0;
    bool m_available = false;
    bool m_busy = false;
    bool m_connected = false;
    QVariantList m_devices;
    QVariantMap m_phone;
};

// Photos: a featured photo from the XDG Pictures folder (recursive, a few levels deep), changing every hour like
// macOS's Photos widget. Rescanned on acquire and hourly.
class PhotoLibrary : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Photos)
    QML_SINGLETON
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    // bumps every hour so bound photo(...) calls re-evaluate
    Q_PROPERTY(int epoch READ epoch NOTIFY changed)

public:
    explicit PhotoLibrary(QObject *parent);
    PhotoLibrary(const QString &folder, QObject *parent);
    static PhotoLibrary *create(QQmlEngine *, QJSEngine *);
    static QStringList scan(const QString &folder, int maxDepth = 4, int limit = 2000);   // maxDepth = folders below
    static bool isPhoto(const QString &fileName);

    int count() const { return int(m_files.size()); }
    QString folder() const { return m_folder; }
    int epoch() const { return m_epoch; }
    // the photo for slot n (widgets pass their uid so two Photos widgets differ); "" when there are none
    Q_INVOKABLE QUrl photo(int slot) const;
    Q_INVOKABLE void acquire();
    Q_INVOKABLE void release();
    Q_INVOKABLE void rescan();

Q_SIGNALS:
    void changed();

private:
    QString m_folder;
    QStringList m_files;
    QTimer m_timer;
    int m_users = 0;
    int m_epoch = 0;
};
