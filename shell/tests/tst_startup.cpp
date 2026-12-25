// What a start may never do: leave the session without its shell, or hand the shell's own limits to every app.
#include "launch.h"
#include "startguard.h"
#include "startup.h"

#include <QTemporaryDir>
#include <QTest>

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
