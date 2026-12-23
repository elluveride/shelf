#pragma once
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

class NetRequest;
class QDBusServiceWatcher;

// NetworkManager secret agent (org.freedesktop.NetworkManager.SecretAgent at
// /org/freedesktop/NetworkManager/SecretAgent, registered with NM's AgentManager as "org.shelf.netagent"): when
// NM needs a Wi-Fi password (a saved network's changed key, a join without one), 802.1X credentials or a VPN
// password and may ask the user, a Golden Gate alert asks (plasma-nm's KDE dialog in Plasma). Secrets are
// handed to NM, which stores them in the connection the system way; the agent keeps none itself (Save/Delete
// are no-ops, requests without ALLOW_INTERACTION get NoSecrets).
class NmSecretAgent : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.NetworkManager.SecretAgent")
public:
    using Settings = QMap<QString, QVariantMap>;
    explicit NmSecretAgent(const QDBusConnection &bus, QObject *parent = nullptr);
    bool start();   // export the object, register now and whenever NetworkManager (re)appears
    bool registered() const { return m_registered; }

    // NM's GetSecrets flags
    enum : uint { AllowInteraction = 0x1, RequestNew = 0x2, UserRequested = 0x4 };
    // the alert for this request (nullptr = a setting this agent can't ask for)
    static NetRequest *requestFor(const Settings &connection, const QString &setting, const QStringList &hints,
                                  uint flags, QObject *parent = nullptr);
    // what goes back to NM for the user's answer
    static Settings secretsFor(const Settings &connection, const QString &setting, const QStringList &hints,
                               const QString &user, const QString &password);

public Q_SLOTS:
    Q_SCRIPTABLE Settings GetSecrets(const Settings &connection, const QDBusObjectPath &path, const QString &setting,
                                     const QStringList &hints, uint flags);
    Q_SCRIPTABLE void CancelGetSecrets(const QDBusObjectPath &path, const QString &setting);
    Q_SCRIPTABLE void SaveSecrets(const Settings &connection, const QDBusObjectPath &path);
    Q_SCRIPTABLE void DeleteSecrets(const Settings &connection, const QDBusObjectPath &path);

Q_SIGNALS:
    void requested(NetRequest *request);
    void registeredChanged();

private:
    void registerWithNM();
    struct Pending {
        QDBusMessage message;
        QPointer<NetRequest> request;
    };
    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    QHash<QString, Pending> m_pending;   // path + '\n' + setting
    bool m_registered = false;
};
