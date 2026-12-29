// Sampler: owns every /proc read for the window. One sample() pass reads the process table and the system
// counters, turns counter deltas into rates/percentages with the pure helpers in proc_metrics.h, and keeps the
// short histories the summary graphs draw. Nothing here is estimated: a value that cannot be read is absent.
#pragma once

#include "gpumemory.h"
#include "proc_metrics.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <optional>
#include <vector>

struct ProcessRow {
    qint64 pid{}, ppid{}, pgrp{};
    quint32 uid{};
    QString name;   // comm, or the executable name when comm was cut to 15 bytes
    QString user;   // getpwuid name, or the numeric UID when there is no passwd entry
    double cpuPercent = -1;   // % of one core over the last interval; -1 until two samples exist
    double cpuSeconds{};      // utime + stime
    int threads{};
    quint64 memoryBytes{};    // resident set size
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
    bool diskAvailable = false;
    IoCounters disk;                        // whole physical disks since boot
    std::optional<IoRates> diskRate;
    bool netAvailable = false;
    IoCounters net;                         // all interfaces except loopback since boot
    std::optional<IoRates> netRate;
    std::optional<GpuMemory::Reading> gpuMemory;
};

class Sampler : public QObject
{
    Q_OBJECT
public:
    enum class Series { CpuSystem, CpuUser, MemoryPressure, DiskRead, DiskWrite, NetIn, NetOut, GpuMemory, GpuLoad };
    static constexpr int kHistory = 120;

    explicit Sampler(const QString &procRoot = QStringLiteral("/proc"), QObject *parent = nullptr);

    void sample();                // one synchronous pass, emits updated()
    void start(int intervalMs);   // sample now, again shortly (first CPU deltas), then every intervalMs

    const std::vector<ProcessRow> &processes() const { return m_rows; }
    std::optional<ProcessRow> process(qint64 pid) const;
    const std::vector<InterfaceRow> &interfaces() const { return m_interfaces; }
    const SystemSnapshot &system() const { return m_system; }
    const History &history(Series s) const;
    QStringList commandLine(qint64 pid) const;

    static QString userName(quint32 uid);
    void watchGpu(bool on) { m_gpuWatched = on; }   // GPU History is open: i915 and xe are worth the reading

Q_SIGNALS:
    void updated();

private:
    QByteArray readFile(const QString &relative) const;
    void sampleProcesses(quint64 ticksPerCpu);
    void sampleSystem(double seconds);

    QString m_root;
    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastMs = -1;
    quint64 m_pageSize;
    int m_cpus = 1;
    std::optional<CpuTimes> m_lastCpu;
    QHash<qint64, ProcMetrics> m_lastProc;
    IoMap m_lastNet;
    std::optional<IoCounters> m_lastDisk, m_lastNetTotal;
    std::vector<ProcessRow> m_rows;
    std::vector<InterfaceRow> m_interfaces;
    SystemSnapshot m_system;
    GpuMemory m_gpu;
    bool m_gpuWatched = false;
    std::vector<History> m_history;
    mutable QHash<quint32, QString> m_users;
};
