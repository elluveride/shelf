#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Wi-Fi for the Setup Assistant through NetworkManager's nmcli (the same tool System Settings' Wi-Fi pane uses):
// device state (wired link?), the network list, and joining a network with a password.
// SHELF_NMCLI overrides the program (tests); without nmcli everything reports unavailable.
class NetworkSetup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool wired READ wired NOTIFY changed)
    Q_PROPERTY(bool hasWifi READ hasWifi NOTIFY changed)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)   // only on a real change: QML rebuilds the rows
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)          // joining a network
    Q_PROPERTY(QString joining READ joining NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit NetworkSetup(QObject *parent = nullptr);

    // nmcli -t field split: ':' separates, '\:' and '\\' are escapes
    static QStringList splitTerse(const QString &line);
    // `nmcli -t -f DEVICE,TYPE,STATE dev` -> {wired: an ethernet device is connected, wifi: a Wi-Fi device exists}
    static QVariantMap parseDevices(const QString &out);
    // `nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list` -> [{ssid, signal, secure, enterprise, active}],
    // one row per SSID (strongest), hidden networks dropped, active first, then by signal
    static QVariantList parseWifiList(const QString &out);

    bool available() const { return !m_program.isEmpty(); }
    bool wired() const { return m_wired; }
    bool hasWifi() const { return m_hasWifi; }
    QVariantList networks() const { return m_networks; }
    bool scanning() const { return m_pending > 0; }
    bool busy() const { return !m_joining.isEmpty(); }
    QString joining() const { return m_joining; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void connectTo(const QString &ssid, const QString &password);

Q_SIGNALS:
    void changed();
    void networksChanged();
    void connectFinished(bool ok, const QString &message);

private:
    void run(const QStringList &args, std::function<void(int, const QString &, const QString &)> done);
    QString m_program;
    bool m_wired = false;
    bool m_hasWifi = false;
    QVariantList m_networks;
    int m_pending = 0;
    QString m_joining;
    QString m_error;
};
