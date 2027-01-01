// Sampler, models, Quit / Force Quit and the inspector against a real child process the test spawns itself
// (`sleep 60`). Only that child is ever signalled; cleanup() kills it if a test bails out early.
#include "appicons.h"
#include "appindex.h"
#include "chrome.h"
#include "cpuwindows.h"
#include "dialogs.h"
#include "dockicon.h"
#include "gpuclients.h"
#include "mainwindow.h"
#include "openfiles.h"
#include "overlayscroll.h"
#include "power.h"
#include "processcontrol.h"
#include "processmodel.h"
#include "sampler.h"
#include "samplereport.h"
#include "samplewindow.h"
#include "summarypanel.h"
#include "tableview.h"
#include "theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QHeaderView>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTcpServer>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeView>

#include <csignal>
#include <sys/prctl.h>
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

    static QAction *command(const am::MainWindow &w, const QString &text)   // of any menu
    {
        for (QMenu *m : w.menuBar()->findChildren<QMenu *>())
            for (QAction *a : m->actions())
                if (a->text() == text)
                    return a;
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase()   // the window keeps its columns in a settings file
    {
        static QTemporaryDir home;
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    }

    void init() { QFile::remove(qEnvironmentVariable("XDG_CONFIG_HOME") + u"/shelf/activity-monitor.conf"_s); }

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
                 QStringList({u"Process Name"_s, u"% CPU"_s, u"CPU Time"_s, u"Threads"_s, u"Kind"_s, u"% GPU"_s, u"GPU Time"_s, u"PID"_s}));
        QCOMPARE(titles(ProcessModel::memoryColumns()),
                 QStringList({u"Process Name"_s, u"Memory"_s, u"Threads"_s, u"PID"_s, u"User"_s}));
        QCOMPARE(titles(ProcessModel::diskColumns()),
                 QStringList({u"Process Name"_s, u"Bytes Written"_s, u"Bytes Read"_s, u"PID"_s, u"User"_s}));
        QCOMPARE(titles(ProcessModel::energyColumns()), QStringList({u"Process Name"_s, u"Energy Impact"_s, u"Preventing Sleep"_s, u"User"_s}));
        // what can be chosen: every column once, the tab's own first
        const auto all = ProcessModel::all(ProcessModel::diskColumns());
        QCOMPARE(all.mid(0, 5), ProcessModel::diskColumns());
        QStringList once = titles(all);
        QCOMPARE(once.removeDuplicates(), 0);
        for (const auto c : ProcessModel::cpuColumns())
            QVERIFY(all.contains(c));
    }

    void modelUpdatesInPlace()
    {
        using C = ProcessModel::Column;
        ProcessModel model({C::Name, C::Cpu, C::CpuTime, C::Threads, C::Pid, C::User});
        ProcessRow a = makeRow(10, 1000, u"alpha"_s, u"taylor"_s, 4.66, 90.56, 3, 1024);
        ProcessRow b = makeRow(20, 0, u"beta"_s, u"root"_s, -1, 1.47, 1, 2048);
        model.setRows({a, b});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(0, 1), Qt::DisplayRole).toString(), u"4.7"_s);
        QCOMPARE(model.data(model.index(0, 2), Qt::DisplayRole).toString(), u"1:30.56"_s);
        QCOMPARE(model.data(model.index(0, 3), Qt::DisplayRole).toString(), u"3"_s);
        QCOMPARE(model.data(model.index(0, 4), Qt::DisplayRole).toString(), u"10"_s);
        QCOMPARE(model.data(model.index(0, 5), Qt::DisplayRole).toString(), u"taylor"_s);
        QCOMPARE(model.data(model.index(1, 1), Qt::DisplayRole).toString(), u"\u2013"_s);   // no CPU delta yet
        QCOMPARE(model.data(model.index(0, 1), am::SortRole).toDouble(), 4.66);
        QCOMPARE(model.data(model.index(1, 0), am::PidRole).toLongLong(), 20);
        QVERIFY(model.data(model.index(0, 1), Qt::TextAlignmentRole).value<Qt::Alignment>() & Qt::AlignRight);

        QPersistentModelIndex beta(model.index(1, 0));
        ProcessRow c = makeRow(30, 1000, u"gamma"_s, u"taylor"_s, 0.0, 0.0, 1, 0);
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
        model.setRows({makeRow(10, 1000, u"Safari"_s, u"taylor"_s), makeRow(20, 0, u"kworker"_s, u"root"_s),
                       makeRow(1234, 1000, u"fish"_s, u"taylor"_s)});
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
        QVERIFY(!am::quitProcess(-1, am::QuitMode::Quit));   // kill(-1) would reach everything
        QVERIFY(!am::sendSignal(1, SIGHUP, 0));
    }

    // The process that was clicked is gone and its pid belongs to another one: nothing is sent
    void quitKnowsAReusedPid()
    {
        const pid_t pid = spawnSleep();
        Sampler sampler;
        sampler.sample();
        const quint64 started = sampler.process(pid)->startTicks;
        QVERIFY(started > 0);
        QString error;
        QVERIFY(!am::quitProcess(pid, am::QuitMode::ForceQuit, &error, started + 1));
        QCOMPARE(error, u"It has already quit."_s);
        QCOMPARE(reap(pid, 200), 0);   // still there
        QVERIFY(am::quitProcess(pid, am::QuitMode::Quit, &error, started));
        QCOMPARE(reap(pid), SIGTERM);
    }

    void sendSignalToProcess_data()
    {
        QTest::addColumn<QString>("button");
        QTest::addColumn<int>("signal");
        QTest::newRow("cancel") << u"cancel"_s << 0;
        QTest::newRow("send") << u"send"_s << int(SIGHUP);   // the first of the list
    }

    void sendSignalToProcess()
    {
        QFETCH(QString, button);
        QFETCH(int, signal);
        const pid_t pid = spawnSleep();
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QVERIFY(!command(w, u"Send Signal to Process\u2026"_s)->isEnabled());   // nothing is selected
        QVERIFY(w.selectPid(pid));
        QVERIFY(command(w, u"Send Signal to Process\u2026"_s)->isEnabled());
        answerQuitDialog(button.toLatin1().constData());
        w.signalSelected();
        QCOMPARE(reap(pid, signal ? 3000 : 300), signal);
    }

    void windowDefaults()
    {
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QCOMPARE(w.currentTab(), am::MainWindow::Tab::Cpu);   // opens on CPU, like macOS
        QCOMPARE(w.tabTitles(), QStringList({u"CPU"_s, u"Memory"_s, u"Energy"_s, u"Disk"_s, u"Network"_s}));
        QCOMPARE(w.subtitle(), u"My Processes"_s);
        w.resize(960, 700);   // the offscreen screen is only 800 px wide; the title hides when there is no room
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        bool subtitleShown = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            subtitleShown |= l->text() == u"My Processes" && l->isVisible();
        QVERIFY(subtitleShown);
        for (int r = 0; r < w.table(am::MainWindow::Tab::Cpu)->model()->rowCount(); ++r)
            QCOMPARE(w.table(am::MainWindow::Tab::Cpu)->model()->index(r, 0).data(am::UidRole).toUInt(), quint32(getuid()));
        w.setShow(am::ProcessFilter::Show::All);
        QCOMPARE(w.subtitle(), u"All Processes"_s);
        QTreeView *cpu = w.table(am::MainWindow::Tab::Cpu);
        QVERIFY(cpu && cpu->isSortingEnabled() && cpu->alternatingRowColors() && cpu->rootIsDecorated() == false);
        QCOMPARE(cpu->model()->headerData(1, Qt::Horizontal).toString(), u"% CPU"_s);
        w.setCurrentTab(am::MainWindow::Tab::Network);
        QCOMPARE(w.currentTab(), am::MainWindow::Tab::Network);
        QCOMPARE(w.subtitle(), u"Network Interfaces"_s);   // the list isn't one of processes
        QVERIFY(!command(w, u"My Processes"_s)->isEnabled());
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
        w.setShow(am::ProcessFilter::Show::All);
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
        for (const char *key : {"real", "virtual", "shared", "private", "swapped", "cpuTime", "switches", "faults", "pageIns", "kind", "group"})
            QVERIFY2(!inspector.field(QString::fromLatin1(key)).isEmpty(), key);
        QVERIFY(inspector.field(u"real"_s) != u"0 bytes"_s);
        auto *tabs = inspector.findChild<am::SegmentedControl *>();
        QCOMPARE(tabs->labels(), QStringList({u"Memory"_s, u"Statistics"_s, u"Open Files and Ports"_s}));
        QVERIFY(inspector.field(u"files"_s).isEmpty());   // read only when somebody looks
        tabs->setCurrentIndex(2);
        QVERIFY(inspector.field(u"files"_s).contains(u"/sleep"_s));
        QVERIFY(inspector.windowTitle().contains(u"sleep"_s) && inspector.windowTitle().contains(QString::number(pid)));

        am::MainWindow w(&sampler);
        QVERIFY(w.selectPid(pid));
        am::InspectorWindow *fromWindow = w.inspectSelected();
        QVERIFY(fromWindow && fromWindow->pid() == pid);
    }

    void sampleSaysWhatAProcessDoes()
    {
        const std::atomic<bool> go{false}, stop{true};
        const pid_t pid = spawnSleep();
        Sampler sampler;
        sampler.sample();
        const quint64 ticks = sampler.process(pid)->startTicks;
        const auto idle = am::sampleProcess(pid, ticks, 200, 10, go);
        QCOMPARE(idle.end, am::ProcessSample::End::Complete);
        QCOMPARE(idle.threads.size(), 1);
        QVERIFY(idle.looks > 5 && idle.threads[0].looks == idle.looks);
        QString text = am::sampleReport(u"sleep"_s, pid, idle, {{}, u"Because."_s});
        QVERIFY2(text.contains(u"It was idle"_s) && text.contains(u"for a set time to pass"_s) && text.contains(u"Not shown. Because."_s), qPrintable(text));
        QCOMPARE(am::sampleProcess(pid, ticks + 1, 200, 10, go).end, am::ProcessSample::End::Exited);   // another process with that pid
        QCOMPARE(am::sampleProcess(pid, ticks, 200, 10, stop).end, am::ProcessSample::End::Cancelled);
        ::kill(pid, SIGSTOP);
        QTest::qWait(30);
        text = am::sampleReport(u"sleep"_s, pid, am::sampleProcess(pid, ticks, 60, 10, go), {});
        QVERIFY2(text.contains(u"It is stopped"_s), qPrintable(text));
        ::kill(pid, SIGCONT);

        // the window, and its file
        am::MainWindow w(&sampler);
        am::SampleWindow *s = w.samplePid(pid);
        QVERIFY(s && s->report().isEmpty() && !s->findChild<QAbstractButton *>(u"saveSample"_s)->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(!s->report().isEmpty(), 20000);
        QVERIFY2(s->report().contains(u"THREADS"_s) && s->report().contains(u"CALL STACKS"_s), qPrintable(s->report()));
        QTemporaryDir dir;
        qputenv("XDG_STATE_HOME", dir.path().toUtf8());
        QString error;
        QVERIFY2(s->saveTo(dir.filePath(u"s.txt"_s), &error), qPrintable(error));
        QFile f(dir.filePath(u"s.txt"_s));
        QVERIFY(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()) == s->report());
        QVERIFY(!s->saveTo(dir.filePath(u"no/where/s.txt"_s), &error) && !error.isEmpty());
        ::kill(pid, SIGKILL);
        reap(pid);
        sampler.sample();
        QVERIFY(!w.samplePid(pid));
    }

    void sampleOfABusyProcess()
    {
        const pid_t pid = fork();
        if (pid == 0) {
            ::prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);   // lets eu-stack in where the system wouldn't
            for (volatile quint64 i = 0;; ++i) { }
        }
        m_child = pid;
        QTest::qWait(50);
        Sampler sampler;
        sampler.sample();
        const quint64 ticks = sampler.process(pid)->startTicks;
        const std::atomic<bool> go{false};
        const QString text = am::sampleReport(u"busy"_s, pid, am::sampleProcess(pid, ticks, 400, 10, go), {});
        QVERIFY2(text.contains(u"Its one thread worked"_s), qPrintable(text));
        QVERIFY(am::callStacks(pid, ticks, u"no-such-tool"_s).why.contains(u"elfutils"_s));
        QCOMPARE(am::callStacks(pid, ticks + 1).text, QString());
        if (QStandardPaths::findExecutable(u"eu-stack"_s).isEmpty())
            QSKIP("needs eu-stack");
        const am::CallStacks stacks = am::callStacks(pid, ticks);
        QVERIFY2(stacks.text.contains(u"#0"_s) || !stacks.why.isEmpty(), qPrintable(stacks.why));
        qInfo("%s", qPrintable(stacks.text.left(300) + stacks.why));
        sampler.sample();
        QCOMPARE(sampler.process(pid)->state, 'R');   // it goes on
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

    // ---- what Activity Monitor has of macOS's
    void columnsAreChosenAndKept()
    {
        using Tab = am::MainWindow::Tab;
        const QStringList first{u"Process Name"_s, u"% CPU"_s, u"CPU Time"_s, u"Threads"_s, u"Kind"_s, u"% GPU"_s, u"GPU Time"_s, u"PID"_s};
        Sampler sampler;
        sampler.sample();
        {
            am::MainWindow w(&sampler);
            w.resize(960, 770);
            w.show();
            QCOMPARE(w.shownColumns(Tab::Cpu), first);
            const auto total = [&w](Tab t) {
                const QHeaderView *h = w.table(t)->header();
                int sum = 0;
                for (int i = 0; i < h->count(); ++i)
                    sum += h->isSectionHidden(i) ? 0 : h->sectionSize(i);
                return sum + (ShelfScroll::Prefs::instance()->always() ? 27 : 2);   // the room of bars that are always there
            };
            for (const Tab t : {Tab::Cpu, Tab::Memory, Tab::Energy, Tab::Disk, Tab::Network}) {   // the columns fill the window
                w.setCurrentTab(t);
                QCoreApplication::processEvents();
                QVERIFY2(std::abs(total(t) - w.width()) <= 1, qPrintable(QString::number(total(t))));
            }
            w.setCurrentTab(Tab::Cpu);

            // the header's menu is View > Columns
            QMenu *columns = nullptr;
            for (QMenu *m : w.menuBar()->findChildren<QMenu *>())
                if (m->title() == u"Columns")
                    columns = m;
            QVERIFY(columns);
            QStringList ticked;
            QAction *user = nullptr;
            for (QAction *a : columns->actions()) {
                if (a->isChecked())
                    ticked << a->text();
                if (a->text() == u"User")
                    user = a;
                QVERIFY(a->text() != u"Process Name");   // it can't be taken away
            }
            QCOMPARE(ticked, first.mid(1));
            QVERIFY(user && !user->isChecked());
            user->trigger();
            QTRY_VERIFY(w.shownColumns(Tab::Cpu).contains(u"User"_s));
            w.setColumnShown(Tab::Cpu, u"gpuTime"_s, false);
            w.setColumnShown(Tab::Cpu, u"name"_s, false);
            QVERIFY(w.shownColumns(Tab::Cpu).contains(u"Process Name"_s));
            QVERIFY(std::abs(total(Tab::Cpu) - w.width()) <= 1);
            QHeaderView *h = w.table(Tab::Cpu)->header();
            h->moveSection(h->visualIndex(2), 1);   // CPU Time before % CPU
            w.table(Tab::Cpu)->sortByColumn(2, Qt::AscendingOrder);
            w.setShow(am::ProcessFilter::Show::Active);
            w.close();
        }
        am::MainWindow again(&sampler);
        QCOMPARE(again.shownColumns(Tab::Cpu).mid(0, 3), QStringList({u"Process Name"_s, u"CPU Time"_s, u"% CPU"_s}));
        QVERIFY(again.shownColumns(Tab::Cpu).contains(u"User"_s) && !again.shownColumns(Tab::Cpu).contains(u"GPU Time"_s));
        QCOMPARE(again.table(Tab::Cpu)->header()->sortIndicatorSection(), 2);
        QCOMPARE(again.table(Tab::Cpu)->header()->sortIndicatorOrder(), Qt::AscendingOrder);
        QCOMPARE(again.subtitle(), u"Active Processes"_s);
        QCOMPARE(again.shownColumns(Tab::Memory), QStringList({u"Process Name"_s, u"Memory"_s, u"Threads"_s, u"PID"_s, u"User"_s}));
    }

    void aBrokenSettingsFileIsHarmless()
    {
        const QString path = qEnvironmentVariable("XDG_CONFIG_HOME") + u"/shelf/activity-monitor.conf"_s;
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Columns]\ncpu=name:-5, cpu:99999, cpu:3, nonsense:70, pid\nmemory=pid:50\n[Sort]\ncpu=what, down\n[View]\nshow=\ndockIcon=77\nupdateSeconds=0\n");
        f.close();
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QCOMPARE(w.shownColumns(am::MainWindow::Tab::Cpu), QStringList({u"Process Name"_s, u"% CPU"_s, u"PID"_s}));
        QCOMPARE(w.shownColumns(am::MainWindow::Tab::Memory).size(), 5);   // no name column: not one of ours, left alone
        QCOMPARE(w.subtitle(), u"My Processes"_s);
        QCOMPARE(sampler.interval(), 5000);
    }

    void menusAsOnMacOS()
    {
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QStringList titles;
        for (QAction *a : w.menuBar()->actions())
            titles << a->text();
        QCOMPARE(titles, QStringList({u"File"_s, u"Edit"_s, u"View"_s, u"Window"_s}));
        for (const auto &[text, key] : {std::pair{u"Inspect Process"_s, u"Ctrl+I"_s}, {u"Quit Process\u2026"_s, u"Ctrl+Alt+Q"_s}, {u"CPU Usage"_s, u"Ctrl+2"_s},
                                        {u"CPU History"_s, u"Ctrl+3"_s}, {u"GPU History"_s, u"Ctrl+4"_s}, {u"Clear CPU History"_s, u"Ctrl+K"_s}}) {
            QAction *a = command(w, text);
            QVERIFY2(a, qPrintable(text));
            QCOMPARE(a->shortcut().toString(QKeySequence::PortableText), key);
        }
        for (const auto &text : {u"Inspect Process"_s, u"Quit Process\u2026"_s, u"Sample Process"_s, u"Show Deltas for Process"_s})
            QVERIFY(!command(w, text)->isEnabled());   // nothing is selected
        // no command may hide another's shortcut
        QHash<QString, QString> keys;
        for (QAction *a : w.actions())
            for (const QKeySequence &k : a->shortcuts()) {
                QVERIFY2(!keys.contains(k.toString()), qPrintable(a->text() + u" and " + keys.value(k.toString())));
                keys.insert(k.toString(), a->text());
            }
        command(w, u"Very often (1 sec)"_s)->trigger();
        QCOMPARE(sampler.interval(), 1000);
        command(w, u"System Processes"_s)->trigger();
        QCOMPARE(w.subtitle(), u"System Processes"_s);
    }

    void selectionAndCopy()
    {
        const pid_t pid = spawnSleep();
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        w.show();
        QVERIFY(w.selectPid(pid));
        command(w, u"Copy"_s)->trigger();
        const QStringList cells = QApplication::clipboard()->text().split(u'\t');
        QCOMPARE(cells.size(), w.shownColumns(am::MainWindow::Tab::Cpu).size());
        QCOMPARE(cells.first(), u"sleep"_s);
        QCOMPARE(cells.last(), QString::number(pid));
        w.setShow(am::ProcessFilter::Show::Selected);
        QCOMPARE(w.table(am::MainWindow::Tab::Cpu)->model()->rowCount(), 1);
        w.setShow(am::ProcessFilter::Show::Mine);
        w.table(am::MainWindow::Tab::Cpu)->selectAll();
        QVERIFY(!w.selectedPid());   // Quit is for one process
        QVERIFY(!command(w, u"Quit Process\u2026"_s)->isEnabled());
    }

    void filtersOfTheViewMenu()
    {
        using S = am::ProcessFilter::Show;
        const quint32 me = getuid(), other = me + 1;
        ProcessModel model(ProcessModel::cpuColumns());
        ProcessRow app = makeRow(100, me, u"Files"_s, u"me"_s, 3);
        app.app.icon = ProcessIcon::App;
        model.setRows({makeRow(1, 0, u"init"_s, u"root"_s, 0), app, makeRow(101, me, u"idler"_s, u"me"_s, 0), makeRow(102, other, u"theirs"_s, u"you"_s, 1)});
        am::ProcessFilter filter;
        filter.setSourceModel(&model);
        filter.sort(0);
        const auto names = [&](S show, const QSet<qint64> &selected = {}) {
            filter.setShow(show, selected);
            QStringList n;
            for (int r = 0; r < filter.rowCount(); ++r)
                n << filter.index(r, 0).data().toString();
            return n.join(u' ');
        };
        QCOMPARE(names(S::All), u"Files idler init theirs"_s);
        QCOMPARE(names(S::Mine), u"Files idler"_s);
        QCOMPARE(names(S::System), u"init"_s);
        QCOMPARE(names(S::Active), u"Files theirs"_s);
        QCOMPARE(names(S::Inactive), u"idler init"_s);
        QCOMPARE(names(S::Windowed), u"Files"_s);
        QCOMPARE(names(S::Selected, {101}), u"idler"_s);
        QCOMPARE(names(S::Gpu), QString());   // no driver told anything
        QVERIFY(names(S::OtherUsers).contains(u"theirs"_s) && !names(S::OtherUsers).contains(u"Files"_s));
    }

    void hierarchy()
    {
        ProcessModel model(ProcessModel::cpuColumns());
        const auto child = [](qint64 pid, qint64 parent, const QString &name, double cpu) {
            ProcessRow r = makeRow(pid, 1000, name, u"me"_s, cpu);
            r.ppid = parent;
            return r;
        };
        model.setRows({child(5, 2, u"c"_s, 9), child(1, 0, u"top"_s, 0), child(2, 1, u"a"_s, 1), child(3, 1, u"b"_s, 5), child(9, 777, u"orphan"_s, 2)});
        am::ProcessFilter filter;
        filter.setSourceModel(&model);
        filter.sort(1, Qt::DescendingOrder);
        filter.setShow(am::ProcessFilter::Show::Tree);
        const auto seen = [&] {
            QStringList n;
            for (int r = 0; r < filter.rowCount(); ++r)
                n << QString::number(filter.index(r, 0).data(am::DepthRole).toInt()) + filter.index(r, 0).data().toString();
            return n.join(u' ');
        };
        QCOMPARE(seen(), u"0orphan 0top 1b 1a 2c"_s);   // brothers by % CPU, children under their parents
        filter.sort(1, Qt::AscendingOrder);
        QCOMPARE(seen(), u"0top 1a 2c 1b 0orphan"_s);
        filter.setExpanded(2, false);
        QCOMPARE(seen(), u"0top 1a 1b 0orphan"_s);
        QCOMPARE(filter.index(1, 0).data(am::ExpandedRole), QVariant(false));
        QVERIFY(!filter.index(2, 0).data(am::ExpandedRole).isValid());   // no children, no arrow
        filter.setExpanded(2, true);
        filter.setSearch(u"c"_s);   // its parents don't match
        QCOMPARE(seen(), u"0c"_s);
    }

    void deltasCountFromNow()
    {
        using C = ProcessModel::Column;
        ProcessModel model({C::Name, C::CpuTime, C::BytesWritten});
        ProcessRow r = makeRow(50, 1000, u"x"_s, u"me"_s, 1, 100);
        r.startTicks = 7;
        r.io = IoCounters{};
        r.io->writeBytes = 5000;
        model.setRows({r});
        model.setCountsFromNow(50, true);
        r.cpuSeconds = 101.5;
        r.io->writeBytes = 5600;
        model.setRows({r});
        QCOMPARE(model.index(0, 1).data().toString(), u"1.50"_s);
        QCOMPARE(model.index(0, 2).data().toString(), u"600 bytes"_s);
        r.startTicks = 8;   // the pid's next owner
        model.setRows({r});
        QCOMPARE(model.index(0, 1).data().toString(), u"1:41.50"_s);
        model.setCountsFromNow(50, false);
        QCOMPARE(model.index(0, 2).data().toString(), u"5 KB"_s);
    }

    // ---- whose process is it
    void unitNames()
    {
        QCOMPARE(identity::unitNames(u"app-flatpak-app.zen_browser.zen-2812684939.scope"_s).first(), u"app.zen_browser.zen"_s);
        QVERIFY(identity::unitNames(u"app-org.kde.kate-812.scope"_s).contains(u"org.kde.kate"_s));
        QVERIFY(identity::unitNames(u"app-org.kde.kate@1f2e.service"_s).contains(u"org.kde.kate"_s));
        QVERIFY(identity::unitNames(u"app-gnome-org.gnome.gedit\\x2dold-77.scope"_s).contains(u"org.gnome.gedit-old"_s));
        QVERIFY(identity::unitNames(u"app-shelf-shelf_finder-1640-3.scope"_s).contains(u"shelf_finder"_s));
        QVERIFY(identity::unitNames(u"cups.service"_s).isEmpty());
        ProcessFacts f;
        identity::fromCgroup("0::/user.slice/user-1000.slice/user@1000.service/session.slice/plasma-kwin_wayland.service\n", f);
        QCOMPARE(f.unit, u"plasma-kwin_wayland.service"_s);
        QCOMPARE(f.slice, u"session.slice"_s);
    }

    void kinds()
    {
        const QByteArray elf64("\x7f" "ELF\x02", 5), elf32("\x7f" "ELF\x01", 5);
        ProcessFacts f;
        QCOMPARE(identity::kindOf(f, {}, true), u"Kernel"_s);
        QVERIFY(identity::kindOf(f, {}, false).isEmpty());   // not ours to read: not guessed
        f.exe = u"/usr/bin/x"_s;
        QCOMPARE(identity::kindOf(f, elf64, false), QSysInfo::currentCpuArchitecture());
        QCOMPARE(identity::kindOf(f, elf32, false), u"32-bit"_s);
        f.unit = u"app-flatpak-org.gimp.GIMP-12.scope"_s;
        QCOMPARE(identity::kindOf(f, elf64, false), u"Flatpak"_s);
        f = {};
        f.exe = u"/usr/bin/wine64-preloader"_s;
        QCOMPARE(identity::kindOf(f, elf64, false), u"Wine"_s);
    }

    void appsHelpersAndDaemons()
    {
        QTemporaryDir apps;
        const auto entry = [&](const QString &id, const QByteArray &text) {
            QFile f(apps.filePath(id + u".desktop"_s));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Desktop Entry]\nType=Application\n" + text + "\n[Desktop Action new]\nName=Wrong\nExec=wrong\n");
        };
        entry(u"org.a.Web"_s, "Name=Web\nIcon=web\nExec=/usr/bin/flatpak run org.a.Web");
        entry(u"org.b.Notes"_s, "Name=Notes\nIcon=notes\nExec=env X=1 notes %U");
        entry(u"org.c.Part"_s, "Name=Part\nExec=partd\nNoDisplay=true");
        AppIndex index({apps.path()});
        QVERIFY(index.byId(u"org.a.Web"_s) && index.byProgram(u"notes"_s) && !index.byProgram(u"flatpak"_s) && !index.byProgram(u"wrong"_s));

        const auto facts = [](const QByteArray &comm, const QString &exe, const QString &unit, quint64 start, const QString &slice = u"app.slice"_s) {
            ProcessFacts f;
            f.comm = comm;
            f.exe = exe;
            f.unit = unit;
            f.startTicks = start;
            f.slice = slice;
            return f;
        };
        const QString web = u"app-flatpak-org.a.Web-1.scope"_s;
        const std::vector<ProcessFacts> f{facts("bwrap", u"/usr/bin/bwrap"_s, web, 1), facts("web", u"/app/web/web"_s, web, 2), facts("Web Content", u"/app/web/web"_s, web, 3),
                                          facts("notes", u"/usr/bin/notes"_s, u"session-1.scope"_s, 4, {}), facts("zsh", u"/usr/bin/zsh"_s, u"session-1.scope"_s, 5, {}),
                                          facts("kwin_wayland", u"/usr/bin/kwin_wayland"_s, u"plasma-kwin_wayland.service"_s, 6, u"session.slice"_s),
                                          facts("partd", u"/usr/bin/partd"_s, u"session-1.scope"_s, 7, {})};
        std::vector<identity::Process> all;
        for (size_t i = 0; i < f.size(); ++i)
            all.push_back({qint64(10 + i), 1, &f[i]});
        const auto who = identity::decide(all, index);
        QVERIFY(!who.contains(10));   // the sandbox around it
        QCOMPARE(who[11].name, u"Web"_s);
        QCOMPARE(who[11].iconName, u"web"_s);
        QCOMPARE(int(who[11].icon), int(ProcessIcon::App));
        QCOMPARE(int(who[12].icon), int(ProcessIcon::Helper));
        QVERIFY(who[12].name.isEmpty());   // it keeps its own name
        QCOMPARE(who[13].name, u"Notes"_s);
        QVERIFY(!who.contains(14) && !who.contains(16));   // plain programs have no icon
        QCOMPARE(int(who[15].icon), int(ProcessIcon::System));

        // Electron: the app has moved to its own scope, its children are still in the one it was started in
        const ProcessFacts electron = facts("electron", u"/usr/lib/electron/electron"_s, u"app-org.b.Notes-20.scope"_s, 1);
        const ProcessFacts left = facts("electron", u"/usr/lib/electron/electron"_s, u"app-shelf-notes_desktop-5-1.scope"_s, 2);
        const auto family = identity::decide({{20, 1, &electron}, {21, 20, &left}, {22, 21, &left}, {23, 1, &left}}, index);
        QCOMPARE(family[20].name, u"Notes"_s);
        QCOMPARE(int(family[21].icon), int(ProcessIcon::Helper));
        QCOMPARE(int(family[22].icon), int(ProcessIcon::Helper));
        QVERIFY(!family.contains(23));   // somebody else's electron
        QVERIFY(identity::decide({{30, 31, &left}, {31, 30, &left}}, index).isEmpty());   // each other's parent: it ends all the same

        // an app that is installed while the window is open
        QVERIFY(!index.refresh());
        QTest::qWait(20);
        entry(u"org.d.New"_s, "Name=New\nExec=newprog");
        QVERIFY(index.refresh());
        QVERIFY(index.byProgram(u"newprog"_s));
    }

    void iconsAreDrawn()
    {
        const QPixmap brick = am::brick(40);
        QVERIFY(!brick.isNull() && brick.toImage().pixelColor(12, 26).alpha() == 255 && brick.toImage().pixelColor(0, 0).alpha() == 0);
        auto *icons = am::AppIcons::instance();
        QVERIFY(icons->pixmap(ProcessIcon::None, {}, {}, 40).isNull());
        QTRY_VERIFY(!icons->pixmap(ProcessIcon::App, u"org.shelf.activitymonitor"_s, u"org.shelf.activitymonitor"_s, 40).isNull());
        QCOMPARE(icons->pixmap(ProcessIcon::App, u"org.shelf.activitymonitor"_s, u"org.shelf.activitymonitor"_s, 40).width(), 40);
    }

    // ---- files, ports, battery, graphics card
    void openFilesAndPorts()
    {
        const auto tcp = parseSockets("  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode\n"
                                      "   0: 0100007F:0277 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 9001 1\n"
                                      "   1: 0200000A:C001 08080808:01BB 01 00000000:00000000 00:00000000 00000000  1000        0 9002 1\n", u"TCP"_s);
        QCOMPARE(tcp.value("9001"), u"TCP 127.0.0.1:631 (listening)"_s);
        QCOMPARE(tcp.value("9002"), u"TCP 10.0.0.2:49153 \u2192 8.8.8.8:443"_s);
        const auto six = parseSockets("   0: 00000000000000000000000001000000:1F90 00000000000000000000000000000000:0000 0A 0:0 0:0 0 0 0 9003 1\n"
                                      "   1: 0000000000000000FFFF00000100007F:0050 0000000000000000FFFF00000100007F:0051 01 0:0 0:0 0 0 0 9004 1\n", u"TCP"_s);
        QCOMPARE(six.value("9003"), u"TCP [::1]:8080 (listening)"_s);
        QCOMPARE(six.value("9004"), u"TCP 127.0.0.1:80 \u2192 127.0.0.1:81"_s);

        QTcpServer server;   // a port of this test, on this computer only
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QStringList mine = openFiles(getpid());
        QVERIFY(mine.contains(u"TCP 127.0.0.1:%1 (listening)"_s.arg(server.serverPort())));
        QCOMPARE(mine.first(), QDir::currentPath());
        if (QFileInfo(u"/proc/1"_s).ownerId() != getuid() && geteuid() != 0)   // in a sandbox it is ours
            QVERIFY(openFiles(1).isEmpty());
    }

    // % GPU and GPU Time, from a made-up /proc
    void gpuPerProcess()
    {
        QTemporaryDir t;
        const auto program = [&](int pid, const QList<QByteArray> &texts) {
            const QString dir = t.filePath(QString::number(pid));
            QDir().mkpath(dir + u"/fd"_s);
            QDir().mkpath(dir + u"/fdinfo"_s);
            for (qsizetype i = 0; i < texts.size(); ++i) {
                const QString fd = QString::number(4 + i);
                if (!QFileInfo(dir + u"/fd/"_s + fd).isSymLink())
                    QCOMPARE(::symlink("/dev/dri/renderD128", QFile::encodeName(dir + u"/fd/"_s + fd).constData()), 0);
                QFile f(dir + u"/fdinfo/"_s + fd);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write("pos:\t0\n" + texts[i]);
            }
        };
        const auto amd = [](quint64 gfx, quint64 dec) {
            return QByteArray("drm-client-id:\t7\ndrm-pdev:\t0000:03:00.0\ndrm-engine-gfx:\t" + QByteArray::number(gfx) + " ns\ndrm-engine-dec:\t" + QByteArray::number(dec) + " ns\n");
        };
        const auto xe = [](int busy, int total) {
            return QByteArray("drm-client-id:\t3\ndrm-cycles-rcs:\t" + QByteArray::number(busy) + "\ndrm-total-cycles-rcs:\t" + QByteArray::number(total) + "\n");
        };
        GpuClients clients(t.path(), t.filePath(u"dev"_s), t.filePath(u"sys"_s));
        QVERIFY(!clients.supported());   // no card at all
        QDir().mkpath(t.filePath(u"10/fd"_s));
        program(11, {amd(2'000'000'000, 0), amd(2'000'000'000, 0)});   // the same client, open twice
        program(12, {xe(100, 1000)});
        program(13, {"drm-driver:\tnouveau\n"});
        clients.start(1000);
        QVERIFY(!clients.read(10));
        auto use = clients.read(11);
        QVERIFY(use && !use->percent && use->seconds == 2.0);   // a share needs two looks
        QVERIFY(clients.read(12) && !clients.read(12)->seconds);
        use = clients.read(13);
        QVERIFY(use && !use->percent && !use->seconds);         // a dash, no zero
        clients.finish();
        program(11, {amd(2'500'000'000, 250'000'000), amd(2'500'000'000, 250'000'000)});
        program(12, {xe(400, 2000)});
        clients.start(2000);
        use = clients.read(11);
        QCOMPARE(qRound(use->percent.value_or(-1)), 50);        // the busiest engine, once
        QCOMPARE(use->seconds.value_or(-1), 2.75);
        QCOMPARE(qRound(clients.read(12)->percent.value_or(-1)), 30);
        clients.finish();
    }

    void battery()
    {
        QTemporaryDir t;
        QVERIFY(!Battery::read(t.path()));
        const auto put = [&](const QString &file, const QByteArray &text) {
            QDir().mkpath(QFileInfo(t.filePath(u"class/power_supply/"_s + file)).path());
            QFile f(t.filePath(u"class/power_supply/"_s + file));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text + '\n');
        };
        put(u"hidpp_battery_0/type"_s, "Battery");   // a mouse's
        put(u"hidpp_battery_0/scope"_s, "Device");
        put(u"hidpp_battery_0/capacity"_s, "50");
        QVERIFY(!Battery::read(t.path()));
        for (const auto &[name, value] : {std::pair{"type", "Battery"}, {"capacity", "60"}, {"status", "Discharging"}, {"energy_now", "30000000"}, {"energy_full", "50000000"}, {"power_now", "10000000"}})
            put(u"BAT0/"_s + QLatin1StringView(name), value);
        auto b = Battery::read(t.path());
        QVERIFY(b && b->state == Battery::Discharging && qRound(b->percent) == 60);
        QCOMPARE(b->hours.value_or(0), 3.0);
        put(u"BAT0/status"_s, "Charging");
        QCOMPARE(Battery::read(t.path())->hours.value_or(0), 2.0);
        put(u"BAT0/status"_s, "Full");
        QVERIFY(Battery::read(t.path())->state == Battery::Full && !Battery::read(t.path())->hours);
        put(u"BAT0/status"_s, "Not charging");
        QVERIFY(Battery::read(t.path())->state == Battery::Idle);
    }

    void energySaysWhatItDoesNotKnow()
    {
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        w.setCurrentTab(am::MainWindow::Tab::Energy);
        QAbstractItemModel *m = w.table(am::MainWindow::Tab::Energy)->model();
        QCOMPARE(m->headerData(1, Qt::Horizontal).toString(), u"Energy Impact"_s);
        for (int r = 0; r < m->rowCount(); ++r)
            QCOMPARE(m->index(r, 1).data().toString(), u"\u2013"_s);
        if (!sampler.system().battery)
            QVERIFY(w.summary(am::MainWindow::Tab::Energy)->message().contains(u"Not available"_s));
    }

    void coresAndTheirHistory()
    {
        Sampler sampler;
        sampler.sample();
        QTest::qWait(120);
        sampler.sample();
        const size_t cores = sampler.coreNumbers().size();
        QVERIFY(cores >= 1);
        QCOMPARE(sampler.system().cores.size(), cores);
        for (size_t i = 0; i < cores; ++i) {
            const CpuSplit &c = sampler.system().cores[i];
            QVERIFY(c.idle >= 0 && c.idle <= 100.01);
            QCOMPARE(int(sampler.coreHistory(i, true).values().size()), 1);
        }
        am::CpuHistoryWindow history(&sampler);
        QCOMPARE(size_t(history.findChildren<am::HistoryPanel *>().size()), cores);
        am::CpuUsageWindow usage(&sampler);
        QVERIFY(usage.accessibleDescription().startsWith(u"Core 1"_s));
        sampler.clearCpuHistory();
        QVERIFY(sampler.coreHistory(0, false).values().empty() && sampler.history(Sampler::Series::CpuUser).values().empty());

        QTemporaryDir sys;   // a processor with two kinds
        for (const auto &[kind, list] : {std::pair{u"cpu_core"_s, "0-3,8\n"}, {u"cpu_atom"_s, "4-7\n"}}) {
            QDir().mkpath(sys.filePath(u"devices/"_s + kind));
            QFile f(sys.filePath(u"devices/"_s + kind + u"/cpus"_s));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(list);
        }
        QCOMPARE(am::CpuHistoryWindow::coreName(8, sys.path()), u"Core 9 \u2014 Performance"_s);
        QCOMPARE(am::CpuHistoryWindow::coreName(4, sys.path()), u"Core 5 \u2014 Efficiency"_s);
        QCOMPARE(am::CpuHistoryWindow::coreName(4, sys.filePath(u"none"_s)), u"Core 5"_s);
    }

    void dockIcons()
    {
        Sampler sampler;
        sampler.sample();
        QTest::qWait(120);
        sampler.sample();
        for (const auto mode : {am::DockIcon::CpuUsage, am::DockIcon::CpuHistory, am::DockIcon::Network, am::DockIcon::Disk}) {
            const QImage i = am::DockIcon::draw(mode, sampler, 256);
            QCOMPARE(i.size(), QSize(256, 256));
            QCOMPARE(i.pixelColor(2, 2).alpha(), 0);          // outside the tile
            QCOMPARE(i.pixelColor(128, 40).alpha(), 255);
        }
        am::MainWindow w(&sampler);
        QVERIFY(command(w, u"Show Application Icon"_s)->isChecked());
        command(w, u"Show CPU History"_s)->trigger();
        QVERIFY(command(w, u"Show CPU History"_s)->isChecked() && !command(w, u"Show Application Icon"_s)->isChecked());
    }

    void dockMenu()
    {
        Sampler sampler;
        sampler.sample();
        am::MainWindow w(&sampler);
        QJsonArray items = w.dockMenu()->items();
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].toObject()[u"text"_s].toString(), u"Monitors"_s);
        QJsonArray icons = items[1].toObject()[u"children"_s].toArray();
        QCOMPARE(icons.size(), 6);   // four pictures, a line, the icon
        QVERIFY(icons[5].toObject()[u"checked"_s].toBool() && icons[4].toObject()[u"separator"_s].toBool());
        w.dockMenu()->Activate(icons[1].toObject()[u"id"_s].toString());
        QVERIFY(command(w, u"Show CPU History"_s)->isChecked());
        icons = w.dockMenu()->items()[1].toObject()[u"children"_s].toArray();
        QVERIFY(icons[1].toObject()[u"checked"_s].toBool() && !icons[5].toObject()[u"checked"_s].toBool());
        for (const auto &bad : {u""_s, u"9.9"_s, u"0.-1"_s, u"-1.0"_s})
            w.dockMenu()->Activate(bad);
        w.dockMenu()->Activate(u"0.1"_s);
        QVERIFY(w.findChild<am::CpuHistoryWindow *>());
    }

    // A refresh every few seconds must not move what somebody looks at
    void refreshKeepsThePlace()
    {
        ProcessModel model(ProcessModel::cpuColumns());
        std::vector<ProcessRow> rows;
        for (int i = 0; i < 200; ++i)
            rows.push_back(makeRow(1000 + i, getuid(), u"p%1"_s.arg(i), u"me"_s, i % 7));
        model.setRows(rows);
        am::ProcessFilter filter;
        filter.setSourceModel(&model);
        am::TableView view;
        view.setModel(&filter);
        view.resize(900, 500);
        view.show();
        view.sortByColumn(model.columnOf(ProcessModel::Column::Pid), Qt::AscendingOrder);
        QScrollBar *bar = view.verticalScrollBar();
        for (const int at : {0, 777, bar->maximum()}) {
            bar->setValue(at);
            const QModelIndex top = view.indexAt({50, 40});
            const qint64 pid = top.data(am::PidRole).toLongLong();
            QVERIFY(pid > 0);
            QSignalSpy moved(bar, &QScrollBar::valueChanged);
            for (int round = 0; round < 3; ++round) {
                for (ProcessRow &r : rows)
                    r.cpuPercent += 1;
                model.setRows(rows);
                filter.update();
                QCoreApplication::processEvents();
            }
            QCOMPARE(bar->value(), at);
            QCOMPARE(moved.count(), 0);
            QCOMPARE(view.indexAt({50, 40}).data(am::PidRole).toLongLong(), pid);
        }
        view.scrollTo(filter.index(0, 0));
        QCOMPARE(bar->value(), 0);
        view.scrollTo(filter.index(199, 0));
        QCOMPARE(bar->value(), bar->maximum());
        QVERIFY(view.visualRect(filter.index(199, 0)).bottom() < view.viewport()->height());
    }
};

QTEST_MAIN(TestActivityMonitor)
#include "tst_activitymonitor.moc"
