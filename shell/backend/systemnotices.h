#pragma once
#include "diskspace.h"

#include <QDBusConnection>
#include <QHash>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>

#include <functional>

class NotificationsModel;

// The computer's own banners, from System Settings: disk almost full, low battery, background items added. A click on one, or on
// its button, opens the pane that belongs to it.
class SystemNotices : public QObject
{
    Q_OBJECT
public:
    explicit SystemNotices(NotificationsModel *notes, QObject *parent = nullptr);
    void diskAlmostFull();
    void diskFine();
    void lowBattery();
    void batteryFine();
    void backgroundItems(const QStringList &names);
    static QString backgroundText(const QStringList &names);

Q_SIGNALS:
    void openPane(const QString &pane);

private:
    void post(const QString &kind, const QString &title, const QString &body, const QString &pane, const QString &button, bool stays);
    void withdraw(const QString &kind);
    NotificationsModel *m_notes;
    QHash<QString, uint> m_ids;     // kind -> notification that is there
    QHash<uint, QString> m_panes;
};

// Looks at the start-up disk and the home folder's. Nothing tells when a disk fills up, so this one looks by the clock: two system
// calls and a few small files, every 5 minutes, every minute once it gets close. Says it once per level, again after a day while
// nothing has changed, and starts over when there is clearly room again.
class DiskWatch : public QObject
{
    Q_OBJECT
public:
    using Measure = std::function<QList<DiskSpace::Space>()>;
    DiskWatch(const QString &stateFile, Measure measure, QObject *parent = nullptr);
    static QList<DiskSpace::Space> disks();
    void look(qint64 now);
    void look();
    int interval() const { return m_timer.interval(); }

Q_SIGNALS:
    void almostFull();
    void fine();

private:
    QSettings m_state;
    Measure m_measure;
    QTimer m_timer;
};

// UPower says when the charge changes. A computer without a battery is asked once and never again.
class BatteryWatch : public QObject
{
    Q_OBJECT
public:
    explicit BatteryWatch(QDBusConnection bus, QObject *parent = nullptr);
    bool watching() const { return m_watching; }

Q_SIGNALS:
    void low();
    void fine();

private Q_SLOTS:
    void ask();
    void propertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &gone);

private:
    void take(const QVariantMap &p);
    QDBusConnection m_bus;
    double m_percent = 100;
    uint m_state = 0;
    bool m_watching = false, m_said = false;
};
