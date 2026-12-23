#pragma once
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QQmlEngine>

// The menu bar's stop button: a screen recording is running while something owns org.shelf.Recorder (shelf-screenshot).
class Recording : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
public:
    explicit Recording(QObject *parent = nullptr) : QObject(parent)
    {
        auto *w = new QDBusServiceWatcher(name(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) { set(!owner.isEmpty()); });
        if (auto *bus = QDBusConnection::sessionBus().interface())
            m_active = bus->isServiceRegistered(name());
    }
    bool active() const { return m_active; }
    Q_INVOKABLE void stop() const
    {
        auto m = QDBusMessage::createMethodCall(name(), QStringLiteral("/Recorder"), name(), QStringLiteral("Stop"));
        m.setAutoStartService(false);
        QDBusConnection::sessionBus().asyncCall(m);
    }

Q_SIGNALS:
    void activeChanged();

private:
    static QString name() { return QStringLiteral("org.shelf.Recorder"); }
    void set(bool on)
    {
        if (on == m_active)
            return;
        m_active = on;
        Q_EMIT activeChanged();
    }
    bool m_active = false;
};
