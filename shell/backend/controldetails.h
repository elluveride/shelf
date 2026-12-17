#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <functional>

// Control Center module details (IDEA.md 5.5): the Wi-Fi network list, Bluetooth devices and the Sound output
// list that open from their Control Center tiles. Lists are read with nmcli / bluetoothctl / pactl only while a
// detail view is open; the one action here is choosing the sound output (pactl set-default-sink).
class ControlDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString open READ open WRITE setOpen NOTIFY openChanged)   // "", "wifi", "bluetooth", "sound"
    Q_PROPERTY(QVariantList wifiNetworks READ wifiNetworks NOTIFY listsChanged)       // [{ssid, signal, secure, active, known}]
    Q_PROPERTY(QVariantList bluetoothDevices READ bluetoothDevices NOTIFY listsChanged) // [{name, address, connected}]
    Q_PROPERTY(bool bluetoothAvailable READ bluetoothAvailable NOTIFY listsChanged)
    Q_PROPERTY(QVariantList audioOutputs READ audioOutputs NOTIFY listsChanged)       // [{name, description, isDefault, kind}]
    Q_PROPERTY(bool loading READ loading NOTIFY listsChanged)

public:
    explicit ControlDetails(QObject *parent = nullptr);
    QString open() const { return m_open; }
    void setOpen(const QString &which);
    QVariantList wifiNetworks() const { return m_wifi; }
    QVariantList bluetoothDevices() const { return m_bt; }
    bool bluetoothAvailable() const { return m_btAvailable; }
    QVariantList audioOutputs() const { return m_outputs; }
    bool loading() const { return m_loading; }

    Q_INVOKABLE void setDefaultOutput(const QString &sinkName);

    // Bluetooth can be used at all: an adapter in /sys/class/bluetooth and bluetoothd (org.bluez) running on the
    // system bus. Checked before any bluetoothctl call: without bluetoothd it waits for the daemon until killed
    // (5 s per poll). SHELF_BLUETOOTH_SYSFS overrides the sysfs dir (tests).
    static bool bluetoothPresent();

    // parsers, public for tests
    // `nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list` (':' escaped as "\:"), known = saved connection names:
    // one row per SSID (strongest), hidden networks dropped, connected first, then known, then by signal
    static QVariantList parseWifi(const QString &nmcli, const QStringList &known);
    // `nmcli -t -f NAME,TYPE connection show`: the names of saved Wi-Fi profiles
    static QStringList parseKnownWifi(const QString &nmcli);
    // `bluetoothctl devices` + `bluetoothctl devices Connected` ("Device AA:BB:.. Name")
    static QVariantList parseBluetooth(const QString &devices, const QString &connected);
    // `pactl -f json list sinks` + the default sink's name
    static QVariantList parseSinks(const QByteArray &json, const QString &defaultSink);

Q_SIGNALS:
    void openChanged();
    void listsChanged();

private:
    void refresh();
    void run(const QString &program, const QStringList &args, std::function<void(bool ok, const QString &out)> done);
    QString m_open;
    QTimer m_poll;
    QSet<QString> m_running;
    QVariantList m_wifi, m_bt, m_outputs;
    bool m_btAvailable = false;
    bool m_loading = false;
};
