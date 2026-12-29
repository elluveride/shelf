// Sampler, models, Quit / Force Quit and the inspector against a real child process the test spawns itself
// (`sleep 60`). Only that child is ever signalled; cleanup() kills it if a test bails out early.
#include "dialogs.h"
#include "mainwindow.h"
#include "processcontrol.h"
#include "processmodel.h"
#include "sampler.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeView>

#include <csignal>
#include <pwd.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using am::ProcessModel;

static ProcessRow makeRow(qint64 pid, quint32 uid, const QString &name, const QString &user, double cpu = -1, double seconds = 0,
                          int threads = 0, quint64 memory = 0)
{
    ProcessRow r;
    r.pid = pid;
    r.ppid = 1;
    r.pgrp = pid;
    r.uid = uid;
    r.name = name;
    r.user = user;
    r.cpuPercent = cpu;
    r.cpuSeconds = seconds;
    r.threads = threads;
    r.memoryBytes = memory;
    return r;
}

class TestActivityMonitor : public QObject
{
    Q_OBJECT

private:
    pid_t m_child = 0;
    QStringList m_alerts;   // "<alert objectName>:<button>" clicked by clickWhenModal

    pid_t spawnSleep()
    {
        const pid_t pid = fork();
        if (pid == 0) {
            execlp("sleep", "sleep", "60", static_cast<char *>(nullptr));
            _exit(127);
        }
        // wait until the exec happened (comm switches from this binary's name to "sleep")
        for (int i = 0; i < 200; ++i) {
            QFile comm(u"/proc/%1/comm"_s.arg(pid));
            if (comm.open(QIODevice::ReadOnly) && comm.readAll().trimmed() == "sleep")
                break;
            QTest::qWait(10);
        }
        m_child = pid;
        return pid;
    }

    // Reaps the spawned child; returns the signal that ended it (0 = still running after the timeout).
    int reap(pid_t pid, int timeoutMs = 3000)
    {
        for (int waited = 0; waited < timeoutMs; waited += 10) {
            int status = 0;
            if (waitpid(pid, &status, WNOHANG) == pid) {
                m_child = 0;
                return WIFSIGNALED(status) ? WTERMSIG(status) : -1;
            }
            QTest::qWait(10);
        }
        return 0;
    }

    static QString myName()
    {
        const passwd *pw = getpwuid(getuid());
        return pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(getuid());
    }

    // Clicks a button of the next modal Quit dialog (once it is up).
    void answerQuitDialog(const char *button)
    {
        const QString name = QString::fromLatin1(button);
        QTimer::singleShot(0, this, [this, name] { clickWhenModal(name, 0); });
    }

    void clickWhenModal(const QString &name, int tries)
    {
        if (auto *dialog = qobject_cast<am::AlertDialog *>(QApplication::activeModalWidget())) {
            if (auto *b = dialog->findChild<QAbstractButton *>(name)) {
                m_alerts << dialog->objectName() + u':' + name;
                if (qEnvironmentVariableIsSet("AM_ALERT_GRAB_DIR"))   // visual check: AM_ALERT_GRAB_DIR=<dir>
                    dialog->grab().save(qEnvironmentVariable("AM_ALERT_GRAB_DIR") + u'/'
                                        + (dialog->objectName().isEmpty() ? u"alert"_s : dialog->objectName()) + u".png"_s);
                b->click();
                return;
            }
        }
        if (tries < 200)
            QTimer::singleShot(10, this, [this, name, tries] { clickWhenModal(name, tries + 1); });
    }

private Q_SLOTS:
    void cleanup()
    {
        if (m_child > 0) {   // only ever the child this test spawned
            kill(m_child, SIGKILL);
            waitpid(m_child, nullptr, 0);
            m_child = 0;
        }
    }

    void samplerSeesSpawnedChild()
    {
        const pid_t pid = spawnSleep();
        Sampler sampler;
        QSignalSpy updated(&sampler, &Sampler::updated);
        sampler.sample();
        QTest::qWait(150);
        sampler.sample();
        QCOMPARE(updated.count(), 2);

        const auto row = sampler.process(pid);
        QVERIFY(row);
        QCOMPARE(row->name, u"sleep"_s);
        QCOMPARE(row->ppid, qint64(getpid()));
        QCOMPARE(row->threads, 1);
        QCOMPARE(row->uid, quint32(getuid()));
        QCOMPARE(row->user, myName());
        QVERIFY(row->memoryBytes > 0);
        QVERIFY(row->cpuSeconds >= 0);
        QVERIFY(row->cpuPercent >= 0);   // second sample: a real delta
        QCOMPARE(sampler.commandLine(pid), QStringList({u"sleep"_s, u"60"_s}));

        const SystemSnapshot &sys = sampler.system();
        QVERIFY(sys.processes >= 2);
        QVERIFY(sys.threads >= sys.processes);
        QVERIFY(sys.cpu);
        QVERIFY(qAbs(sys.cpu->system + sys.cpu->user + sys.cpu->idle - 100.0) < 0.01);
        QVERIFY(sys.memory && sys.memory->totalBytes > 0);
        QVERIFY(sys.diskAvailable && sys.netAvailable);
        QVERIFY(sys.netRate);
        QCOMPARE(int(sampler.history(Sampler::Series::CpuUser).values().size()), 1);
        QVERIFY(!sampler.interfaces().empty());
    }

    void modelColumnsPerTab()
    {
        auto titles = [](const QList<ProcessModel::Column> &cols) {
            QStringList t;
            for (auto c : cols)
                t << ProcessModel::title(c);
            return t;
        };
        QCOMPARE(titles(ProcessModel::cpuColumns()),
                 QStringList({u"Process Name"_s, u"% CPU"_s, u"CPU Time"_s, u"Threads"_s, u"PID"_s, u"User"_s}));
        QCOMPARE(titles(ProcessModel::memoryColumns()),
                 QStringList({u"Process Name"_s, u"Memory"_s, u"Threads"_s, u"PID"_s, u"User"_s}));
        QCOMPARE(titles(ProcessModel::diskColumns()),
                 QStringList({u"Process Name"_s, u"Bytes Written"_s, u"Bytes Read"_s, u"PID"_s, u"User"_s}));
    }

    void modelUpdatesInPlace()
    {
        ProcessModel model(ProcessModel::cpuColumns());
        ProcessRow a = makeRow(10, 1000, u"alpha"_s, u"tanner"_s, 4.66, 90.56, 3, 1024);
        ProcessRow b = makeRow(20, 0, u"beta"_s, u"root"_s, -1, 1.47, 1, 2048);
        model.setRows({a, b});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(0, 1), Qt::DisplayRole).toString(), u"4.7"_s);
        QCOMPARE(model.data(model.index(0, 2), Qt::DisplayRole).toString(), u"1:30.56"_s);
        QCOMPARE(model.data(model.index(0, 3), Qt::DisplayRole).toString(), u"3"_s);
        QCOMPARE(model.data(model.index(0, 4), Qt::DisplayRole).toString(), u"10"_s);
        QCOMPARE(model.data(model.index(0, 5), Qt::DisplayRole).toString(), u"tanner"_s);
        QCOMPARE(model.data(model.index(1, 1), Qt::DisplayRole).toString(), u"\u2013"_s);   // no CPU delta yet
        QCOMPARE(model.data(model.index(0, 1), am::SortRole).toDouble(), 4.66);
        QCOMPARE(model.data(model.index(1, 0), am::PidRole).toLongLong(), 20);
        QVERIFY(model.data(model.index(0, 1), Qt::TextAlignmentRole).value<Qt::Alignment>() & Qt::AlignRight);

        QPersistentModelIndex beta(model.index(1, 0));
        ProcessRow c = makeRow(30, 1000, u"gamma"_s, u"tanner"_s, 0.0, 0.0, 1, 0);
        a.cpuPercent = 12.0;
        model.setRows({c, b});   // alpha exited, gamma started
        QCOMPARE(model.rowCount(), 2);
        QVERIFY(beta.isValid());
        QCOMPARE(beta.data(am::PidRole).toLongLong(), 20);
        QStringList names;
        for (int r = 0; r < model.rowCount(); ++r)
            names << model.index(r, 0).data().toString();
        names.sort();
        QCOMPARE(names, QStringList({u"beta"_s, u"gamma"_s}));
    }

    void filterSearchAndMine()
    {
        ProcessModel model(ProcessModel::cpuColumns());
        model.setRows({makeRow(10, 1000, u"Safari"_s, u"tanner"_s), makeRow(20, 0, u"kworker"_s, u"root"_s),
                       makeRow(1234, 1000, u"fish"_s, u"tanner"_s)});
        am::ProcessFilter filter;
        filter.setSourceModel(&model);
        QCOMPARE(filter.rowCount(), 3);
        filter.setSearch(u"saf"_s);
        QCOMPARE(filter.rowCount(), 1);
        filter.setSearch(u"1234"_s);
        QCOMPARE(filter.rowCount(), 1);
        filter.setSearch({});
        filter.setOnlyUid(1000);
        QCOMPARE(filter.rowCount(), 2);
        filter.setOnlyUid(std::nullopt);
        filter.sort(model.columnOf(ProcessModel::Column::Pid), Qt::DescendingOrder);
        QCOMPARE(filter.index(0, 0).data().toString(), u"fish"_s);
    }

    void quitSendsSigterm()
    {
        const pid_t pid = spawnSleep();
        QVERIFY(am::quitProcess(pid, am::QuitMode::Quit));
        QCOMPARE(reap(pid), SIGTERM);
    }

    void forceQuitSendsSigkill()
    {
        const pid_t pid = spawnSleep();
        QVERIFY(am::quitProcess(pid, am::QuitMode::ForceQuit));
        QCOMPARE(reap(pid), SIGKILL);
    }

    void quitRefusesInitAndSelf()
    {
        QString error;
        QVERIFY(!am::quitProcess(1, am::QuitMode::Quit, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!am::quitProcess(getpid(), am::QuitMode::ForceQuit));
        QVERIFY(!am::quitProcess(0, am::QuitMode::Quit));
    }

    void windowDefaults()
    {
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QCOMPARE(w.currentTab(), am::MainWindow::Tab::Cpu);   // opens on CPU, like macOS
        QCOMPARE(w.tabTitles(), QStringList({u"CPU"_s, u"Memory"_s, u"Energy"_s, u"Disk"_s, u"Network"_s}));
        QCOMPARE(w.subtitle(), u"All Processes"_s);
        w.resize(960, 700);   // the offscreen screen is only 800 px wide; the title hides when there is no room
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        bool subtitleShown = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            subtitleShown |= l->text() == u"All Processes" && l->isVisible();
        QVERIFY(subtitleShown);
        w.setFilter(am::MainWindow::Filter::MyProcesses);
        QCOMPARE(w.subtitle(), u"My Processes"_s);
        QTreeView *cpu = w.table(am::MainWindow::Tab::Cpu);
        QVERIFY(cpu && cpu->isSortingEnabled() && cpu->alternatingRowColors() && cpu->rootIsDecorated() == false);
        QCOMPARE(cpu->model()->headerData(1, Qt::Horizontal).toString(), u"% CPU"_s);
        QVERIFY(!w.table(am::MainWindow::Tab::Energy));   // honest "unavailable" page, no fake table
        w.setCurrentTab(am::MainWindow::Tab::Network);
        QCOMPARE(w.currentTab(), am::MainWindow::Tab::Network);
    }

    void stopButtonQuitFlow_data()
    {
        QTest::addColumn<QString>("button");
        QTest::addColumn<int>("signal");
        QTest::newRow("cancel") << u"cancel"_s << 0;
        QTest::newRow("quit") << u"quit"_s << int(SIGTERM);
        QTest::newRow("forceQuit") << u"forceQuit"_s << int(SIGKILL);
    }

    void stopButtonQuitFlow()
    {
        QFETCH(QString, button);
        QFETCH(int, signal);
        const pid_t pid = spawnSleep();
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QVERIFY(w.selectPid(pid));
        QCOMPARE(w.selectedPid(), std::optional<qint64>(pid));
        answerQuitDialog(button.toLatin1().constData());
        w.quitSelected();
        QCOMPARE(reap(pid, signal ? 3000 : 300), signal);
    }

    // A process we may not signal (init) gets a Golden Gate alert, not a QMessageBox.
    void quitFailureShowsAlert()
    {
        if (geteuid() == 0)
            QSKIP("running as root: would really signal pid 1");
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        if (!w.selectPid(1))
            QSKIP("pid 1 not visible here");
        m_alerts.clear();
        answerQuitDialog("quit");   // QuitDialog: Quit
        QTimer::singleShot(50, this, [this] { clickWhenModal(u"ok"_s, 0); });   // then the failure alert: OK
        w.quitSelected();
        QCOMPARE(m_alerts, (QStringList{u":quit"_s, u"quitFailedAlert:ok"_s}));
    }

    void inspectorShowsProcess()
    {
        const pid_t pid = spawnSleep();
        Sampler sampler;
        sampler.sample();
        am::InspectorWindow inspector(&sampler, pid);
        QVERIFY(inspector.field(u"parent"_s).contains(QString::number(getpid())));
        QVERIFY(inspector.field(u"user"_s).contains(myName()));
        QCOMPARE(inspector.field(u"threads"_s), u"1"_s);
        QCOMPARE(inspector.field(u"command"_s), u"sleep 60"_s);
        QVERIFY(!inspector.field(u"memory"_s).isEmpty());
        QVERIFY(inspector.windowTitle().contains(u"sleep"_s) && inspector.windowTitle().contains(QString::number(pid)));

        am::MainWindow w(&sampler);
        QVERIFY(w.selectPid(pid));
        am::InspectorWindow *fromWindow = w.inspectSelected();
        QVERIFY(fromWindow && fromWindow->pid() == pid);
    }

    // Other drivers, on made-up /sys and /proc trees
    void gpuDrivers()
    {
        QTemporaryDir t;
        const auto put = [&](const QString &file, const QByteArray &text) {
            QDir().mkpath(QFileInfo(t.filePath(file)).path());
            QFile f(t.filePath(file));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        const auto card = [&](const QString &sys, int n, const QString &pci, const QString &driver) {
            const QString dev = sys + u"/devices/"_s + pci;
            QDir().mkpath(t.filePath(dev));
            QDir().mkpath(t.filePath(sys + u"/drivers/"_s + driver));
            QDir().mkpath(t.filePath(sys + u"/class/drm/card%1"_s.arg(n)));
            QVERIFY(QFile::link(t.filePath(dev), t.filePath(sys + u"/class/drm/card%1/device"_s.arg(n))));
            QVERIFY(QFile::link(t.filePath(sys + u"/drivers/"_s + driver), t.filePath(dev + u"/driver"_s)));
        };
        QVERIFY(!GpuMemory(t.filePath(u"none"_s), t.filePath(u"proc"_s)).read());

        card(u"amd"_s, 0, u"0000:0a:00.0"_s, u"amdgpu"_s);   // the one in the processor, and a real one
        card(u"amd"_s, 1, u"0000:03:00.0"_s, u"amdgpu"_s);
        put(u"amd/devices/0000:0a:00.0/mem_info_vram_total"_s, "536870912\n");
        put(u"amd/devices/0000:03:00.0/mem_info_vram_total"_s, "8589934592\n");
        put(u"amd/devices/0000:03:00.0/mem_info_vram_used"_s, "2147483648\n");
        put(u"amd/devices/0000:03:00.0/gpu_busy_percent"_s, "64\n");
        GpuMemory amd(t.filePath(u"amd"_s), t.filePath(u"proc"_s));
        auto r = amd.read();
        QVERIFY(r && r->total == 8589934592u && r->used == 2147483648u && r->load == 64.0);
        put(u"amd/devices/0000:03:00.0/power/runtime_status"_s, "suspended\n");
        r = amd.read();
        QVERIFY(r && r->asleep && !r->total && !r->load);

        card(u"nv"_s, 0, u"0000:00:02.0"_s, u"i915"_s);   // a laptop with two
        card(u"nv"_s, 1, u"0000:01:00.0"_s, u"nvidia"_s);
        r = GpuMemory(t.filePath(u"nv"_s), t.filePath(u"proc"_s), FAKE_NVML).read();
        QVERIFY(r && r->driver == u"nvidia"_s && r->total == 12ull << 30 && r->used == 3ull << 30 && r->load == 37.0);
        r = GpuMemory(t.filePath(u"nv"_s), t.filePath(u"proc"_s), "no-such-library.so").read();   // then the other card
        QVERIFY(r && r->driver == u"i915"_s && !r->total && !r->load);

        QDir().mkpath(t.filePath(u"proc/77/fd"_s));
        for (const char *fd : {"4", "5"})   // the same client twice
            QVERIFY(::symlink("/dev/dri/renderD128", QFile::encodeName(t.filePath(u"proc/77/fd/"_s + QLatin1StringView(fd))).constData()) == 0);
        const auto intel = [&](const QByteArray &numbers) {
            for (const char *fd : {"4", "5"})
                put(u"proc/77/fdinfo/"_s + QLatin1StringView(fd), "pos:\t0\ndrm-pdev:\t0000:00:02.0\ndrm-client-id:\t9\n" + numbers);
        };
        GpuMemory i915(t.filePath(u"nv"_s), t.filePath(u"proc"_s), "no-such-library.so");
        intel("drm-engine-render:\t1000000000 ns\ndrm-engine-video:\t0 ns\ndrm-engine-capacity-video:\t2\n");
        r = i915.read(1000, true);
        QVERIFY(r && !r->load);
        intel("drm-engine-render:\t1500000000 ns\ndrm-engine-video:\t1000000000 ns\ndrm-engine-capacity-video:\t2\n");
        r = i915.read(3000, true);
        QVERIFY(r && r->load && qRound(*r->load) == 25);
        GpuMemory xe(t.filePath(u"nv"_s), t.filePath(u"proc"_s), "no-such-library.so");
        intel("drm-cycles-rcs:\t100\ndrm-total-cycles-rcs:\t1000\n");
        QVERIFY(!xe.read(1000, true)->load);
        intel("drm-cycles-rcs:\t500\ndrm-total-cycles-rcs:\t2000\n");
        r = xe.read(2000, true);
        QVERIFY(r->load && qRound(*r->load) == 40);
    }

    // real numbers or none: what the driver says when it is asked directly, never anything on a made-up /proc
    void gpuMemory()
    {
        GpuMemory gpu;
        const auto now = gpu.read();
        if (now)
            QVERIFY(now->used <= now->total && (now->total > (1u << 26) || now->load || now->asleep || now->driver.startsWith(u'i') || now->driver == u"xe"));
        Sampler sampler;
        sampler.sample();
        QCOMPARE(sampler.system().gpuMemory.has_value(), now.has_value());
        QCOMPARE(sampler.history(Sampler::Series::GpuMemory).values().size(), size_t(now && now->total ? 1 : 0));
        am::GpuHistoryWindow w(&sampler);
        const QString note = w.findChild<QLabel *>(u"gpuNote"_s)->text();
        QCOMPARE(note.contains(u"unavailable"_s), !now.has_value());
        QTemporaryDir empty;
        Sampler other(empty.path());
        other.sample();
        QVERIFY(!other.system().gpuMemory);
    }
};

QTEST_MAIN(TestActivityMonitor)
#include "tst_activitymonitor.moc"
