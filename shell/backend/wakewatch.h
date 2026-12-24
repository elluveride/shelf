#pragma once
#include <QDBusConnection>
#include <QObject>

// Tells when the computer has woken from sleep (logind). QTimer and QElapsedTimer stand still while it sleeps, so whatever
// goes by the time of day is up to a whole period late afterwards: the weather half an hour, the appearance and the Focus
// schedule a minute. The clocks need none of this (WallClock runs on the wall clock).
class WakeWatch : public QObject
{
    Q_OBJECT
public:
    explicit WakeWatch(QDBusConnection bus = QDBusConnection::systemBus(), QObject *parent = nullptr)
        : QObject(parent)
    {
        bus.connect(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"), QStringLiteral("org.freedesktop.login1.Manager"),
                    QStringLiteral("PrepareForSleep"), this, SLOT(prepareForSleep(bool)));
    }

Q_SIGNALS:
    void woke();

private Q_SLOTS:
    void prepareForSleep(bool going)
    {
        if (!going)
            Q_EMIT woke();
    }
};
