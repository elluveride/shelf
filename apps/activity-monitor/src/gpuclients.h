// What each process uses of the graphics card, from the numbers a driver writes into /proc/<pid>/fdinfo (drm-engine-*, drm-cycles-*).
// Only this user's programs can be read. nouveau and NVIDIA's own driver write none: supported() is then false and nothing is scanned.
#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include <optional>

class GpuClients
{
public:
    struct Use {
        std::optional<double> percent;   // of the busiest engine, since the last reading
        std::optional<double> seconds;   // all engines together since the program opened the card; xe counts cycles, which are no time
    };
    explicit GpuClients(const QString &proc = QStringLiteral("/proc"), const QString &dev = QStringLiteral("/dev"), const QString &sys = QStringLiteral("/sys"));
    bool supported();   // does the card's driver tell? Asked until a card that is awake has answered
    void start(qint64 now);                     // a new round, in ms
    std::optional<Use> read(qint64 pid);        // empty: the process doesn't use the card (or isn't ours)
    void finish();                              // forgets the processes that are gone

private:
    struct Client { QHash<QByteArray, quint64> busy, total; };
    struct Process { QList<QByteArray> fds; int rounds = 0; QHash<QByteArray, Client> clients; qint64 at = -1; bool seen = false; };
    QList<QByteArray> cardFds(qint64 pid) const;

    QString m_proc, m_dev, m_sys;
    std::optional<bool> m_supported;
    bool m_saysNothingWhenIdle = false;   // amdgpu leaves out the engines that were never used
    qint64 m_now = 0, m_asked = -1;
    QHash<qint64, Process> m_processes;
};
