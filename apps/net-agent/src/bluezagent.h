#pragma once
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QPointer>

#include <functional>

class NetRequest;
class QDBusServiceWatcher;

// BlueZ pairing agent (org.bluez.Agent1 at /org/shelf/bluez/agent, capability KeyboardDisplay, requested as the
// default agent): numeric comparison ("Is this code shown on “AirPods”? 123456" Pair/Cancel), PIN / passkey
// entry, displaying a code to type on a keyboard, and pairing/service authorisation from unpaired devices, all as
// Golden Gate alerts (bluedevil's KDE dialogs in Plasma). Registers whenever org.bluez appears.
class BluezAgent : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
public:
    explicit BluezAgent(const QDBusConnection &bus, QObject *parent = nullptr);
    bool start();
    bool registered() const { return m_registered; }

public Q_SLOTS:
    Q_SCRIPTABLE void Release();
    Q_SCRIPTABLE QString RequestPinCode(const QDBusObjectPath &device);
    Q_SCRIPTABLE void DisplayPinCode(const QDBusObjectPath &device, const QString &pincode);
    Q_SCRIPTABLE uint RequestPasskey(const QDBusObjectPath &device);
    Q_SCRIPTABLE void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    Q_SCRIPTABLE void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    Q_SCRIPTABLE void RequestAuthorization(const QDBusObjectPath &device);
    Q_SCRIPTABLE void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    Q_SCRIPTABLE void Cancel();

Q_SIGNALS:
    void requested(NetRequest *request);
    void registeredChanged();

private:
    void registerWithBluez();
    QString deviceName(const QDBusObjectPath &device) const;
    bool deviceFlag(const QDBusObjectPath &device, const QString &prop) const;
    // show `req`; accepted -> reply(answer(user, password)), rejected -> org.bluez.Error.Rejected
    void ask(NetRequest *req, std::function<QVariantList(const QString &password)> answer);
    void dropCurrent(const QString &error);
    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    QDBusMessage m_pending;        // the Agent1 call waiting for the user (BlueZ runs one pairing at a time)
    QPointer<NetRequest> m_request;
    QString m_displayDevice;       // DisplayPasskey repeats while the user types: one alert per device
    bool m_registered = false;
};
