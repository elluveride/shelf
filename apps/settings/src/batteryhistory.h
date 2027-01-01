#pragma once
#include <QDBusConnection>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Battery > Last 24 Hours, Last 10 Days: what UPower wrote down about the computer's own batteries (GetHistory "charge").
class BatteryHistory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // 96 quarters of an hour, the oldest first: {level: 0..100 or -1 = nothing is known, charging}
    Q_PROPERTY(QVariantList levels READ levels NOTIFY changed)
    // 10 days, today last: {date, used: percent of a full battery taken out, -1 = nothing is known}
    Q_PROPERTY(QVariantList days READ days NOTIFY changed)
    Q_PROPERTY(QDateTime end READ end NOTIFY changed)          // where the 24 hours end
    Q_PROPERTY(bool known READ known NOTIFY changed)           // there is anything to draw
    Q_PROPERTY(bool asked READ asked NOTIFY changed)           // UPower has answered (or isn't there)

public:
    static constexpr int kQuarters = 96, kDays = 10;
    struct Point { qint64 at; double percent; uint state; };   // UPower's: seconds, state 0 unknown, 1 charging, 2 discharging, 4 full
    struct Level { double percent = -1; bool charging = false; };

    explicit BatteryHistory(QObject *parent = nullptr) : BatteryHistory(QDBusConnection::systemBus(), parent) {}
    BatteryHistory(const QDBusConnection &bus, QObject *parent);   // tests

    static QList<Level> levelsOf(QList<Point> points, qint64 end);
    static QList<double> usedOf(QList<Point> points, const QDate &today);

    QVariantList levels() const { return m_levels; }
    QVariantList days() const { return m_days; }
    QDateTime end() const { return m_end; }
    bool known() const { return m_known; }
    bool asked() const { return m_asked; }
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    void device(const QString &path);
    void answered();
    void work();
    QDBusConnection m_bus;
    QList<QList<Point>> m_batteries;
    QVariantList m_levels, m_days;
    QDateTime m_end;
    int m_open = 0;
    bool m_known = false, m_asked = false;
};
