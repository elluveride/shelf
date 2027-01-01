// Sampler: owns every /proc read for the window. One sample() pass reads the process table and the system
// counters, turns counter deltas into rates/percentages with the pure helpers in proc_metrics.h, and keeps the
// short histories the summary graphs draw. Nothing here is estimated: a value that cannot be read is absent.
#pragma once

#include "appindex.h"
#include "gpuclients.h"
#include "gpumemory.h"
#include "power.h"
#include "proc_metrics.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>
#include <optional>
#include <vector>

struct ProcessRow {
    qint64 pid{}, ppid{}, pgrp{};
    quint32 uid{};
    QString name;      // an app's own process: the app's name. Else comm, or the executable name when comm was cut to 15 bytes
    QString program;   // always the latter
    QString kind;      // "x86_64", "Flatpak", ... (appindex.h); "" = not ours to read
    ProcessIdentity app;
    quint64 startTicks{};     // with the pid it names one process for good
    char state = '?';
    QString user;   // getpwuid name, or the numeric UID when there is no passwd entry
    double cpuPercent = -1;   // % of one core over the last interval; -1 until two samples exist
    double cpuSeconds{};      // utime + stime
    int threads{};
    quint64 memoryBytes{};    // resident set size
    quint64 privateBytes{}, sharedBytes{}, swapBytes{}, virtualBytes{};
    quint64 minorFaults{}, majorFaults{};
    std::optional<GpuClients::Use> gpu;   // empty: no number for this process. Its parts may be missing too
    std::optional<IoCounters> io;   // /proc/<pid>/io (own processes, or everything as root)
};

struct InterfaceRow {
    QString name;
    IoCounters totals;
    std::optional<IoRates> rate;
};

struct SystemSnapshot {
    std::optional<CpuSplit> cpu;
    int threads{};
    int processes{};
    std::optional<MemorySummary> memory;
    std::optional<double> memoryPressure;   // PSI "some avg10", %
    int memoryLevel = 0;                    // pressureLevel(): green, yellow, red
    std::vector<CpuSplit> cores;            // in the order of Sampler::coreNumbers()
    bool diskAvailable = false;
    IoCounters disk;                        // whole physical disks since boot
    std::optional<IoRates> diskRate;
    bool netAvailable = false;
    IoCounters net;                         // all interfaces except loopback since boot
    std::optional<IoRates> netRate;
    std::optional<GpuMemory::Reading> gpuMemory;
    std::optional<Battery> battery;
    bool gpuPerProcess = false;             // the driver says what each program uses
};

class Sampler : public QObject
{
    Q_OBJECT
public:
    // MemoryPressure is the share of the memory that is in use, MemoryLevel its colour. Ops: requests and packets a second
    enum class Series { CpuSystem, CpuUser, MemoryPressure, MemoryLevel, DiskRead, DiskWrite, DiskReadOps, DiskWriteOps, NetIn, NetOut, NetInOps, NetOutOps,
                        GpuMemory, GpuLoad, BatteryCharge, Last = BatteryCharge };
    static constexpr int kHistory = 120;

    explicit Sampler(const QString &procRoot = QStringLiteral("/proc"), QObject *parent = nullptr);
    ~Sampler() override;

    void sample();                // one synchronous pass, emits updated()
    void start(int intervalMs);   // sample now, again shortly (first CPU deltas), then every intervalMs
    void setInterval(int intervalMs);
    int interval() const { return m_timer.interval(); }

    const std::vector<ProcessRow> &processes() const { return m_rows; }
    std::optional<ProcessRow> process(qint64 pid) const;
    const std::vector<InterfaceRow> &interfaces() const { return m_interfaces; }
    const SystemSnapshot &system() const { return m_system; }
    const History &history(Series s) const;
    const std::vector<int> &coreNumbers() const { return m_coreNumbers; }
    const History &coreHistory(size_t core, bool system) const { return system ? m_coreSystem[core] : m_coreUser[core]; }
    void clearCpuHistory();
    QStringList commandLine(qint64 pid) const;
    quint64 contextSwitches(qint64 pid) const;   // of all its threads: read when the inspector asks

    static QString userName(quint32 uid);
    void watchGpu(bool on) { m_gpuWatched = on; }   // GPU History is open: i915 and xe are worth the reading
    void wantGpuUse(bool on) { m_gpuUseWanted = on; }   // a column or a filter shows it

Q_SIGNALS:
    void updated();

private:
    QByteArray readFile(const QString &relative) const;
    QByteArray readProc(qint64 pid, const char *file) const;   // into a buffer that the next call uses again
    void look(qint64 pid, const ProcMetrics &m, bool mine, ProcessFacts &facts) const;
    void sampleProcesses(quint64 ticksPerCpu, qint64 nowMs);
    void sampleCores(const QByteArray &stat);
    void sampleSystem(double seconds);
    History &series(Series s) { return m_history[size_t(s)]; }

    struct Known { ProcMetrics metrics; ProcessFacts facts; QString program; bool seen = false; };

    QString m_root;
    int m_rootFd = -1;
    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastMs = -1, m_appsCheckedMs = -1;
    quint64 m_pageSize;
    int m_cpus = 1;
    std::optional<CpuTimes> m_lastCpu;
    std::map<int, CpuTimes> m_lastCores;
    std::vector<int> m_coreNumbers;
    std::vector<History> m_coreSystem, m_coreUser;
    QHash<qint64, Known> m_known;
    QHash<qint64, ProcessIdentity> m_identities;
    std::unique_ptr<AppIndex> m_apps;
    GpuClients m_gpuClients;
    IoMap m_lastNet;
    std::optional<IoCounters> m_lastDisk, m_lastNetTotal;
    std::vector<ProcessRow> m_rows;
    std::vector<InterfaceRow> m_interfaces;
    SystemSnapshot m_system;
    GpuMemory m_gpu;
    bool m_gpuWatched = false, m_gpuUseWanted = false;
    int m_noBattery = 0;
    std::vector<History> m_history;
    mutable QHash<quint32, QString> m_users;
    mutable QByteArray m_buffer;
};
