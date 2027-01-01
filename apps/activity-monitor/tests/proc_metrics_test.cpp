// Pure /proc parsers and formatters (src/proc_metrics.h, src/format.h): fixtures first, then the live /proc.
#include "format.h"
#include "proc_metrics.h"

#include <QFile>

#include <cassert>
#include <chrono>
#include <cmath>
#include <map>
#include <thread>

#include <unistd.h>

using namespace Qt::StringLiterals;

static bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

static void testProcStat()
{
    const QByteArray fixture = "123 (name with ) paren) S 1 2 3 4 5 6 7 8 9 10 12 13 16 17 18 19 20 21 22 23 25 26 27 28 29 30 31 32";
    auto m = parseProcStat(fixture, 4096);
    assert(m && m->utime == 12 && m->stime == 13 && m->rssBytes == 25 * 4096ULL);
    assert(m->ppid == 1 && m->pgrp == 2);
    assert(m->state == 'S' && m->minorFaults == 7 && m->majorFaults == 9 && m->threads == 20 && m->startTicks == 22 && m->virtualBytes == 23);
    assert(m->comm == "name with ) paren");
    assert(!parseProcStat("garbage", 4096));
    assert(!parseProcStat("7 (cut) S 1 2 3", 4096));
}

static void testStatus()
{
    const QByteArray status = "Name:\tx\nPPid:\t1\nUid:\t1001\t1001\t1001\t1001\nThreads:\t7\n";
    auto uid = parseStatusUid(status);
    assert(uid && *uid == 1001);
    assert(!parseStatusUid("Name: x\n"));
    auto threads = parseStatusThreads(status);
    assert(threads && *threads == 7);
    assert(!parseStatusThreads("Name: x\n"));
}

static void testStatusMemoryAndSwitches()
{
    const auto s = parseProcStatus("Uid:\t5\t5\t5\t5\nVmSwap:\t  12 kB\nRssAnon:\t 100 kB\nRssFile:\t 20 kB\nRssShmem:\t 3 kB\nThreads:\t4");
    assert(s.uid == 5u && s.threads == 4 && s.privateBytes == 100 * 1024 && s.sharedBytes == 23 * 1024 && s.swapBytes == 12 * 1024);
    assert(!parseProcStatus("").uid && !parseProcStatus("Uid:").uid);
    assert(parseContextSwitches("Threads:\t1\nvoluntary_ctxt_switches:\t150\nnonvoluntary_ctxt_switches:\t7\n") == 157);
}

static void testCores()
{
    const auto cores = parseCores("cpu  9 9 9 9 9 9 9 9 0 0\ncpu0 1 2 3 4 5 6 7 8 0 0\ncpu3 1 1 1 1 1 1 1 1 0 0\nintr 5 cpu1\n");
    assert(cores.size() == 2 && cores.count(0) && cores.count(3));   // the others are switched off
}

static void testCpu()
{
    ProcMetrics before{100, 20, 0, 0}, now{120, 25, 0, 0};
    assert(processCpuPercent(now, before, 100) == 25.0);
    assert(processCpuPercent(now, before, 0) < 0);

    // /proc/stat: user nice system idle iowait irq softirq steal guest guest_nice
    const QByteArray a = "cpu  100 0 50 800 50 0 0 0 0 0\ncpu0 50 0 25 400 25 0 0 0 0 0\ncpu1 50 0 25 400 25 0 0 0 0 0\nintr 1\n";
    const QByteArray b = "cpu  130 10 80 960 60 5 5 0 0 0\ncpu0 1 0 1 1 0 0 0 0 0 0\ncpu1 1 0 1 1 0 0 0 0 0 0\n";
    auto ta = parseCpuTimes(a), tb = parseCpuTimes(b);
    assert(ta && tb && ta->total() == 1000 && tb->total() == 1250);
    assert(countCpus(a) == 2);
    auto split = cpuSplit(*tb, *ta);   // 250 ticks: user+nice 40, system+irq+softirq+steal 40, idle+iowait 170
    assert(split && near(split->user, 16.0) && near(split->system, 16.0) && near(split->idle, 68.0));
    assert(!cpuSplit(*ta, *ta));       // no time passed
    assert(!parseCpuTimes("intr 1\n"));
}

static void testMemory()
{
    const QByteArray memFixture = "MemTotal: 1024 kB\nMemFree: 128 kB\nMemAvailable: 512 kB\n";
    auto memory = parseMemInfo(memFixture);
    assert(memory && memory->totalBytes == 1024 * 1024ULL && memory->availableBytes == 512 * 1024ULL);
    assert(memory->usedBytes() == 512 * 1024ULL && memory->swapUsedBytes() == 0 && !memory->haveZswap);
    assert(!parseMemInfo("MemFree: 20 kB\n"));
    const QByteArray full = "MemTotal: 8000 kB\nMemAvailable: 6000 kB\nBuffers: 100 kB\nCached: 2000 kB\nSwapTotal: 4000 kB\n"
                            "SwapFree: 3000 kB\nAnonPages: 1500 kB\nUnevictable: 10 kB\nSUnreclaim: 20 kB\nKernelStack: 30 kB\n"
                            "PageTables: 40 kB\nZswap: 50 kB\n";
    auto m = parseMemInfo(full);
    assert(m && m->cachedBytes == 2000 * 1024ULL && m->swapUsedBytes() == 1000 * 1024ULL);
    assert(m->appBytes == 1500 * 1024ULL && m->wiredBytes == 100 * 1024ULL && m->haveZswap && m->zswapBytes == 50 * 1024ULL);
}

static void testPressure()
{
    auto p = parsePressure("some avg10=1.25 avg60=0.50 avg300=0.10 total=123\nfull avg10=0.00 avg60=0.00 avg300=0.00 total=0\n");
    assert(p && near(*p, 1.25));
    assert(!parsePressure("full avg10=0.00\n"));
    assert(near(*parsePressure("some avg10=1.25 total=1\nfull avg10=0.75 total=0\n", "full"), 0.75));
    MemorySummary m;
    m.totalBytes = 1000;
    m.availableBytes = 500;
    assert(pressureLevel(m, 0.0, 0.0) == 0 && pressureLevel(m, {}, {}) == 0);   // a kernel without PSI
    assert(pressureLevel(m, 12.0, 0.0) == 1 && pressureLevel(m, 40.0, 11.0) == 2);
    m.availableBytes = 60;
    assert(pressureLevel(m, 0.0, 0.0) == 1);
    m.availableBytes = 20;
    assert(pressureLevel(m, 0.0, 0.0) == 2);
}

static void testIo()
{
    // diskstats: major minor name reads merged sectorsRead msRead writes merged sectorsWritten ...
    auto disks = parseDiskStats("8 0 sda 100 2 400 5 200 3 600 7 0 0 0 0\n");
    assert(disks.size() == 1 && disks.at(u"sda"_s).readBytes == 400 * 512ULL && disks.at(u"sda"_s).writeBytes == 600 * 512ULL);
    assert(disks.at(u"sda"_s).readOps == 100 && disks.at(u"sda"_s).writeOps == 200);
    auto nets = parseNetDev("Inter-| Receive | Transmit\n face |bytes packets errs drop fifo frame compressed multicast|bytes packets errs drop fifo colls carrier compressed\n eth0: 1000 1 0 0 0 0 0 0 2000 2 0 0 0 0 0 0\n");
    assert(nets.size() == 1 && nets.at(u"eth0"_s).readBytes == 1000 && nets.at(u"eth0"_s).writeBytes == 2000);
    assert(nets.at(u"eth0"_s).readOps == 1 && nets.at(u"eth0"_s).writeOps == 2);

    std::map<QString, IoCounters> old{{u"eth0"_s, {100, 200, 10, 20}}, {u"gone"_s, {1, 2}}};
    std::map<QString, IoCounters> current{{u"eth0"_s, {300, 500, 30, 60}}, {u"new"_s, {10, 20}}};
    auto rates = ioRates(current, old, 2.0);
    assert(rates.size() == 1 && rates.at(u"eth0"_s).readBytesPerSecond == 100 && rates.at(u"eth0"_s).writeBytesPerSecond == 150);
    assert(rates.at(u"eth0"_s).readOpsPerSecond == 10 && rates.at(u"eth0"_s).writeOpsPerSecond == 20);
    current[u"eth0"_s] = {50, 600};
    assert(ioRates(current, old, 2.0).empty());

    assert(isPhysicalDisk(u"sda"_s) && isPhysicalDisk(u"nvme0n1"_s) && isPhysicalDisk(u"vdb"_s) && isPhysicalDisk(u"mmcblk0"_s));
    assert(!isPhysicalDisk(u"sda1"_s) && !isPhysicalDisk(u"nvme0n1p2"_s) && !isPhysicalDisk(u"loop0"_s));
    assert(!isPhysicalDisk(u"ram0"_s) && !isPhysicalDisk(u"dm-0"_s) && !isPhysicalDisk(u"zram0"_s) && !isPhysicalDisk(u"mmcblk0p1"_s));
    IoMap twoDisks{{u"sda"_s, {1, 2, 3, 4}}, {u"sda1"_s, {1, 2, 3, 4}}, {u"sdb"_s, {10, 20, 30, 40}}};
    const IoCounters sum = sumIo(twoDisks, isPhysicalDisk);
    assert(sum.readBytes == 11 && sum.writeBytes == 22 && sum.readOps == 33 && sum.writeOps == 44);

    auto io = parseProcIo("rchar: 5\nwchar: 6\nsyscr: 1\nsyscw: 1\nread_bytes: 4096\nwrite_bytes: 8192\ncancelled_write_bytes: 0\n");
    assert(io && io->readBytes == 4096 && io->writeBytes == 8192);
    assert(!parseProcIo("rchar: 5\n"));
}

static void testNames()
{
    const QByteArray cmdline("/usr/bin/shelf-activity-monitor\0--flag\0", 40);
    const QStringList argv = parseCmdline(cmdline);
    assert(argv.size() == 2 && argv[0] == u"/usr/bin/shelf-activity-monitor" && argv[1] == u"--flag");
    assert(parseCmdline(QByteArray()).isEmpty());
    // comm is cut to 15 bytes by the kernel: use the executable name when it extends comm
    assert(processDisplayName("shelf-activity-", argv) == u"shelf-activity-monitor");
    assert(processDisplayName("Notes from the ", {u"/home/x/Notes from the race"_s}) == u"Notes from the race");
    const QString arabic = QString::fromUtf8("\u062a\u0642\u0631\u064a\u0631 \u0627\u0644\u0645\u0648\u0633\u0645");
    assert(processDisplayName(arabic.toUtf8().first(15), {u"/home/x/"_s + arabic}) == arabic);   // 15 bytes end in the middle of a letter
    assert(processDisplayName(arabic.toUtf8().first(15), {}) == arabic.first(8));
    assert(processDisplayName("sleep", {u"sleep"_s, u"60"_s}) == u"sleep");
    assert(processDisplayName("kworker/0:1", {}) == u"kworker/0:1");
    assert(processDisplayName("python3", {u"/usr/bin/python3"_s, u"x.py"_s}) == u"python3");
}

static void testHistory()
{
    History h(3);
    assert(h.values().empty());
    h.push(1);
    h.push(2);
    h.push(3);
    h.push(4);
    assert(h.values().size() == 3 && h.values().front() == 2 && h.values().back() == 4 && h.capacity() == 3);
}

static void testFormat()
{
    assert(formatCpuTime(1.47) == u"1.47");
    assert(formatCpuTime(42.384) == u"42.38");
    assert(formatCpuTime(90.56) == u"1:30.56");
    assert(formatCpuTime(602.52) == u"10:02.52");
    assert(formatCpuTime(3723.45) == u"1:02:03.45");
    assert(formatCpuTime(0) == u"0.00");
    assert(formatBytes(0) == u"0 bytes");
    assert(formatBytes(512) == u"512 bytes");
    assert(formatBytes(1536) == u"2 KB");
    assert(formatRate(2048.4) == u"2 KB" && formatRate(-3) == u"0 bytes");   // the label says "/sec"
    assert(formatDuration(8.65) == u"8:39" && formatDuration(0) == u"0:00");
    assert(formatBytes(quint64(12.3 * 1024 * 1024)) == u"12.3 MB");
    assert(formatBytes(16ULL * 1024 * 1024 * 1024) == u"16.00 GB");
    assert(formatCount(2928) == u"2,928" && formatCount(12) == u"12");
    assert(formatPercent(2.0391) == u"2.04%" && formatPercent(96.87) == u"96.87%");
    assert(formatPercentColumn(4.66) == u"4.7" && formatPercentColumn(0) == u"0.0");
}

static void testLive()
{
    QFile actualStat(u"/proc/self/stat"_s), actualStatus(u"/proc/self/status"_s);
    assert(actualStat.open(QIODevice::ReadOnly) && actualStatus.open(QIODevice::ReadOnly));
    auto actual = parseProcStat(actualStat.readAll(), quint64(sysconf(_SC_PAGESIZE)));
    const QByteArray status = actualStatus.readAll();
    assert(actual && actual->ppid == getppid() && parseStatusUid(status) && parseStatusThreads(status).value_or(0) >= 1);
    QFile stat(u"/proc/stat"_s);
    assert(stat.open(QIODevice::ReadOnly));
    const QByteArray statText = stat.readAll();
    assert(parseCpuTimes(statText) && countCpus(statText) >= 1);
    QFile actualMem(u"/proc/meminfo"_s);
    assert(actualMem.open(QIODevice::ReadOnly));
    auto actualMemory = parseMemInfo(actualMem.readAll());
    assert(actualMemory && actualMemory->totalBytes > 0);
    QFile actualDisks(u"/proc/diskstats"_s), actualNet(u"/proc/net/dev"_s);
    assert(actualDisks.open(QIODevice::ReadOnly) && actualNet.open(QIODevice::ReadOnly));
    const auto liveDisks = parseDiskStats(actualDisks.readAll());
    const auto liveInterfaces = parseNetDev(actualNet.readAll());
    assert(!liveDisks.empty() && !liveInterfaces.empty());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    QFile secondDisks(u"/proc/diskstats"_s), secondNet(u"/proc/net/dev"_s);
    assert(secondDisks.open(QIODevice::ReadOnly) && secondNet.open(QIODevice::ReadOnly));
    assert(!ioRates(parseDiskStats(secondDisks.readAll()), liveDisks, 0.1).empty());
    assert(!ioRates(parseNetDev(secondNet.readAll()), liveInterfaces, 0.1).empty());
}

int main()
{
    testProcStat();
    testStatus();
    testStatusMemoryAndSwitches();
    testCores();
    testCpu();
    testMemory();
    testPressure();
    testIo();
    testNames();
    testHistory();
    testFormat();
    testLive();
    return 0;
}
