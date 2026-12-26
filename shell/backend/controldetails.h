#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <functional>

class WifiJoin;

// Control Center module details (IDEA.md 5.5): the Wi-Fi network list and the Sound output list that open from
// their Control Center tiles (Bluetooth's devices come from the Bluetooth singleton, BlueZ over D-Bus). Lists are
// read with nmcli / pactl only while a detail view is open. Actions: choosing the sound output (pactl
// set-default-sink) and joining a Wi-Fi network (WifiJoin: NetworkManager D-Bus, inline password like macOS).
class ControlDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString open READ open WRITE setOpen NOTIFY openChanged)   // "", "wifi", "bluetooth", "focus", "sound", "nowplaying"
    Q_PROPERTY(QVariantList wifiNetworks READ wifiNetworks NOTIFY listsChanged)       // [{ssid, signal, secure, active, known, enterprise}]
    // the secured network whose inline password field is open ("" = none); cleared when the detail closes
    Q_PROPERTY(QString passwordSsid READ passwordSsid WRITE setPasswordSsid NOTIFY joinChanged)
    Q_PROPERTY(QString joiningSsid READ joiningSsid NOTIFY joinChanged)   // join sent, not connected yet
    Q_PROPERTY(QString joinError READ joinError NOTIFY joinChanged)       // the last join's problem ("" = none)
    Q_PROPERTY(QString joinErrorSsid READ joinErrorSsid NOTIFY joinChanged)   // ... and the network it is about
    Q_PROPERTY(QVariantList audioOutputs READ audioOutputs NOTIFY listsChanged)       // [{name, description, isDefault, kind}]
    Q_PROPERTY(bool loading READ loading NOTIFY listsChanged)

public:
    explicit ControlDetails(QObject *parent = nullptr);
    QString open() const { return m_open; }
    void setOpen(const QString &which);
    QVariantList wifiNetworks() const { return m_wifi; }
    QString passwordSsid() const { return m_passwordSsid; }
    void setPasswordSsid(const QString &ssid);
    QString joiningSsid() const { return m_joiningSsid; }
    QString joinError() const { return m_joinError; }
    QString joinErrorSsid() const { return m_joinErrorSsid; }
    QVariantList audioOutputs() const { return m_outputs; }
    bool loading() const { return m_loading; }

    Q_INVOKABLE void setDefaultOutput(const QString &sinkName);
    // a row was clicked: saved / open networks join at once, a new secured one opens its password field
    Q_INVOKABLE void chooseWifi(const QString &ssid);
    Q_INVOKABLE void joinWifi(const QString &ssid, const QString &password);
    // WifiJoin's result code -> the line under the password field ("" = nothing to say)
    static QString joinErrorText(const QString &code, const QString &message);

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
    // `pactl -f json list sinks` + the default sink's name
    static QVariantList parseSinks(const QByteArray &json, const QString &defaultSink);

Q_SIGNALS:
    void openChanged();
    void listsChanged();
    void joinChanged();
    // NetworkManager asks for a saved network's password: Control Center must get out of the alert's way
    void passwordAlertExpected();

private:
    void refresh();
    void run(const QString &program, const QStringList &args, std::function<void(bool ok, const QString &out)> done);
    QString m_open;
    QTimer m_poll;
    QSet<QString> m_running;
    QVariantList m_wifi, m_outputs;
    bool m_loading = false;
    WifiJoin *m_join = nullptr;
    QString m_passwordSsid, m_joiningSsid, m_joinError, m_joinErrorSsid;
};
