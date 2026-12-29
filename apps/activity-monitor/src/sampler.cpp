#include "sampler.h"

#include <QDir>
#include <QFile>

#include <pwd.h>
#include <unistd.h>

Sampler::Sampler(const QString &procRoot, QObject *parent)
    : QObject(parent)
    , m_root(procRoot)
    , m_pageSize(quint64(sysconf(_SC_PAGESIZE)))
{
    for (int i = 0; i <= int(Series::GpuLoad); ++i)
        m_history.emplace_back(kHistory);
    connect(&m_timer, &QTimer::timeout, this, &Sampler::sample);
    m_clock.start();
}

void Sampler::start(int intervalMs)
{
    sample();
    // a second pass soon after the first gives % CPU and rates without waiting a whole interval
    QTimer::singleShot(qMin(intervalMs, 500), this, [this, intervalMs] {
        sample();
        m_timer.start(intervalMs);
    });
}

QByteArray Sampler::readFile(const QString &relative) const
{
    QFile f(m_root + QLatin1Char('/') + relative);
    // procfs files report size 0: read until EOF
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString Sampler::userName(quint32 uid)
{
    if (const passwd *pw = getpwuid(uid); pw && pw->pw_name)
        return QString::fromLocal8Bit(pw->pw_name);
    return QString::number(uid);
}

const History &Sampler::history(Series s) const
{
    return m_history[size_t(s)];
}

std::optional<ProcessRow> Sampler::process(qint64 pid) const
{
    for (const auto &r : m_rows)
        if (r.pid == pid)
            return r;
    return {};
}

QStringList Sampler::commandLine(qint64 pid) const
{
    return parseCmdline(readFile(QString::number(pid) + QStringLiteral("/cmdline")));
}

void Sampler::sample()
{
    const qint64 nowMs = m_clock.elapsed();
    const double seconds = m_lastMs < 0 ? 0.0 : double(nowMs - m_lastMs) / 1000.0;
    m_lastMs = nowMs;

    const QByteArray stat = readFile(QStringLiteral("stat"));
    m_cpus = qMax(1, countCpus(stat));
    const auto cpu = parseCpuTimes(stat);
    quint64 ticksPerCpu = 0;
    m_system.cpu.reset();
    if (cpu && m_lastCpu) {
        m_system.cpu = cpuSplit(*cpu, *m_lastCpu);
        if (cpu->total() > m_lastCpu->total())
            ticksPerCpu = (cpu->total() - m_lastCpu->total()) / quint64(m_cpus);
    }
    m_lastCpu = cpu;

    sampleProcesses(ticksPerCpu);
    sampleSystem(seconds);
    Q_EMIT updated();
}

void Sampler::sampleProcesses(quint64 ticksPerCpu)
{
    static const double clockTicks = double(sysconf(_SC_CLK_TCK));
    QHash<qint64, ProcMetrics> seen;
    std::vector<ProcessRow> rows;
    int threads = 0;
    const QStringList entries = QDir(m_root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    rows.reserve(size_t(entries.size()));
    for (const QString &entry : entries) {
        bool numeric = false;
        const qint64 pid = entry.toLongLong(&numeric);
        if (!numeric)
            continue;
        // a process can exit between any two reads: skip it if a required file is gone
        auto metrics = parseProcStat(readFile(entry + QStringLiteral("/stat")), m_pageSize);
        const QByteArray status = readFile(entry + QStringLiteral("/status"));
        const auto uid = parseStatusUid(status);
        if (!metrics || !uid)
            continue;
        metrics->uid = *uid;

        ProcessRow row;
        row.pid = pid;
        row.ppid = metrics->ppid;
        row.pgrp = metrics->pgrp;
        row.uid = *uid;
        row.user = m_users.value(*uid);
        if (row.user.isEmpty())
            row.user = m_users[*uid] = userName(*uid);
        QByteArray comm = readFile(entry + QStringLiteral("/comm"));
        if (comm.endsWith('\n'))   // a name cut after a space keeps it, or the executable wouldn't be recognised
            comm.chop(1);
        row.name = comm.isEmpty() ? entry : processDisplayName(comm, comm.size() >= kCommMax ? commandLine(pid) : QStringList()).trimmed();
        row.cpuSeconds = double(metrics->utime + metrics->stime) / clockTicks;
        row.threads = parseStatusThreads(status).value_or(0);
        row.memoryBytes = metrics->rssBytes;
        row.io = parseProcIo(readFile(entry + QStringLiteral("/io")));
        if (const auto before = m_lastProc.constFind(pid); before != m_lastProc.constEnd())
            row.cpuPercent = processCpuPercent(*metrics, *before, ticksPerCpu);
        threads += row.threads;
        seen.insert(pid, *metrics);
        rows.push_back(std::move(row));
    }
    m_lastProc = std::move(seen);
    m_rows = std::move(rows);
    m_system.processes = int(m_rows.size());
    m_system.threads = threads;
}

void Sampler::sampleSystem(double seconds)
{
    auto &h = m_history;
    if (m_system.cpu) {
        h[size_t(Series::CpuSystem)].push(m_system.cpu->system);
        h[size_t(Series::CpuUser)].push(m_system.cpu->user);
    }

    m_system.memory = parseMemInfo(readFile(QStringLiteral("meminfo")));
    m_system.memoryPressure = parsePressure(readFile(QStringLiteral("pressure/memory")));
    if (m_system.memoryPressure)
        h[size_t(Series::MemoryPressure)].push(*m_system.memoryPressure);

    if (m_root == u"/proc")   // a test's own /proc has no graphics card
        m_system.gpuMemory = m_gpu.read(m_clock.elapsed(), m_gpuWatched);
    if (m_system.gpuMemory && m_system.gpuMemory->total)
        h[size_t(Series::GpuMemory)].push(100.0 * double(m_system.gpuMemory->used) / double(m_system.gpuMemory->total));
    if (m_system.gpuMemory && m_system.gpuMemory->load)
        h[size_t(Series::GpuLoad)].push(*m_system.gpuMemory->load);

    const QByteArray diskText = readFile(QStringLiteral("diskstats"));
    m_system.diskAvailable = !diskText.isEmpty();
    m_system.disk = sumIo(parseDiskStats(diskText), isPhysicalDisk);
    m_system.diskRate = m_lastDisk ? ioRate(m_system.disk, *m_lastDisk, seconds) : std::nullopt;
    m_lastDisk = m_system.diskAvailable ? std::optional<IoCounters>(m_system.disk) : std::nullopt;
    if (m_system.diskRate) {
        h[size_t(Series::DiskRead)].push(m_system.diskRate->readBytesPerSecond);
        h[size_t(Series::DiskWrite)].push(m_system.diskRate->writeBytesPerSecond);
    }

    const QByteArray netText = readFile(QStringLiteral("net/dev"));
    m_system.netAvailable = !netText.isEmpty();
    const IoMap net = parseNetDev(netText);
    m_system.net = sumIo(net, [](const QString &name) { return name != u"lo"; });
    m_system.netRate = m_lastNetTotal ? ioRate(m_system.net, *m_lastNetTotal, seconds) : std::nullopt;
    m_lastNetTotal = m_system.netAvailable ? std::optional<IoCounters>(m_system.net) : std::nullopt;
    if (m_system.netRate) {
        h[size_t(Series::NetIn)].push(m_system.netRate->readBytesPerSecond);
        h[size_t(Series::NetOut)].push(m_system.netRate->writeBytesPerSecond);
    }

    const RateMap rates = ioRates(net, m_lastNet, seconds);
    m_interfaces.clear();
    for (const auto &[name, totals] : net) {
        const auto rate = rates.find(name);
        m_interfaces.push_back({name, totals, rate == rates.end() ? std::nullopt : std::optional<IoRates>(rate->second)});
    }
    m_lastNet = net;
}
