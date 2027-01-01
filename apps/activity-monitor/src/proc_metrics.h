// Pure parsers for Linux procfs text (no I/O): every function takes the file contents and returns plain data,
// so tests/proc_metrics_test.cpp can feed fixtures. The Sampler (sampler.cpp) does the reading.
#pragma once

#include <QByteArray>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include <charconv>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

// ---------------------------------------------------------------- /proc/<pid>/stat
struct ProcMetrics {
    quint64 utime{}, stime{}, rssBytes{};   // clock ticks, clock ticks, resident bytes
    quint32 uid{};                         // filled from /proc/<pid>/status
    qint64 ppid{}, pgrp{};
    char state = '?';                      // R running, S sleeping, D waiting for a disk, Z zombie, T stopped, I idle kernel thread
    quint64 startTicks{};                  // since boot: with the pid it names one process for good (pids are used again)
    quint64 minorFaults{}, majorFaults{}, virtualBytes{};
    int threads{};
    QByteArray comm;                       // the kernel's name of it, at most 15 bytes (kernel threads: more)
};

inline std::optional<ProcMetrics> parseProcStat(const QByteArray &line, quint64 pageSize)
{
    // comm may contain spaces and ')': the fields start after the LAST ')'
    const auto close = line.lastIndexOf(')');
    if (close < 0 || pageSize == 0)
        return {};
    // field 0 is proc(5) field 3 (state): ppid=4, pgrp=5, minflt=10, majflt=12, utime=14, stime=15, threads=20, start=22, vsize=23, rss=24
    constexpr int kFields = 22;
    qint64 v[kFields] = {};
    bool ok[kFields] = {};
    const char *p = line.constData() + close + 1, *const end = line.constData() + line.size();
    ProcMetrics m;
    int n = 0;
    for (; n < kFields; ++n) {
        while (p < end && (*p == ' ' || *p == '\n'))
            ++p;
        const char *from = p;
        while (p < end && *p != ' ' && *p != '\n')
            ++p;
        if (p == from)
            break;
        if (n == 0)
            m.state = *from;
        else
            ok[n] = std::from_chars(from, p, v[n]).ec == std::errc();
    }
    if (n < kFields)
        return {};
    for (const int needed : {1, 2, 11, 12, 21})
        if (!ok[needed])
            return {};
    if (v[21] < 0)
        return {};
    m.ppid = v[1];
    m.pgrp = v[2];
    m.minorFaults = quint64(v[7]);
    m.majorFaults = quint64(v[9]);
    m.utime = quint64(v[11]);
    m.stime = quint64(v[12]);
    m.threads = int(v[17]);
    m.startTicks = quint64(v[19]);
    m.virtualBytes = quint64(v[20]);
    m.rssBytes = quint64(v[21]) * pageSize;
    if (const auto open = line.indexOf('('); open >= 0 && open < close)
        m.comm = line.mid(open + 1, close - open - 1);
    return m;
}

// ---------------------------------------------------------------- /proc/<pid>/status
struct ProcStatus {
    std::optional<quint32> uid;   // the real one
    std::optional<int> threads;
    quint64 privateBytes{}, sharedBytes{}, swapBytes{};   // RssAnon, RssFile + RssShmem, VmSwap
};

inline ProcStatus parseProcStatus(const QByteArray &status)
{
    ProcStatus s;
    const char *p = status.constData(), *const end = p + status.size();
    while (p < end) {
        const char *eol = static_cast<const char *>(std::memchr(p, '\n', size_t(end - p)));
        if (!eol)
            eol = end;
        const auto number = [&](std::string_view key) -> std::optional<quint64> {
            if (size_t(eol - p) <= key.size() || std::memcmp(p, key.data(), key.size()) != 0)
                return {};
            const char *q = p + key.size();
            while (q < eol && (*q == ' ' || *q == '\t'))
                ++q;
            quint64 v = 0;
            return std::from_chars(q, eol, v).ec == std::errc() ? std::optional(v) : std::nullopt;
        };
        switch (*p) {
        case 'U':
            if (const auto v = number("Uid:"))
                s.uid = quint32(*v);
            break;
        case 'T':
            if (const auto v = number("Threads:"))
                s.threads = int(*v);
            break;
        case 'R':
            if (const auto v = number("RssAnon:"))
                s.privateBytes = *v * 1024;
            else if (const auto f = number("RssFile:"))
                s.sharedBytes += *f * 1024;
            else if (const auto m = number("RssShmem:"))
                s.sharedBytes += *m * 1024;
            break;
        case 'V':
            if (const auto v = number("VmSwap:"))
                s.swapBytes = *v * 1024;
            break;
        default: break;
        }
        p = eol + 1;
    }
    return s;
}

inline std::optional<quint32> parseStatusUid(const QByteArray &status) { return parseProcStatus(status).uid; }
inline std::optional<int> parseStatusThreads(const QByteArray &status) { return parseProcStatus(status).threads; }

// "voluntary_ctxt_switches" and "nonvoluntary_ctxt_switches" of ONE thread (/proc/<pid>/task/<tid>/status)
inline quint64 parseContextSwitches(const QByteArray &status)
{
    quint64 sum = 0;
    for (const auto &line : status.split('\n'))
        if (const auto at = line.indexOf("voluntary_ctxt_switches:"); at == 0 || at == 3)
            sum += line.mid(line.indexOf(':') + 1).trimmed().toULongLong();
    return sum;
}

// ---------------------------------------------------------------- /proc/<pid>/cmdline, display name
inline QStringList parseCmdline(const QByteArray &cmdline)
{
    QStringList argv;
    for (const auto &arg : cmdline.split('\0'))
        argv << QString::fromLocal8Bit(arg);
    while (!argv.isEmpty() && argv.last().isEmpty())
        argv.removeLast();
    return argv;
}

// The kernel cuts comm to 15 bytes ("shelf-activity-"); when the executable name extends comm, show it instead,
// as Activity Monitor shows the full process name.
constexpr int kCommMax = 15;
inline QString processDisplayName(const QByteArray &comm, const QStringList &argv)
{
    QString name = QString::fromUtf8(comm);
    if (comm.size() < kCommMax)
        return name;
    while (name.endsWith(QChar::ReplacementCharacter))   // cut in the middle of a letter
        name.chop(1);
    const QString exe = argv.isEmpty() ? QString() : argv.first().section(QLatin1Char('/'), -1);
    return exe.startsWith(name) ? exe : name;
}

// ---------------------------------------------------------------- /proc/stat
struct CpuTimes {
    quint64 user{}, nice{}, system{}, idle{}, iowait{}, irq{}, softirq{}, steal{};
    quint64 total() const { return user + nice + system + idle + iowait + irq + softirq + steal; }
};

inline std::optional<CpuTimes> parseCpuLine(const QByteArray &line)
{
    const auto f = line.simplified().split(' ');
    if (f.size() < 9)
        return {};
    quint64 v[8];
    for (int i = 0; i < 8; ++i) {
        bool ok = false;
        v[i] = f[i + 1].toULongLong(&ok);
        if (!ok)
            return {};
    }
    return CpuTimes{v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]};
}

// The aggregate "cpu " line (guest time is already counted inside user/nice).
inline std::optional<CpuTimes> parseCpuTimes(const QByteArray &stat)
{
    return stat.startsWith("cpu ") ? parseCpuLine(stat.left(stat.indexOf('\n'))) : std::nullopt;
}

// Every "cpuN" line: number -> times. Cores that are switched off are missing.
inline std::map<int, CpuTimes> parseCores(const QByteArray &stat)
{
    std::map<int, CpuTimes> cores;
    for (qsizetype at = 0; at < stat.size();) {
        qsizetype eol = stat.indexOf('\n', at);
        if (eol < 0)
            eol = stat.size();
        const QByteArray line = stat.mid(at, eol - at);
        if (!line.startsWith("cpu"))   // the cores come first; the interrupts after them are one very long line
            break;
        if (line.size() > 3 && line[3] >= '0' && line[3] <= '9')
            if (const auto t = parseCpuLine(line))
                cores.emplace(line.mid(3, line.indexOf(' ') - 3).toInt(), *t);
        at = eol + 1;
    }
    return cores;
}

inline int countCpus(const QByteArray &stat) { return int(parseCores(stat).size()); }

// Activity Monitor's System / User / Idle split, in % of all CPUs (sums to 100).
struct CpuSplit { double system{}, user{}, idle{}; };

inline std::optional<CpuSplit> cpuSplit(const CpuTimes &now, const CpuTimes &before)
{
    if (now.total() <= before.total())
        return {};
    const double span = double(now.total() - before.total());
    auto delta = [](quint64 a, quint64 b) { return a >= b ? double(a - b) : 0.0; };
    const double user = delta(now.user + now.nice, before.user + before.nice);
    const double system = delta(now.system + now.irq + now.softirq + now.steal,
                                before.system + before.irq + before.softirq + before.steal);
    const double idle = delta(now.idle + now.iowait, before.idle + before.iowait);
    return CpuSplit{100.0 * system / span, 100.0 * user / span, 100.0 * idle / span};
}

// Per-process % CPU of ONE core, as Activity Monitor shows it (a busy 2-thread process reads ~200).
// elapsedTicks = clock ticks per CPU over the sample interval.
inline double processCpuPercent(const ProcMetrics &now, const ProcMetrics &before, quint64 elapsedTicks)
{
    if (!elapsedTicks || now.utime + now.stime < before.utime + before.stime)
        return -1.0;
    return 100.0 * double(now.utime + now.stime - before.utime - before.stime) / double(elapsedTicks);
}

// ---------------------------------------------------------------- /proc/meminfo
struct MemorySummary {
    quint64 totalBytes{}, availableBytes{};
    quint64 cachedBytes{}, buffersBytes{};
    quint64 swapTotalBytes{}, swapFreeBytes{};
    quint64 appBytes{};     // AnonPages: memory apps allocated (Activity Monitor "App Memory")
    quint64 wiredBytes{};   // Unevictable + SUnreclaim + KernelStack + PageTables: cannot be paged out ("Wired")
    quint64 zswapBytes{};   // compressed pool ("Compressed"); only when the kernel reports Zswap
    bool haveZswap = false;
    quint64 usedBytes() const { return totalBytes - availableBytes; }
    quint64 swapUsedBytes() const { return swapTotalBytes > swapFreeBytes ? swapTotalBytes - swapFreeBytes : 0; }
};

inline std::optional<MemorySummary> parseMemInfo(const QByteArray &text)
{
    std::map<QByteArray, quint64> kb;
    for (const auto &line : text.split('\n')) {
        const auto colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const auto fields = line.mid(colon + 1).simplified().split(' ');
        bool ok = false;
        const quint64 value = fields.value(0).toULongLong(&ok);
        if (ok && fields.size() >= 2 && fields[1] == "kB")
            kb[line.left(colon)] = value;
    }
    auto get = [&kb](const char *key) -> quint64 {
        const auto it = kb.find(key);
        return it == kb.end() ? 0 : it->second * 1024;
    };
    if (!kb.count("MemTotal") || !kb.count("MemAvailable"))
        return {};
    MemorySummary m;
    m.totalBytes = get("MemTotal");
    m.availableBytes = get("MemAvailable");
    if (m.totalBytes == 0 || m.availableBytes > m.totalBytes)
        return {};
    m.cachedBytes = get("Cached");
    m.buffersBytes = get("Buffers");
    m.swapTotalBytes = get("SwapTotal");
    m.swapFreeBytes = get("SwapFree");
    m.appBytes = get("AnonPages");
    m.wiredBytes = get("Unevictable") + get("SUnreclaim") + get("KernelStack") + get("PageTables");
    m.haveZswap = kb.count("Zswap") > 0;
    m.zswapBytes = get("Zswap");
    return m;
}

// /proc/pressure/memory (PSI): % of the last 10 s in which some task ("some") or all of them ("full") stood still, waiting for memory.
inline std::optional<double> parsePressure(const QByteArray &text, const QByteArray &who = "some")
{
    for (const auto &line : text.split('\n')) {
        if (!line.startsWith(QByteArray(who + ' ')))
            continue;
        for (const auto &field : line.split(' '))
            if (field.startsWith("avg10=")) {
                bool ok = false;
                const double v = field.mid(6).toDouble(&ok);
                if (ok)
                    return v;
            }
    }
    return {};
}

// The colour of the MEMORY PRESSURE graph: 0 green, 1 yellow, 2 red. Apple doesn't publish its limits, these are Shelf's: yellow when
// programs lose a tenth of their time waiting for memory, red when everything does, or when less than 3 % is left.
inline int pressureLevel(const MemorySummary &m, std::optional<double> some, std::optional<double> full)
{
    if (full.value_or(0) >= 10 || m.availableBytes * 100 < m.totalBytes * 3)
        return 2;
    return some.value_or(0) >= 10 || m.availableBytes * 100 < m.totalBytes * 8 ? 1 : 0;
}

// ---------------------------------------------------------------- disk / network counters
// read = disk reads / network received, write = disk writes / network sent; ops = I/O requests / packets
struct IoCounters { quint64 readBytes{}, writeBytes{}, readOps{}, writeOps{}; };
struct IoRates { double readBytesPerSecond{}, writeBytesPerSecond{}, readOpsPerSecond{}, writeOpsPerSecond{}; };
using IoMap = std::map<QString, IoCounters>;
using RateMap = std::map<QString, IoRates>;

inline IoMap parseDiskStats(const QByteArray &text)
{
    // major minor name reads merged sectorsRead msRead writes merged sectorsWritten ... (sectors are 512 bytes)
    IoMap result;
    for (const auto &line : text.split('\n')) {
        const auto f = line.simplified().split(' ');
        if (f.size() < 10)
            continue;
        bool ok[4] = {};
        const quint64 reads = f[3].toULongLong(&ok[0]), sectorsRead = f[5].toULongLong(&ok[1]);
        const quint64 writes = f[7].toULongLong(&ok[2]), sectorsWritten = f[9].toULongLong(&ok[3]);
        if (!ok[0] || !ok[1] || !ok[2] || !ok[3] || sectorsRead > UINT64_MAX / 512 || sectorsWritten > UINT64_MAX / 512)
            continue;
        result.emplace(QString::fromLatin1(f[2]), IoCounters{sectorsRead * 512, sectorsWritten * 512, reads, writes});
    }
    return result;
}

inline IoMap parseNetDev(const QByteArray &text)
{
    // iface: rxBytes rxPackets errs drop fifo frame compressed multicast txBytes txPackets ...
    IoMap result;
    for (const auto &line : text.split('\n')) {
        const auto colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const auto name = line.left(colon).trimmed();
        const auto f = line.mid(colon + 1).simplified().split(' ');
        if (name.isEmpty() || f.size() < 10)
            continue;
        bool ok[4] = {};
        const quint64 rx = f[0].toULongLong(&ok[0]), rxPackets = f[1].toULongLong(&ok[1]);
        const quint64 tx = f[8].toULongLong(&ok[2]), txPackets = f[9].toULongLong(&ok[3]);
        if (!ok[0] || !ok[1] || !ok[2] || !ok[3])
            continue;
        result.emplace(QString::fromLatin1(name), IoCounters{rx, tx, rxPackets, txPackets});
    }
    return result;
}

// Whole physical disks only: partitions, loop/ram/zram devices and device-mapper/md stacks would double count.
inline bool isPhysicalDisk(const QString &name)
{
    for (const char *virt : {"loop", "ram", "zram", "dm-", "md", "sr", "fd"})
        if (name.startsWith(QLatin1String(virt)))
            return false;
    if (name.startsWith(u"nvme") || name.startsWith(u"mmcblk")) {
        static const QRegularExpression partition(QStringLiteral("^(nvme\\d+n\\d+|mmcblk\\d+)p\\d+$"));
        return !partition.match(name).hasMatch();
    }
    return !name.isEmpty() && !name.back().isDigit();   // sda, vdb, xvda: a trailing digit is a partition
}

inline IoCounters sumIo(const IoMap &map, const std::function<bool(const QString &)> &include)
{
    IoCounters sum;
    for (const auto &[name, c] : map) {
        if (!include(name))
            continue;
        sum.readBytes += c.readBytes;
        sum.writeBytes += c.writeBytes;
        sum.readOps += c.readOps;
        sum.writeOps += c.writeOps;
    }
    return sum;
}

inline std::optional<IoRates> ioRate(const IoCounters &now, const IoCounters &before, double elapsedSeconds)
{
    if (elapsedSeconds <= 0 || now.readBytes < before.readBytes || now.writeBytes < before.writeBytes
        || now.readOps < before.readOps || now.writeOps < before.writeOps)
        return {};   // first sample or a counter reset
    return IoRates{double(now.readBytes - before.readBytes) / elapsedSeconds, double(now.writeBytes - before.writeBytes) / elapsedSeconds,
                   double(now.readOps - before.readOps) / elapsedSeconds, double(now.writeOps - before.writeOps) / elapsedSeconds};
}

inline RateMap ioRates(const IoMap &current, const IoMap &previous, double elapsedSeconds)
{
    RateMap result;
    for (const auto &[name, now] : current) {
        const auto prior = previous.find(name);
        if (prior == previous.end())
            continue;
        if (auto rate = ioRate(now, prior->second, elapsedSeconds))
            result.emplace(name, *rate);
    }
    return result;
}

// /proc/<pid>/io: bytes this process made the block layer read / write (readable for own processes or root)
inline std::optional<IoCounters> parseProcIo(const QByteArray &text)
{
    std::optional<quint64> read, written;
    for (const auto &line : text.split('\n')) {
        const auto colon = line.indexOf(':');
        if (colon < 0)
            continue;
        bool ok = false;
        const quint64 v = line.mid(colon + 1).trimmed().toULongLong(&ok);
        if (!ok)
            continue;
        const auto key = line.left(colon);
        if (key == "read_bytes")
            read = v;
        else if (key == "write_bytes")
            written = v;
    }
    if (!read || !written)
        return {};
    return IoCounters{*read, *written};
}

// ---------------------------------------------------------------- sample history for the summary graphs
class History
{
public:
    explicit History(int capacity) : m_capacity(capacity > 0 ? capacity : 1) {}
    void push(double v)
    {
        m_values.push_back(v);
        while (int(m_values.size()) > m_capacity)
            m_values.pop_front();
    }
    void clear() { m_values.clear(); }
    const std::deque<double> &values() const { return m_values; }
    int capacity() const { return m_capacity; }

private:
    int m_capacity;
    std::deque<double> m_values;
};
