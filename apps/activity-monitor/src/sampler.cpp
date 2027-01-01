#include "sampler.h"

#include <QDir>
#include <QFile>

#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <unistd.h>

Sampler::Sampler(const QString &procRoot, QObject *parent)
    : QObject(parent)
    , m_root(procRoot)
    , m_pageSize(quint64(sysconf(_SC_PAGESIZE)))
{
    for (int i = 0; i <= int(Series::Last); ++i)
        m_history.emplace_back(kHistory);
    m_rootFd = ::open(QFile::encodeName(m_root).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    m_buffer.resize(16 * 1024);   // the longest file that is read for every process is "status", about 1.5 KB
    connect(&m_timer, &QTimer::timeout, this, &Sampler::sample);
    m_clock.start();
}

Sampler::~Sampler()
{
    if (m_rootFd >= 0)
        ::close(m_rootFd);
}

void Sampler::setInterval(int intervalMs)
{
    if (m_timer.interval() == intervalMs)
        return;
    m_timer.isActive() ? m_timer.start(intervalMs) : m_timer.setInterval(intervalMs);
}

void Sampler::start(int intervalMs)
{
    m_timer.setInterval(intervalMs);
    sample();
    // a second pass soon after the first gives % CPU and rates without waiting a whole interval
    QTimer::singleShot(qMin(intervalMs, 500), this, [this] {
        sample();
        m_timer.start();
    });
}

QByteArray Sampler::readFile(const QString &relative) const
{
    QFile f(m_root + QLatin1Char('/') + relative);
    // procfs files report size 0: read until EOF
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray Sampler::readProc(qint64 pid, const char *file) const
{
    char path[64];
    std::snprintf(path, sizeof path, "%lld/%s", static_cast<long long>(pid), file);
    const int fd = m_rootFd < 0 ? -1 : ::openat(m_rootFd, path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    const ssize_t n = ::read(fd, m_buffer.data(), size_t(m_buffer.size()));
    ::close(fd);
    return n > 0 ? QByteArray::fromRawData(m_buffer.constData(), n) : QByteArray();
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

void Sampler::clearCpuHistory()
{
    series(Series::CpuSystem).clear();
    series(Series::CpuUser).clear();
    for (std::vector<History> *cores : {&m_coreSystem, &m_coreUser})
        for (History &h : *cores)
            h.clear();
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

quint64 Sampler::contextSwitches(qint64 pid) const
{
    quint64 sum = 0;
    const QDir tasks(m_root + u'/' + QString::number(pid) + QStringLiteral("/task"));
    for (const QString &t : tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        sum += parseContextSwitches(readFile(QString::number(pid) + QStringLiteral("/task/") + t + QStringLiteral("/status")));
    return sum;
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
    sampleCores(stat);

    sampleProcesses(ticksPerCpu, nowMs);
    sampleSystem(seconds);
    Q_EMIT updated();
}

void Sampler::sampleCores(const QByteArray &stat)
{
    const std::map<int, CpuTimes> now = parseCores(stat);
    std::vector<int> numbers;
    for (const auto &[n, times] : now)
        numbers.push_back(n);
    if (numbers != m_coreNumbers) {   // the first time, or a core was switched on or off
        m_coreNumbers = numbers;
        m_coreSystem.assign(numbers.size(), History(kHistory));
        m_coreUser.assign(numbers.size(), History(kHistory));
        m_lastCores.clear();
    }
    m_system.cores.clear();
    size_t i = 0;
    for (const auto &[n, times] : now) {
        const auto before = m_lastCores.find(n);
        const auto split = before == m_lastCores.end() ? std::nullopt : cpuSplit(times, before->second);
        m_system.cores.push_back(split.value_or(CpuSplit{0, 0, 100}));
        if (split) {
            m_coreSystem[i].push(split->system);
            m_coreUser[i].push(split->user);
        }
        ++i;
    }
    m_lastCores = now;
}

// What stays the same while a process runs its program: read once (twice: it may still be on its way into its scope)
void Sampler::look(qint64 pid, const ProcMetrics &m, bool mine, ProcessFacts &facts) const
{
    facts.comm = m.comm;
    facts.startTicks = m.startTicks;
    ++facts.looks;
    const bool kernel = pid == 2 || m.ppid == 2;
    QByteArray head;
    if (!kernel) {
        identity::fromCgroup(readProc(pid, "cgroup"), facts);
        if (mine) {
            char path[64], to[4096];
            std::snprintf(path, sizeof path, "%lld/exe", static_cast<long long>(pid));
            if (const ssize_t n = ::readlinkat(m_rootFd, path, to, sizeof to); n > 0)
                facts.exe = QFile::decodeName(QByteArray(to, n));
            if (const int fd = ::openat(m_rootFd, path, O_RDONLY | O_CLOEXEC); fd >= 0) {
                char elf[5];
                if (::read(fd, elf, sizeof elf) == sizeof elf)
                    head = QByteArray(elf, sizeof elf);
                ::close(fd);
            }
        }
    }
    facts.kind = identity::kindOf(facts, head, kernel);
}

void Sampler::sampleProcesses(quint64 ticksPerCpu, qint64 nowMs)
{
    static const double clockTicks = double(sysconf(_SC_CLK_TCK));
    static const quint32 me = getuid();
    std::vector<ProcessRow> rows;
    rows.reserve(m_rows.size() + 16);
    int threads = 0;
    bool others = false;   // a process came, went or became another program: whose helper is whose has to be found out again
    for (Known &k : m_known)
        k.seen = false;
    m_gpuClients.start(nowMs);
    m_system.gpuPerProcess = m_gpuUseWanted && m_root == u"/proc" && m_gpuClients.supported();

    DIR *dir = ::opendir(QFile::encodeName(m_root).constData());
    while (const dirent *e = dir ? ::readdir(dir) : nullptr) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9')
            continue;
        bool numeric = false;
        const qint64 pid = QByteArray::fromRawData(e->d_name, qsizetype(std::strlen(e->d_name))).toLongLong(&numeric);
        if (!numeric)
            continue;
        // a process can exit between any two reads: skip it if a required file is gone
        auto metrics = parseProcStat(readProc(pid, "stat"), m_pageSize);
        if (!metrics)
            continue;
        const ProcStatus status = parseProcStatus(readProc(pid, "status"));
        if (!status.uid)
            continue;
        metrics->uid = *status.uid;
        const bool mine = metrics->uid == me || me == 0;

        Known &known = m_known[pid];
        const bool same = known.facts.startTicks == metrics->startTicks && known.facts.looks > 0;
        ProcessRow row;
        if (same)
            row.cpuPercent = processCpuPercent(*metrics, known.metrics, ticksPerCpu);
        if (!same || known.facts.comm != metrics->comm || known.facts.looks < 2) {
            const ProcessFacts before = same ? known.facts : ProcessFacts();
            ProcessFacts facts;
            facts.looks = same && before.comm == metrics->comm ? before.looks : 0;
            look(pid, *metrics, mine, facts);
            const QByteArray comm = metrics->comm;
            known.program = comm.isEmpty() ? QString::number(pid)
                                           : processDisplayName(comm, comm.size() >= kCommMax ? commandLine(pid) : QStringList()).trimmed();
            others = others || !same || before.comm != facts.comm || before.unit != facts.unit || before.exe != facts.exe;
            known.facts = facts;
        }
        known.metrics = *metrics;
        known.seen = true;

        row.pid = pid;
        row.ppid = metrics->ppid;
        row.pgrp = metrics->pgrp;
        row.uid = metrics->uid;
        row.user = m_users.value(row.uid);
        if (row.user.isEmpty())
            row.user = m_users[row.uid] = userName(row.uid);
        row.name = row.program = known.program;
        row.kind = known.facts.kind;
        row.startTicks = metrics->startTicks;
        row.state = metrics->state;
        row.cpuSeconds = double(metrics->utime + metrics->stime) / clockTicks;
        row.threads = status.threads.value_or(metrics->threads);
        row.memoryBytes = metrics->rssBytes;
        row.virtualBytes = metrics->virtualBytes;
        row.privateBytes = status.privateBytes;
        row.sharedBytes = status.sharedBytes;
        row.swapBytes = status.swapBytes;
        row.minorFaults = metrics->minorFaults;
        row.majorFaults = metrics->majorFaults;
        if (mine) {   // the kernel refuses these for anybody else's
            row.io = parseProcIo(readProc(pid, "io"));
            if (m_system.gpuPerProcess)
                row.gpu = m_gpuClients.read(pid).value_or(GpuClients::Use{0.0, 0.0});   // it doesn't have the card open
        }
        threads += row.threads;
        rows.push_back(std::move(row));
    }
    if (dir)
        ::closedir(dir);
    m_gpuClients.finish();
    others = m_known.removeIf([](auto it) { return !it.value().seen; }) > 0 || others;

    if (!m_apps)
        m_apps = std::make_unique<AppIndex>();
    else if (others && nowMs - m_appsCheckedMs > 5000) {
        m_apps->refresh();
        m_appsCheckedMs = nowMs;
    }
    if (others) {
        std::vector<identity::Process> all;
        all.reserve(rows.size());
        for (const ProcessRow &r : rows)
            all.push_back({r.pid, r.ppid, &m_known.find(r.pid)->facts});
        m_identities = identity::decide(all, *m_apps);
    }
    for (ProcessRow &r : rows)
        if (const auto i = m_identities.constFind(r.pid); i != m_identities.constEnd()) {
            r.app = *i;
            if (!i->name.isEmpty())
                r.name = i->name;
        }
    m_rows = std::move(rows);
    m_system.processes = int(m_rows.size());
    m_system.threads = threads;
}

void Sampler::sampleSystem(double seconds)
{
    if (m_system.cpu) {
        series(Series::CpuSystem).push(m_system.cpu->system);
        series(Series::CpuUser).push(m_system.cpu->user);
    }

    m_system.memory = parseMemInfo(readFile(QStringLiteral("meminfo")));
    const QByteArray pressure = readFile(QStringLiteral("pressure/memory"));
    m_system.memoryPressure = parsePressure(pressure);
    if (const auto &m = m_system.memory) {
        m_system.memoryLevel = pressureLevel(*m, m_system.memoryPressure, parsePressure(pressure, "full"));
        series(Series::MemoryPressure).push(100.0 * double(m->usedBytes()) / double(m->totalBytes));
        series(Series::MemoryLevel).push(m_system.memoryLevel);
    }

    if (m_root == u"/proc")   // a test's own /proc has no graphics card
        m_system.gpuMemory = m_gpu.read(m_clock.elapsed(), m_gpuWatched);
    if (m_system.gpuMemory && m_system.gpuMemory->total)
        series(Series::GpuMemory).push(100.0 * double(m_system.gpuMemory->used) / double(m_system.gpuMemory->total));
    if (m_system.gpuMemory && m_system.gpuMemory->load)
        series(Series::GpuLoad).push(*m_system.gpuMemory->load);

    if (m_root == u"/proc" && m_noBattery++ % 30 == 0) {   // none so far: looked for again now and then
        m_system.battery = Battery::read();
        if (m_system.battery) {
            m_noBattery = 0;
            series(Series::BatteryCharge).push(m_system.battery->percent);
        }
    }

    const QByteArray diskText = readFile(QStringLiteral("diskstats"));
    m_system.diskAvailable = !diskText.isEmpty();
    m_system.disk = sumIo(parseDiskStats(diskText), isPhysicalDisk);
    m_system.diskRate = m_lastDisk ? ioRate(m_system.disk, *m_lastDisk, seconds) : std::nullopt;
    m_lastDisk = m_system.diskAvailable ? std::optional<IoCounters>(m_system.disk) : std::nullopt;
    if (m_system.diskRate) {
        series(Series::DiskRead).push(m_system.diskRate->readBytesPerSecond);
        series(Series::DiskWrite).push(m_system.diskRate->writeBytesPerSecond);
        series(Series::DiskReadOps).push(m_system.diskRate->readOpsPerSecond);
        series(Series::DiskWriteOps).push(m_system.diskRate->writeOpsPerSecond);
    }

    const QByteArray netText = readFile(QStringLiteral("net/dev"));
    m_system.netAvailable = !netText.isEmpty();
    const IoMap net = parseNetDev(netText);
    m_system.net = sumIo(net, [](const QString &name) { return name != u"lo"; });
    m_system.netRate = m_lastNetTotal ? ioRate(m_system.net, *m_lastNetTotal, seconds) : std::nullopt;
    m_lastNetTotal = m_system.netAvailable ? std::optional<IoCounters>(m_system.net) : std::nullopt;
    if (m_system.netRate) {
        series(Series::NetIn).push(m_system.netRate->readBytesPerSecond);
        series(Series::NetOut).push(m_system.netRate->writeBytesPerSecond);
        series(Series::NetInOps).push(m_system.netRate->readOpsPerSecond);
        series(Series::NetOutOps).push(m_system.netRate->writeOpsPerSecond);
    }

    const RateMap rates = ioRates(net, m_lastNet, seconds);
    m_interfaces.clear();
    for (const auto &[name, totals] : net) {
        const auto rate = rates.find(name);
        m_interfaces.push_back({name, totals, rate == rates.end() ? std::nullopt : std::optional<IoRates>(rate->second)});
    }
    m_lastNet = net;
}
