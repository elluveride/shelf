// Dock Stacks model (IDEA.md 5.2): sorting, options persistence, Automatic view, live updates.
#include "folderstack.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QAbstractItemModelTester>
#include <QTest>
#include <QThread>

class TestFolderStack : public QObject
{
    Q_OBJECT
    static void touch(const QString &p) { QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
private Q_SLOTS:
    void sortsAndPersists()
    {
        QTemporaryDir conf, dir;
        touch(dir.filePath(QStringLiteral("b10.txt")));
        QThread::msleep(1100);   // ctime has 1 s resolution on some filesystems
        touch(dir.filePath(QStringLiteral("a2.png")));
        touch(dir.filePath(QStringLiteral(".hidden")));
        touch(dir.filePath(QStringLiteral("big.iso.part")));
        QDir(dir.path()).mkdir(QStringLiteral("sub"));
        const QString f = conf.filePath(QStringLiteral("shell.conf"));
        {
            FolderStack s(f, nullptr);
            s.setStackId(QStringLiteral("downloads"));
            s.setPath(dir.path());
            QCOMPARE(s.count(), 3);                        // no hidden files, no in-progress downloads
            QCOMPARE(s.sortBy(), QStringLiteral("added"));  // macOS default for Downloads
            QCOMPARE(s.get(s.count() - 1).value(QStringLiteral("name")).toString(), QStringLiteral("b10.txt")); // oldest last
            QVERIFY(s.get(0).value(QStringLiteral("isImage")).toBool() || s.get(1).value(QStringLiteral("isImage")).toBool());
            s.setSortBy(QStringLiteral("name"));
            QCOMPARE(s.get(0).value(QStringLiteral("name")).toString(), QStringLiteral("a2.png"));
            s.setSortBy(QStringLiteral("kind"));
            QCOMPARE(s.get(0).value(QStringLiteral("name")).toString(), QStringLiteral("sub"));   // folders first
            QCOMPARE(s.effectiveView(), QStringLiteral("fan"));
            s.setViewAs(QStringLiteral("list"));
            s.setDisplayAs(QStringLiteral("folder"));
            s.setViewAs(QStringLiteral("bogus"));          // ignored
        }
        FolderStack again(f, nullptr);
        again.setStackId(QStringLiteral("downloads"));
        QCOMPARE(again.sortBy(), QStringLiteral("kind"));
        QCOMPARE(again.viewAs(), QStringLiteral("list"));
        QCOMPARE(again.displayAs(), QStringLiteral("folder"));
    }
    void reloadsOptionsWrittenElsewhere()
    {
        // System Settings (another process) rewrites shell.conf; the shell's stack picks the options up
        QTemporaryDir conf, dir;
        const QString f = conf.filePath(QStringLiteral("shell.conf"));
        FolderStack s(f, nullptr);
        s.setStackId(QStringLiteral("downloads"));
        s.setPath(dir.path());
        QCOMPARE(s.sortBy(), QStringLiteral("added"));
        QThread::msleep(1100);   // QSettings notices a rewrite by mtime/size
        {
            QFile out(f);
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write("[Stacks]\ndownloads\\sort=name\ndownloads\\view=grid\ndownloads\\display=folder\n");
        }
        QSignalSpy spy(&s, &FolderStack::optionsChanged);
        s.reloadOptions();
        QCOMPARE(s.sortBy(), QStringLiteral("name"));
        QCOMPARE(s.viewAs(), QStringLiteral("grid"));
        QCOMPARE(s.displayAs(), QStringLiteral("folder"));
        QCOMPARE(spy.count(), 1);
        s.reloadOptions();          // nothing new: no reset, no signal
        QCOMPARE(spy.count(), 1);
    }
    void automaticSwitchesToGridAndWatches()
    {
        QTemporaryDir conf, dir;
        FolderStack s(conf.filePath(QStringLiteral("c.conf")), nullptr);
        s.setStackId(QStringLiteral("x"));
        s.setPath(dir.path());
        for (int i = 0; i < FolderStack::FanLimit; ++i)
            touch(dir.filePath(QStringLiteral("f%1").arg(i)));
        s.reload();
        QCOMPARE(s.effectiveView(), QStringLiteral("fan"));
        QSignalSpy spy(&s, &FolderStack::countChanged);
        QSignalSpy arrived(&s, &FolderStack::itemArrived);
        touch(dir.filePath(QStringLiteral("big.iso.part")));    // in progress: no bounce yet
        touch(dir.filePath(QStringLiteral("one-more")));
        QVERIFY(spy.wait(3000));                            // picked up by the watcher
        QCOMPARE(arrived.count(), 1);
        QCOMPARE(arrived.first().first().toString(), dir.filePath(QStringLiteral("one-more")));
        QCOMPARE(s.count(), FolderStack::FanLimit + 1);
        QCOMPARE(s.effectiveView(), QStringLiteral("grid"));
    }
    void rowsComeAndGoWithoutAReset()   // a reset would end a rename or a drag on the desktop
    {
        QTemporaryDir conf, dir;
        FolderStack s(conf.filePath(QStringLiteral("c.conf")), nullptr);
        s.setStackId(QStringLiteral("desktop"));
        QCOMPARE(s.sortBy(), QStringLiteral("none"));
        for (const char *n : {"c", "a", "b"}) {
            touch(dir.filePath(QString::fromLatin1(n)));
            QTest::qWait(20);
        }
        QVERIFY(QFile::link(QStringLiteral("/nonexistent"), dir.filePath(QStringLiteral("dangling"))));
        s.setPath(dir.path());
        const auto names = [&] { QStringList l; for (int i = 0; i < s.count(); ++i) l << s.get(i).value(QStringLiteral("name")).toString(); return l.join(u','); };
        QCOMPARE(names(), QStringLiteral("c,a,b,dangling"));   // oldest first, broken links too
        QAbstractItemModelTester tester(&s, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy reset(&s, &QAbstractItemModel::modelReset);
        QTest::qWait(20);
        touch(dir.filePath(QStringLiteral("0new")));
        QFile::remove(dir.filePath(QStringLiteral("a")));
        QVERIFY(QFile::rename(dir.filePath(QStringLiteral("c")), dir.filePath(QStringLiteral("z"))));
        QTRY_COMPARE(names(), QStringLiteral("z,b,dangling,0new"));
        QCOMPARE(reset.count(), 0);
        s.setSortBy(QStringLiteral("name"));
        touch(dir.filePath(QStringLiteral("c")));
        QTRY_COMPARE(names(), QStringLiteral("0new,b,c,dangling,z"));
    }
    void theFolderComesBack()
    {
        QTemporaryDir conf, dir;
        const QString path = dir.filePath(QStringLiteral("Desktop"));
        FolderStack s(conf.filePath(QStringLiteral("c.conf")), nullptr);
        s.setPath(path);
        QDir().mkpath(path);
        touch(path + QStringLiteral("/a"));
        QTRY_COMPARE_WITH_TIMEOUT(s.count(), 1, 6000);
        QDir(path).removeRecursively();
        QTRY_COMPARE_WITH_TIMEOUT(s.count(), 0, 6000);
        QDir().mkpath(path);
        touch(path + QStringLiteral("/b"));
        QTRY_COMPARE_WITH_TIMEOUT(s.count(), 1, 6000);
    }
};

QTEST_GUILESS_MAIN(TestFolderStack)
#include "tst_folderstack.moc"
