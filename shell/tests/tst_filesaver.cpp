// Saving must not hold up the thread that asks for it (filesaver.h, inifile.h)
#include "inifile.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>
#include <csignal>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

// The disk takes its time (Qt's own calls come here, too: the test exports it)
static std::atomic<int> s_diskMs{0};
extern "C" __attribute__((visibility("default"))) int fdatasync(int fd)
{
    if (s_diskMs)
        usleep(useconds_t(s_diskMs) * 1000);
    return int(syscall(SYS_fdatasync, fd));
}

// The disk is full: nothing more can be written, though files can still be made
static void diskFull(bool on)
{
    static rlimit before = [] { rlimit r; getrlimit(RLIMIT_FSIZE, &r); return r; }();
    std::signal(SIGXFSZ, SIG_IGN);
    const rlimit now{on ? 0 : before.rlim_cur, before.rlim_max};
    setrlimit(RLIMIT_FSIZE, &now);
}

// This program again, as another process
static int child(const QStringList &a)
{
    const QString what = a.at(1), dir = a.at(2);
    if (what != u"plain")
        FileSaver::start();
    if (what == u"forever") {   // until it is killed; two keys and a long list that always belong together
        IniFile ini(dir + u"/k.ini"_s);
        for (int n = ini.value(u"A/n"_s).toInt() + 1;; ++n) {
            QJsonArray list;
            for (int i = 0; i < 4000; ++i)
                list.append(n);
            FileSaver::write(dir + u"/k.json"_s, QJsonDocument(list).toJson());
            ini.setValue(u"A/n"_s, n);
            ini.setValue(u"B/list"_s, QStringList(500, QString::number(n)));
            ini.setValue(u"C/n"_s, n);
            ini.sync();
            QThread::usleep(300);
        }
    }
    if (what == u"exit") {   // as Qt does when the compositor is gone
        s_diskMs = 150;
        IniFile ini(dir + u"/e.ini"_s);
        ini.setValue(u"Dock/size"_s, 77);
        ini.sync();
        FileSaver::write(dir + u"/e.json"_s, "[1]");
        ::exit(0);
    }
    if (what == u"term") {   // as systemd ends it, with the main thread busy
        s_diskMs = 150;
        IniFile ini(dir + u"/t.ini"_s);
        ini.setValue(u"Dock/size"_s, 78);
        ini.sync();
        FileSaver::write(dir + u"/t.json"_s, "[2]");
        ::raise(SIGTERM);
        for (;;)
            pause();
    }
    if (what == u"saver" || what == u"plain") {   // the shell and System Settings, both busy with one file
        std::optional<IniFile> ini;
        for (int n = 0; n < 200; ++n) {
            if (what == u"plain") {
                IniFile s(dir + u"/two.ini"_s);   // System Settings and the apps: the same class without the thread
                s.setValue(u"Plain/k%1"_s.arg(n), n);
                s.sync();
            } else {
                if (!ini)
                    ini.emplace(dir + u"/two.ini"_s);
                ini->setValue(u"Saver/k%1"_s.arg(n), n);
                ini->sync();
            }
            QThread::usleep(500);
        }
    }
    return FileSaver::stop(60000) ? 0 : 1;
}

class TestFileSaver : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    static void slowDisk(int ms) { FileSaver::run([ms] { QThread::msleep(ms); return true; }); }
    static QByteArray onDisk(const QString &file)
    {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private Q_SLOTS:
    void atOnceWithoutTheThread()
    {
        const QString file = m_dir.filePath(u"new/a.json"_s);
        QVERIFY(FileSaver::write(file, "one"));
        QCOMPARE(onDisk(file), "one");
        QVERIFY(!FileSaver::write(u"/proc/nowhere/a"_s, "x"));
        IniFile ini(m_dir.filePath(u"s.ini"_s));
        ini.setValue(u"Dock/size"_s, 40);
        ini.setValue(u"Dock/pins"_s, QStringList{u"a"_s, u"b"_s});
        ini.sync();
        const IniFile again(m_dir.filePath(u"s.ini"_s));
        QCOMPARE(again.value(u"Dock/size"_s).toInt(), 40);
        QCOMPARE(again.value(u"Dock/pins"_s).toStringList().size(), 2);
    }

    void neverWaitsForTheDisk()
    {
        FileSaver::start();
        const QString file = m_dir.filePath(u"b.json"_s), conf = m_dir.filePath(u"t.ini"_s);
        IniFile ini(conf), other(conf);
        QElapsedTimer t;
        t.start();
        slowDisk(700);
        FileSaver::write(file, "one");
        FileSaver::write(file, "two");
        ini.setValue(u"Apps/a"_s, true);
        ini.sync();
        ini.setValue(u"Apps/b"_s, 0.5);
        ini.remove(u"Apps/a"_s);
        ini.sync();
        ini.sync();   // reads the file, which has none of it yet
        QVERIFY2(t.elapsed() < 300, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(FileSaver::read(file), "two");
        QVERIFY(onDisk(file).isEmpty());
        QVERIFY(!ini.contains(u"Apps/a"_s));
        QCOMPARE(ini.value(u"Apps/b"_s), QVariant(0.5));
        QVERIFY(FileSaver::flush(5000));
        QCOMPARE(onDisk(file), "two");
        QCOMPARE(FileSaver::read(file), "two");
        other.sync();
        QCOMPARE(other.allKeys(), QStringList{u"Apps/b"_s});
        ini.sync();
        QCOMPARE(ini.value(u"Apps/b"_s).typeId(), QMetaType::Double);   // our own value, not the file's text: nothing changed
    }

    void anotherProcessWritesTheSameFile()
    {
        const QString conf = m_dir.filePath(u"u.ini"_s);
        IniFile ini(conf);
        ini.setValue(u"Dock/size"_s, 40);
        ini.sync();
        QVERIFY(FileSaver::flush(5000));
        slowDisk(200);
        ini.setValue(u"NotificationApps/x/name"_s, u"X"_s);   // ours waits ...
        ini.sync();
        {
            QSettings settings(conf, QSettings::IniFormat);   // ... while System Settings writes
            settings.setValue(u"Dock/size"_s, 64);
            settings.setValue(u"Clock/seconds"_s, true);
        }
        ini.sync();
        QCOMPARE(ini.value(u"Dock/size"_s).toInt(), 64);
        QCOMPARE(ini.childGroups(u"NotificationApps"_s), QStringList{u"x"_s});
        QVERIFY(FileSaver::flush(5000));
        const IniFile all(conf);
        QCOMPARE(all.allKeys(), (QStringList{u"Clock/seconds"_s, u"Dock/size"_s, u"NotificationApps/x/name"_s}));
        QCOMPARE(all.value(u"Dock/size"_s).toInt(), 64);
    }

    // Qt's writing itself is slow, not a job before it: reading and changing the same file meanwhile
    void neverWaitsForQtsOwnWriting()
    {
        const QString conf = m_dir.filePath(u"v.ini"_s);
        IniFile ini(conf), other(conf);
        ini.setValue(u"A/one"_s, 1);
        ini.sync();
        QVERIFY(FileSaver::flush(5000));
        s_diskMs = 500;
        QElapsedTimer t;
        t.start();
        ini.setValue(u"A/two"_s, 2);
        ini.sync();
        while (t.elapsed() < 400) {   // the thread is in the middle of it
            QElapsedTimer one;
            one.start();
            ini.sync();
            other.sync();
            QVERIFY2(one.elapsed() < 100, qPrintable(QString::number(one.elapsed())));
            QCOMPARE(ini.value(u"A/two"_s).toInt(), 2);
            QThread::msleep(20);
        }
        QVERIFY(!other.contains(u"A/two"_s));
        QVERIFY(FileSaver::flush(9000));
        s_diskMs = 0;
        other.sync();
        QCOMPARE(other.value(u"A/two"_s).toInt(), 2);
    }

    void aFullDisk()
    {
        const QString conf = m_dir.filePath(u"f.ini"_s), file = m_dir.filePath(u"f.json"_s);
        IniFile ini(conf);
        ini.setValue(u"Dock/size"_s, 40);
        ini.setValue(u"Dock/hide"_s, true);
        ini.sync();
        FileSaver::write(file, "[1]");
        QVERIFY(FileSaver::flush(5000));
        const QByteArray before = onDisk(conf);
        diskFull(true);
        ini.setValue(u"Dock/size"_s, 50);
        ini.setValue(u"Dock/side"_s, u"left"_s);
        ini.remove(u"Dock/hide"_s);
        ini.sync();
        FileSaver::write(file, "[1,2]");
        const bool idle = FileSaver::flush(5000);
        const QByteArray confThen = onDisk(conf), fileThen = onDisk(file);
        ini.sync();   // reads
        diskFull(false);
        QVERIFY(idle);
        QCOMPARE(confThen, before);   // whole, as it was
        QCOMPARE(fileThen, "[1]");
        QCOMPARE(ini.value(u"Dock/size"_s).toInt(), 50);   // still what was chosen
        QVERIFY(!ini.contains(u"Dock/hide"_s));
        QCOMPARE(FileSaver::read(file), "[1,2]");
        {
            QSettings settings(conf, QSettings::IniFormat);   // there is room again, and System Settings is faster
            settings.setValue(u"Dock/side"_s, u"right"_s);
        }
        ini.sync();
        QCOMPARE(ini.value(u"Dock/side"_s).toString(), u"right"_s);
        QCOMPARE(ini.value(u"Dock/size"_s).toInt(), 50);
        QVERIFY(FileSaver::flush(5000));   // tries again, as the thread does by itself after a while
        const IniFile all(conf);
        QCOMPARE(all.allKeys(), (QStringList{u"Dock/side"_s, u"Dock/size"_s}));
        QCOMPARE(all.value(u"Dock/size"_s).toInt(), 50);
        QCOMPARE(all.value(u"Dock/side"_s).toString(), u"right"_s);   // chosen later than ours
        QCOMPARE(onDisk(file), "[1,2]");
    }

    void triesAgainByItself()
    {
        const QString conf = m_dir.filePath(u"g.ini"_s);
        {
            const QMutexLocker lock(&FileSaver::state().mutex);
            FileSaver::state().retryMs = 100;
        }
        IniFile ini(conf);
        diskFull(true);
        ini.setValue(u"Dock/size"_s, 50);
        ini.sync();
        QThread::msleep(400);
        const bool there = QFileInfo::exists(conf) && !onDisk(conf).isEmpty();
        diskFull(false);
        QVERIFY(!there);
        QTRY_VERIFY(onDisk(conf).contains("size=50"));
    }

    void killedAtAnyMoment()
    {
        const QString dir = m_dir.filePath(u"kill"_s);
        QDir().mkpath(dir);
        const auto saved = [&dir] { return IniFile(dir + u"/k.ini"_s).value(u"A/n"_s).toInt(); };
        int last = 0;
        for (int round = 0; round < 40; ++round) {
            QProcess p;
            p.start(QCoreApplication::applicationFilePath(), {u"forever"_s, dir});
            QVERIFY(p.waitForStarted());
            QTRY_VERIFY_WITH_TIMEOUT(saved() > last, 20000);   // a lock that a killed one left behind doesn't stop the next
            QThread::usleep(QRandomGenerator::global()->bounded(20000));
            ::kill(pid_t(p.processId()), SIGKILL);
            QVERIFY(p.waitForFinished());
            const QByteArray json = onDisk(dir + u"/k.json"_s);
            if (!json.isEmpty()) {
                const QJsonArray list = QJsonDocument::fromJson(json).array();
                QCOMPARE(list.size(), 4000);
                QCOMPARE(list.first(), list.last());
            }
            const IniFile ini(dir + u"/k.ini"_s);
            const int n = ini.value(u"A/n"_s).toInt();
            QCOMPARE(ini.value(u"C/n"_s).toInt(), n);
            QCOMPARE(ini.value(u"B/list"_s).toStringList(), n ? QStringList(500, QString::number(n)) : QStringList());
            QVERIFY2(n > last, "went back");
            last = n;
        }
    }

    void anEmptyLockLeftBehind()
    {
        const QString conf = m_dir.filePath(u"l.ini"_s);
        QFile lock(conf + u".lock"_s);
        QVERIFY(lock.open(QIODevice::WriteOnly));
        lock.close();
        IniFile ini(conf);
        ini.setValue(u"Dock/size"_s, 41);
        ini.sync();
        QVERIFY(FileSaver::flush(8000));
        QVERIFY(onDisk(conf).contains("size=41"));
    }

    void savedWhenTheProcessExits()
    {
        QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(), {u"exit"_s, m_dir.path()}), 0);
        QVERIFY(onDisk(m_dir.filePath(u"e.ini"_s)).contains("size=77"));
        QCOMPARE(onDisk(m_dir.filePath(u"e.json"_s)), "[1]");
        QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(), {u"term"_s, m_dir.path()}), 0);
        QVERIFY(onDisk(m_dir.filePath(u"t.ini"_s)).contains("size=78"));
        QCOMPARE(onDisk(m_dir.filePath(u"t.json"_s)), "[2]");
    }

    void twoProcessesAtTheSameTime()
    {
        for (int round = 0; round < 12; ++round) {
            QFile::remove(m_dir.filePath(u"two.ini"_s));
            QProcess a, b;
            a.start(QCoreApplication::applicationFilePath(), {u"saver"_s, m_dir.path()});
            b.start(QCoreApplication::applicationFilePath(), {u"plain"_s, m_dir.path()});
            QVERIFY(a.waitForFinished(60000) && b.waitForFinished(60000));
            QCOMPARE(a.exitCode(), 0);
            const QStringList keys = IniFile(m_dir.filePath(u"two.ini"_s)).allKeys();
            QCOMPARE(keys.filter(u"Saver/"_s).size(), 200);
            QCOMPARE(keys.filter(u"Plain/"_s).size(), 200);
        }
    }

    // Replaced while it is being read: QSettings can keep the old content for good (1 of 6000 rounds), IniFile must not
    void everyChangeIsSeen()
    {
        const QString conf = m_dir.filePath(u"seen.ini"_s);
        const auto put = [&conf](int n) {
            QSaveFile f(conf);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[A]\nn=" + QByteArray::number(n) + "\n");
            QVERIFY(f.commit());
        };
        put(1000);
        IniFile ini(conf);
        for (int n = 1001; n < 3000; ++n) {
            std::atomic<bool> done{false};
            std::thread other([&] { put(n); done = true; });
            while (!done)
                ini.sync();
            other.join();
            ini.sync();
            QCOMPARE(ini.value(u"A/n"_s).toInt(), n);
        }
    }

    void giveUpOnADiskThatDoesntAnswer()
    {
        slowDisk(600);
        QVERIFY(!FileSaver::flush(50));
        QVERIFY(FileSaver::flush(5000));
        QVERIFY(FileSaver::stop(5000));   // at the end: at once again, whoever still saves something
        QVERIFY(FileSaver::write(m_dir.filePath(u"last"_s), "x"));
        QCOMPARE(onDisk(m_dir.filePath(u"last"_s)), "x");
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (const QStringList a = app.arguments(); a.size() == 3 && QFileInfo(a.at(2)).isDir())
        return child(a);
    TestFileSaver test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_filesaver.moc"
