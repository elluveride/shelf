// What a start may never do: leave the session without its shell, or hand the shell's own limits to every app.
#include "kwinwatch.h"
#include "launch.h"
#include "contextbudget.h"
#include "loginlog.h"
#include "startguard.h"
#include "startup.h"

#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

class TestStartup : public QObject
{
    Q_OBJECT
    static StartGuard start(const QTemporaryDir &d, bool kwinThere = true)
    {
        StartGuard g(d.path().toLocal8Bit());
        g.begin();
        if (kwinThere)
            g.connected();
        return g;
    }
private Q_SLOTS:
    // Closed panels give up their context for as long as the graphics driver keeps nothing of it
    void contextsByDriver()
    {
        const auto times = [](const QByteArray &driver, qint64 leak) {
            ContextBudget b;
            b.setDriver(driver);
            qint64 heap = 60'000'000;
            int n = 0;
            for (; n < 50 && b.mayGo("Spotlight"); ++n)
                b.went("Spotlight", heap += leak);
            return n;
        };
        QCOMPARE(times("zink Vulkan 1.4(NVIDIA GeForce RTX 3060 (NVK GA106) (MESA_NVK))", 150'000), 3);
        QCOMPARE(times("zink Vulkan 1.4(NVIDIA GeForce RTX 3060 (NVK GA106) (MESA_NVK))", 0), 3);   // whatever is measured
        QCOMPARE(times("NVIDIA GeForce RTX 4070/PCIe/SSE2", 2'000), 50);
        QCOMPARE(times("AMD Radeon RX 7600 (radeonsi, navi33)", 150'000), 3);   // one that turns out to leak
        ContextBudget b;
        for (int i = 0; i < 3; ++i)
            b.went("Apps");   // destroyed with their window: nothing measured
        QVERIFY(!b.mayGo("Apps"));
        QVERIFY(b.mayGo("Spotlight"));
    }
    void afterCrashesItLeavesThingsOut()
    {
        QTemporaryDir d;
        QVERIFY(!start(d).careful());        // crashes
        const StartGuard second = start(d);  // crashes
        QVERIFY(second.careful() && !second.software());
        QVERIFY(!start(d).software());
        StartGuard fourth = start(d);        // systemd allows five
        QVERIFY(fourth.careful() && fourth.software());
        fourth.shown();
        QVERIFY(!start(d).careful());
    }
    void kwinsCrashesAreNotTheDrivers()
    {
        QTemporaryDir d;
        for (int i = 0; i < 6; ++i)
            QVERIFY(!start(d, false).software());
    }
    void aStartThatHangsIsEnded()
    {
        QTemporaryDir d;
        StartGuard g = start(d);
        g.watch(50);
        g.shown();
        QCOMPARE(alarm(0), 0u);
        alarm(40);   // KWinWatch's: the timer that says "it runs" comes a second time
        g.shown();
        QVERIFY(alarm(0) > 0);
        const pid_t child = fork();
        if (child == 0) {
            StartGuard h = start(d);
            h.watch(1);
            for (;;)
                pause();
        }
        int status = 0;
        QCOMPARE(waitpid(child, &status, 0), child);
        QVERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM);
        QVERIFY(start(d).careful());
    }
    void oneLinePerLogin()
    {
        LoginLog l("1000.50", 1000.8);
        l.mark("KWin answered", 1001.7);
        QCOMPARE(l.line(1002.9), "login: desktop after 2400 ms (shell started 300, KWin answered 1200)");
        QVERIFY(l.line(1003).isEmpty());
        QVERIFY(LoginLog("1000.50", 5000).line(5001).isEmpty());   // started again later in the session
        QVERIFY(LoginLog("1000.50", 900).line(901).isEmpty());     // a value from before a restart of the computer
        QVERIFY(LoginLog("", 900).line(901).isEmpty());
    }
    void withoutARuntimeDir()
    {
        StartGuard g{QByteArray()};
        g.begin();
        g.connected();
        QVERIFY(!g.careful() && !g.software());
        g.shown();
        StartGuard gone("/nonexistent/dir");
        gone.begin();
        QVERIFY(!gone.careful());
    }
    void appsGetTheUsualFileLimit()
    {
        rlimit before;
        QCOMPARE(getrlimit(RLIMIT_NOFILE, &before), 0);
        rlimit more = before;
        more.rlim_cur = 4096;
        if (setrlimit(RLIMIT_NOFILE, &more) != 0)
            QSKIP("4096 open files aren't allowed here");
        QTemporaryDir d;
        const QString out = d.filePath(QStringLiteral("limit"));
        QVERIFY(Launch::detached(QStringLiteral("sh"), {QStringLiteral("-c"), QStringLiteral("ulimit -Sn > \"$0.new\"; mv \"$0.new\" \"$0\""), out}));
        QTRY_VERIFY(QFile::exists(out));
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll().trimmed(), QByteArray("1024"));
        rlimit mine;
        getrlimit(RLIMIT_NOFILE, &mine);
        QCOMPARE(mine.rlim_cur, rlim_t(4096));   // the shell keeps its own
        setrlimit(RLIMIT_NOFILE, &before);
    }
    // after a KWin crash the shell must draw again, or a signal ends it (tools/dev/start-stress.py has the real crashes)
    void aLostKWinHasToComeBack()
    {
        KWinWatch::install(nullptr);
        KWinWatch::settled();
        QTest::ignoreMessage(QtWarningMsg, "The Wayland connection broke. Did the Wayland compositor die?");
        QTest::ignoreMessage(QtWarningMsg, "Attempting wayland reconnect");
        KWinWatch::drawn();
        QCOMPARE(alarm(0), 0u);
        qWarning("The Wayland connection broke. Did the Wayland compositor die?");
        KWinWatch::drawn();   // one more frame on its way to the old one
        const unsigned left = alarm(KWinWatch::BackSecs);
        QVERIFY(left > 0);
        qWarning("Attempting wayland reconnect");
        KWinWatch::drawn();
        QVERIFY(alarm(KWinWatch::BackSecs) > 0);
        QCoreApplication::processEvents();
        KWinWatch::drawn();
        QCOMPARE(alarm(0), 0u);
        qInstallMessageHandler(nullptr);
    }
    void whatWaitsForTheDesktopComesAnyway()
    {
        QObject o;
        auto *gone = new QObject;
        int ran = 0, late = 0;
        Startup::expect(&o, 200);   // no frame ever comes
        Startup::later(&o, "a", [&] { ++ran; Startup::later(&o, "inner", [&] { ++late; }); });
        Startup::later(gone, "b", [&] { ran += 100; });
        delete gone;
        QTest::qWait(50);
        QCOMPARE(ran, 0);
        QTRY_COMPARE(late, 1);
        QCOMPARE(ran, 1);
        Startup::shown();   // frames after all: nothing twice
        QTest::qWait(50);
        QCOMPARE(ran, 1);
    }
};

QTEST_GUILESS_MAIN(TestStartup)
#include "tst_startup.moc"
