#pragma once
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <functional>

class CommandRunner;

// Settings > Network > VPN: NetworkManager's VPN and WireGuard connections. Idle until a pane sets `active`. A password is asked for by
// shelf-net-agent when NetworkManager wants one; it never passes through here. Keys in a WireGuard file go from the file to NetworkManager
// and are kept there (root's files); nothing of a file is logged or stored by Shelf, and no message quotes one.
class Vpn : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool serviceRunning READ serviceRunning NOTIFY changed)
    Q_PROPERTY(QVariantList connections READ connections NOTIFY changed)   // [{path, name, kind, state: off|connecting|on, error}]
    Q_PROPERTY(QString summary READ summary NOTIFY changed)                // the Network pane's row
    Q_PROPERTY(bool busy READ busy NOTIFY importChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY importChanged)          // why the last import failed
    Q_PROPERTY(bool openVpn READ openVpn NOTIFY changed)                   // NetworkManager's OpenVPN plugin is installed
public:
    using Settings = QMap<QString, QVariantMap>;
    explicit Vpn(QObject *parent = nullptr);
    Vpn(const QDBusConnection &bus, CommandRunner *runner, const QStringList &pluginDirs, QObject *parent);   // tests

    bool active() const { return m_active; }
    void setActive(bool on);
    bool serviceRunning() const { return m_running; }
    QVariantList connections() const;
    QString summary() const;
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    bool openVpn() const;

    Q_INVOKABLE void connectTo(const QString &path);
    Q_INVOKABLE void disconnectFrom(const QString &path);
    Q_INVOKABLE void remove(const QString &path);
    Q_INVOKABLE void importFile(const QUrl &file);
    Q_INVOKABLE void clearProblem() { setProblem({}); }

Q_SIGNALS:
    void activeChanged();
    void changed();
    void importChanged();
    void imported(const QString &name);

private Q_SLOTS:
    void soon() { m_soon.start(); }
    void activeStateChanged(uint state, uint reason, const QDBusMessage &message);

private:
    struct Entry { QString name, kind, state = QStringLiteral("off"), activePath, error; };
    void refresh();
    void setProblem(const QString &p);
    void finishImport(const QString &problem, const QString &name);
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, const std::function<void(const QDBusMessage &)> &done);
    static QString reasonText(uint reason);

    QDBusConnection m_bus;
    CommandRunner *m_runner;
    QStringList m_pluginDirs;
    QTimer m_soon;
    QMap<QString, Entry> m_entries;   // by settings path
    QMap<QString, QString> m_errors;
    QString m_problem;
    bool m_active = false, m_running = false, m_busy = false, m_subscribed = false;
    int m_round = 0;
};
