#pragma once
#include <QDBusConnection>
#include <QObject>
#include <QQmlEngine>

// General > Date & Time > "Set time and date automatically": systemd's timedated. Changing it asks for an administrator's
// password in Shelf's own dialog (polkit), like the lock on a Mac; Settings never sees the password.
class NetworkTime : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)   // there is a service that sets the clock
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)             // the password is being asked for
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    explicit NetworkTime(QObject *parent = nullptr) : NetworkTime(QDBusConnection::systemBus(), parent) {}
    NetworkTime(const QDBusConnection &bus, QObject *parent);   // tests
    bool available() const { return m_can; }
    bool on() const { return m_on; }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE void set(bool on);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void refresh();

private:
    QDBusConnection m_bus;
    bool m_can = false, m_on = false, m_busy = false;
    QString m_problem;
};
