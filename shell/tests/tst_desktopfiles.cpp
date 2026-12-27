#include "desktopfiles.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <unistd.h>

using namespace Qt::StringLiterals;

class TestDesktopFiles : public QObject
{
    Q_OBJECT
    static void touch(const QString &p, const QByteArray &body = "x")
    {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(body);
    }
    static QByteArray read(const QString &p)
    {
        QFile f(p);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

    static QString url(const QString &p) { return QUrl::fromLocalFile(p).toString(); }
    static bool link(const QString &p) { return QFileInfo(p).isSymLink(); }
    QTemporaryDir m_home{QDir::currentPath() + u"/shelf-desk-XXXXXX"_s};   // one volume for files and Trash
    QStringList m_asked, m_answers;
    bool m_all = false;
    void answers(DesktopFiles &d, const QStringList &a, bool all = false)
    {
        m_asked.clear();
        m_answers = a;
        m_all = all;
        d.setAsker([this](const QVariantMap &p, DesktopFiles::Reply reply) {
            m_asked << p.value(u"title"_s).toString();
            QStringList ids;
            for (const QVariant &b : p.value(u"buttons"_s).toList())
                ids << b.toMap().value(u"id"_s).toString();
            const QString a = ids == QStringList{u"ok"_s} ? u"ok"_s : m_answers.isEmpty() ? u"stop"_s : m_answers.takeFirst();
            QVERIFY2(ids.contains(a), qPrintable(a + u" not in "_s + ids.join(u',')));
            reply(a, m_all);
        });
    }
    QString dir(const char *name)
    {
        const QString p = m_home.filePath(QString::fromLatin1(name));
        QDir().mkpath(p);
        return p;
    }
    static QStringList files(const QString &d)
    {
        return QDir(d).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("HOME", m_home.path().toUtf8());
        qputenv("XDG_DATA_HOME", dir("data").toUtf8());   // the test's own Trash
    }
    void init()
    {
        for (const char *n : {"desk", "src", "data/Trash"})
            QDir(m_home.filePath(QString::fromLatin1(n))).removeRecursively();
        dir("desk"), dir("src"), dir("data/Trash/files"), dir("data/Trash/info");
    }
    void foldersAndNames()
    {
        const QString desk = dir("desk");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        d.setSpotsFile(m_home.filePath(u"spots.json"_s));
        const QString a = d.newFolder(), b = d.newFolder();
        QVERIFY(QFileInfo(a).isDir());
        QVERIFY(a != b && QFileInfo(b).isDir());
        d.setSpots({{QFileInfo(a).fileName(), QVariantMap{{u"col"_s, 3}, {u"row"_s, 1}}}});
        QCOMPARE(d.rename(a, u" Track "_s), desk + u"/Track"_s);
        QVERIFY(!QFileInfo::exists(a));
        QCOMPARE(d.spots().value(u"Track"_s).toMap().value(u"col"_s).toInt(), 3);   // stays in its place
        for (const QString &bad : {u"Track"_s, u"x/y"_s, u".."_s, u".hidden"_s, QString(300, u'n')}) {
            m_asked.clear();
            QCOMPARE(d.rename(b, bad), QString());
            QCOMPARE(m_asked.size(), 1);   // said so
        }
        QCOMPARE(d.rename(b, u" "_s), b);
        QVERIFY(QFileInfo::exists(b));
        DesktopFiles again(desk, nullptr);
        again.setSpotsFile(m_home.filePath(u"spots.json"_s));
        QCOMPARE(again.spots(), d.spots());
    }
    void renameKeepsADanglingLinkInTheWay()
    {
        const QString desk = dir("desk");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        touch(desk + u"/a"_s);
        QVERIFY(QFile::link(u"/nonexistent"_s, desk + u"/link"_s));
        QCOMPARE(d.rename(desk + u"/a"_s, u"link"_s), QString());
        QVERIFY(link(desk + u"/link"_s) && QFile::exists(desk + u"/a"_s));
        QCOMPARE(d.rename(desk + u"/link"_s, u"link2"_s), desk + u"/link2"_s);   // the link itself can be renamed
    }
    void dropMovesAndCopies()
    {
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(src + u"/-odd \u201cname\u201d #1%.txt"_s, "odd");
        d.bring({url(src + u"/-odd \u201cname\u201d #1%.txt"_s)}, false);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(read(desk + u"/-odd \u201cname\u201d #1%.txt"_s), QByteArray("odd"));
        QVERIFY(files(src).isEmpty());
        QDir().mkpath(src + u"/dir/sub"_s);
        touch(src + u"/dir/sub/f"_s, "deep");
        d.bring({url(src + u"/dir"_s)}, true);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(read(desk + u"/dir/sub/f"_s), QByteArray("deep"));
        QCOMPARE(read(src + u"/dir/sub/f"_s), QByteArray("deep"));
        QCOMPARE(files(desk).size(), 2);   // no .shelf-copy- leftovers
        d.undo();   // the copy goes to the Trash
        QVERIFY(!QFile::exists(desk + u"/dir"_s));
        d.undo();   // the move goes back
        QCOMPARE(files(src).size(), 2);
        QVERIFY(m_asked.isEmpty());
    }
    void conflictsAsk()
    {
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(desk + u"/a.txt"_s, "old");
        touch(src + u"/a.txt"_s, "new");
        answers(d, {u"stop"_s});
        d.bring({url(src + u"/a.txt"_s)}, false);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(m_asked.size(), 1);
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("old"));
        QCOMPARE(read(src + u"/a.txt"_s), QByteArray("new"));
        answers(d, {u"keepBoth"_s});
        d.bring({url(src + u"/a.txt"_s)}, false);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("old"));
        QCOMPARE(read(desk + u"/a 2.txt"_s), QByteArray("new"));
        // Replace: the old one is in the Trash, and undo brings both back
        touch(src + u"/a.txt"_s, "newer");
        answers(d, {u"replace"_s});
        d.bring({url(src + u"/a.txt"_s)}, false);
        QTRY_COMPARE(done.count(), 3);
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("newer"));
        QCOMPARE(read(m_home.filePath(u"data/Trash/files/a.txt"_s)), QByteArray("old"));
        d.undo();
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("old"));
        QCOMPARE(read(src + u"/a.txt"_s), QByteArray("newer"));
        QVERIFY(files(m_home.filePath(u"data/Trash/info"_s)).isEmpty());
        // the same with a copy
        answers(d, {u"replace"_s});
        d.bring({url(src + u"/a.txt"_s)}, true);
        QTRY_COMPARE(done.count(), 4);
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("newer"));
        d.undo();   // one drop, one Undo
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("old"));
        QCOMPARE(read(src + u"/a.txt"_s), QByteArray("newer"));
        d.redo();
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("newer"));
        QCOMPARE(read(m_home.filePath(u"data/Trash/files/a.txt"_s)), QByteArray("old"));
        d.undo();
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("old"));
    }
    // Cmd+Z while files are still being brought: it waits for them and leaves alone what was done before
    void undoWaitsForWhatRuns()
    {
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(desk + u"/first"_s, "first");
        QCOMPARE(d.rename(desk + u"/first"_s, u"renamed"_s), desk + u"/renamed"_s);
        QStringList urls;
        for (int i = 0; i < 300; ++i) {
            touch(src + u"/f%1"_s.arg(i), QByteArray::number(i));
            urls << url(src + u"/f%1"_s.arg(i));
        }
        d.bring(urls, true);
        QCOMPARE(d.undoText(), u"Undo Copy"_s);
        for (int i = 0; i < 5; ++i)   // nothing seems to happen: pressed again and again
            d.undo();
        QVERIFY(QFile::exists(desk + u"/renamed"_s));
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 30000);
        QTRY_COMPARE(files(desk), QStringList{u"renamed"_s});
        QTest::qWait(50);
        QCOMPARE(files(desk), QStringList{u"renamed"_s});
        QCOMPARE(d.undoText(), u"Undo Rename"_s);
        d.redo();
        QCOMPARE(files(desk).size(), 301);
        QCOMPARE(read(desk + u"/f299"_s), QByteArray("299"));
        d.undo();
        // it did nothing in the end: the rename stays all the same
        d.bring({url(src + u"/gone"_s)}, false);
        d.undo();
        QTRY_COMPARE(done.count(), 2);
        QTest::qWait(50);
        QVERIFY(QFile::exists(desk + u"/renamed"_s));
        // something new was done meanwhile: the key isn't about that
        d.bring(urls, false);
        d.undo();
        QCOMPARE(d.rename(desk + u"/renamed"_s, u"again"_s), desk + u"/again"_s);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 3, 30000);
        QTest::qWait(50);
        QCOMPARE(files(desk).size(), 301);
        QVERIFY(QFile::exists(desk + u"/again"_s));
        d.undo();   // last given, first undone
        QVERIFY(QFile::exists(desk + u"/renamed"_s));
        d.undo();
        QCOMPARE(files(desk), QStringList{u"renamed"_s});
        QCOMPARE(files(src).size(), 300);
        // the Trash was emptied: nothing before that is undone instead
        d.forget();
        QVERIFY(d.undoText().isEmpty());
        d.undo();
        QVERIFY(QFile::exists(desk + u"/renamed"_s));
    }
    void redo()
    {
        const QString desk = dir("desk"), trash = m_home.filePath(u"data/Trash"_s);
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        touch(desk + u"/a"_s, "a");
        const QString folder = d.newFolder();
        touch(folder + u"/inside"_s, "in");
        d.rename(desk + u"/a"_s, u"b"_s);
        d.trash({url(desk + u"/b"_s)});
        d.undo(); d.undo(); d.undo();
        QCOMPARE(files(desk), QStringList{u"a"_s});
        d.redo(); d.redo();
        QCOMPARE(read(folder + u"/inside"_s) + read(desk + u"/b"_s), QByteArray("ina"));
        QVERIFY(files(trash + u"/files"_s).isEmpty() && files(trash + u"/info"_s).isEmpty());
        QCOMPARE(d.redoText(), u"Redo Move to Trash"_s);
        d.redo();
        QVERIFY(!QFile::exists(desk + u"/b"_s));
        d.undo();
        QCOMPARE(read(desk + u"/b"_s), QByteArray("a"));
        // taken meanwhile: nothing is overwritten
        d.undo();
        touch(desk + u"/b"_s, "other");
        d.redo();
        QCOMPARE(read(desk + u"/a"_s) + read(desk + u"/b"_s), QByteArray("aother"));
        // the Trash was emptied, and something else has that name in it
        QFile::remove(desk + u"/b"_s);
        d.undo();
        QDir(trash).removeRecursively();
        dir("data/Trash/files"), dir("data/Trash/info"), dir("src");
        const QString name = QFileInfo(folder).fileName();
        QDir().mkpath(m_home.filePath(u"src/"_s + name));
        QVERIFY(QFile::moveToTrash(m_home.filePath(u"src/"_s + name)));
        d.redo();
        QVERIFY(!QFile::exists(folder));
        d.rename(desk + u"/a"_s, u"c"_s);   // something new: nothing to redo
        QVERIFY(d.redoText().isEmpty());
    }
    void applyToAll()
    {
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        QStringList urls;
        for (int i = 0; i < 5; ++i) {
            const QString n = u"/f%1"_s.arg(i);
            touch(desk + n, "old");
            touch(src + n, "new");
            urls << url(src + n);
        }
        answers(d, {u"keepBoth"_s}, true);
        d.bring(urls, false);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(m_asked.size(), 1);
        QCOMPARE(files(desk).size(), 10);
        for (int i = 0; i < 5; ++i)
            QCOMPARE(read(desk + u"/f%1"_s.arg(i)), QByteArray("old"));
        // two items of one name from different folders in one drop
        QDir().mkpath(src + u"/x"_s), QDir().mkpath(src + u"/y"_s);
        touch(src + u"/x/n"_s, "x"), touch(src + u"/y/n"_s, "y");
        answers(d, {u"keepBoth"_s});
        d.bring({url(src + u"/x/n"_s), url(src + u"/y/n"_s)}, false);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(read(desk + u"/n"_s), QByteArray("x"));
        QCOMPARE(read(desk + u"/n 2"_s), QByteArray("y"));
    }
    void aFolderIsNeverReplacedByItsOwnContent()
    {
        const QString desk = dir("desk");
        DesktopFiles d(desk, nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        QDir().mkpath(desk + u"/foo/foo"_s);
        touch(desk + u"/foo/keep"_s), touch(desk + u"/foo/foo/inner"_s);
        answers(d, {u"keepBoth"_s});   // the asker fails the test if Replace were the only way
        d.bring({url(desk + u"/foo/foo"_s)}, false);
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(QFile::exists(desk + u"/foo/keep"_s) && QFile::exists(desk + u"/foo 2/inner"_s));
    }
    void intoFoldersAndItself()
    {
        const QString desk = dir("desk");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        QSignalSpy done(&d, &DesktopFiles::brought);
        QDir().mkpath(desk + u"/Box/in"_s);
        touch(desk + u"/a"_s);
        d.bring({url(desk + u"/a"_s)}, false, desk + u"/Box"_s);
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(QFile::exists(desk + u"/Box/a"_s) && !QFile::exists(desk + u"/a"_s));
        d.bring({url(desk + u"/Box"_s)}, false, desk + u"/Box/in"_s);   // into itself
        d.bring({url(desk + u"/Box"_s)}, true, desk + u"/Box/in"_s);
        QCOMPARE(m_asked.size(), 2);
        QVERIFY(QFile::exists(desk + u"/Box/a"_s));
        d.bring({url(m_home.path())}, false);   // the folder that holds the desktop
        d.bring({url(desk + u"/Box"_s)}, false);   // already here
        d.bring({u"https://example.com/a"_s, url(desk + u"/gone"_s)}, true);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(files(desk), QStringList{u"Box"_s});
    }
    void duplicate()
    {
        const QString desk = dir("desk");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(desk + u"/a.txt"_s, "a");
        d.bring({url(desk + u"/a.txt"_s)}, true);
        QTRY_COMPARE(done.count(), 1);
        d.bring({url(desk + u"/a copy.txt"_s)}, true);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(files(desk), (QStringList{u"a copy 2.txt"_s, u"a copy.txt"_s, u"a.txt"_s}));
    }
    void trashAndBack()
    {
        const QString desk = dir("desk"), trash = m_home.filePath(u"data/Trash"_s);
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(desk + u"/a.txt"_s, "one");
        d.trash({url(desk + u"/a.txt"_s)});
        touch(desk + u"/a.txt"_s, "two");
        d.trash({url(desk + u"/a.txt"_s)});
        QCOMPARE(files(trash + u"/files"_s).size(), 2);
        QCOMPARE(files(trash + u"/info"_s).size(), 2);
        d.undo();
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("two"));
        QCOMPARE(files(trash + u"/info"_s).size(), 1);
        d.undo();   // its old name is taken now: nothing is overwritten
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("two"));
        QCOMPARE(m_asked.size(), 1);
        // dragged out of the Trash: no ghost entry stays behind, and it has its own name again
        QFile::remove(desk + u"/a.txt"_s);
        const QString item = files(trash + u"/files"_s).constFirst();
        d.trash({url(trash + u"/files/"_s + item)});   // it is in there already
        QCOMPARE(files(trash + u"/files"_s).size(), 1);
        d.bring({url(trash + u"/files/"_s + item)}, false);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("one"));
        QVERIFY(files(trash + u"/files"_s).isEmpty() && files(trash + u"/info"_s).isEmpty());
    }
    void failuresAreSaid()
    {
        if (geteuid() == 0)
            QSKIP("root writes everywhere");
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(src + u"/a"_s, "a");
        QDir().mkpath(desk + u"/locked"_s);
        QFile::setPermissions(desk + u"/locked"_s, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        answers(d, {});
        d.bring({url(src + u"/a"_s)}, false, desk + u"/locked"_s);
        d.bring({url(src + u"/a"_s)}, true, desk + u"/locked"_s);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(m_asked.size(), 2);
        QCOMPARE(read(src + u"/a"_s), QByteArray("a"));
        QFile::setPermissions(desk + u"/locked"_s, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QVERIFY(files(desk + u"/locked"_s).isEmpty());
    }
    // thousands of files in one drop: handling one from inside the other used up the stack and took the shell down
    void aHugeDrop()
    {
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        answers(d, {});
        QSignalSpy done(&d, &DesktopFiles::brought);
        QStringList urls;
        for (int i = 0; i < 40000; ++i) {
            const QString p = src + u"/f%1"_s.arg(i);
            if (i % 2)   // every other one is gone by the time it is its turn
                touch(p);
            urls << url(p);
        }
        d.bring(urls, false);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 60000);
        QCOMPARE(files(desk).size(), 20000);
        QCOMPARE(m_asked.size(), 1);   // one alert, not twenty thousand
    }
    // Replace, and then the copy fails (disk full, unreadable): the old file goes back to its place
    void aFailedReplacePutsTheOldOneBack()
    {
        if (geteuid() == 0)
            QSKIP("root reads everything");
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(desk + u"/a.txt"_s, "old");
        touch(src + u"/a.txt"_s, "new");
        QFile::setPermissions(src + u"/a.txt"_s, {});
        answers(d, {u"replace"_s});
        d.bring({url(src + u"/a.txt"_s)}, true);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("old"));
        QCOMPARE(files(desk), QStringList{u"a.txt"_s});
        QVERIFY(files(m_home.filePath(u"data/Trash/info"_s)).isEmpty());
        QVERIFY(d.undoText().isEmpty());   // nothing happened
    }
    // the same file through a linked folder: Replace would put the only copy in the Trash
    void aFileIsNeverReplacedByItself()
    {
        const QString desk = dir("desk"), src = dir("src");
        DesktopFiles d(desk, nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        touch(desk + u"/a.txt"_s, "only");
        QVERIFY(QFile::link(desk, src + u"/way"_s));
        answers(d, {u"keepBoth"_s});
        QStringList offered;
        d.setAsker([&](const QVariantMap &p, DesktopFiles::Reply reply) {
            for (const QVariant &b : p.value(u"buttons"_s).toList())
                offered << b.toMap().value(u"id"_s).toString();
            reply(u"keepBoth"_s, false);
        });
        d.bring({url(src + u"/way/a.txt"_s)}, true);
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(!offered.contains(u"replace"_s));
        QCOMPARE(read(desk + u"/a.txt"_s), QByteArray("only"));
    }
};

QTEST_GUILESS_MAIN(TestDesktopFiles)
#include "tst_desktopfiles.moc"
