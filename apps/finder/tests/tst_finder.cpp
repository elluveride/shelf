// Finder core logic: naming/formatting rules, per-folder view memory, the KIO folder model (sorting, hidden files,
// disclosure expansion, a 10,000-file listing) and real file operations through KIO (mkdir, rename, trash, copy).
#undef QT_NO_CAST_FROM_ASCII   // plain literals in the tables below
#undef QT_RESTRICTED_CAST_FROM_ASCII
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrlQuery>
#include <KRecentDocument>
#include <QProcess>
#include <QStandardPaths>
#include <csignal>
#include <sys/file.h>
#include <unistd.h>

#include "fileops.h"
#include "finderconfig.h"
#include "finderutil.h"
#include "foldermodel.h"
#include "menuexport.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>

using namespace FinderUtil;

using namespace Qt::StringLiterals;

class TestFinder : public QObject
{
    Q_OBJECT
public:
    static void initMain()
    {
        if (qEnvironmentVariableIsSet("SHELF_REPLACE_CHILD"))
            return;   // in replaceInterrupted()'s home
        // KIO's trash worker runs out of process: point every process at a private data dir
        static QTemporaryDir data;
        qputenv("XDG_DATA_HOME", data.path().toUtf8());
        qputenv("XDG_STATE_HOME", (data.path() + QStringLiteral("/state")).toUtf8());
        qputenv("XDG_CONFIG_HOME", (data.path() + QStringLiteral("/config")).toUtf8());
        // KIO trash requires both directories to exist, including its metadata destination.
        QDir().mkpath(data.path() + QStringLiteral("/Trash/files"));
        QDir().mkpath(data.path() + QStringLiteral("/Trash/info"));
        // KIO talks to its workers over a socket in XDG_RUNTIME_DIR. Without one (e.g. makepkg run via sudo -u) Qt
        // falls back to a dir under TMPDIR, whose deep build path overflows the 108-byte socket path limit.
        if (qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR")) {
            static QTemporaryDir runtime(QStringLiteral("/tmp/shelf-rt-XXXXXX"));
            qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());
        }
    }

private:
    static void touch(const QString &path, int bytes = 0)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(bytes, 'x'));
    }
    static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
    {
        QElapsedTimer t;
        t.start();
        while (!cond() && t.elapsed() < ms)
            QTest::qWait(20);
        return cond();
    }
    static QStringList rowNames(const FolderModel &m)
    {
        QStringList out;
        for (int i = 0; i < m.rowCount(); ++i)
            out << m.get(i).value(QStringLiteral("name")).toString();
        return out;
    }

private Q_SLOTS:
    void sizes()
    {
        QCOMPARE(formatSize(0), QStringLiteral("Zero bytes"));
        QCOMPARE(formatSize(512), QStringLiteral("512 bytes"));
        QCOMPARE(formatSize(12'345), QStringLiteral("12 KB"));
        QCOMPARE(formatSize(111'631'362), QStringLiteral("111.6 MB"));
        QCOMPARE(formatSize(2'500'000'000LL), QStringLiteral("2.5 GB"));
    }
    void dates()
    {
        const QDateTime now(QDate(2026, 12, 3), QTime(15, 0));
        QCOMPARE(formatDate(QDateTime(QDate(2026, 12, 3), QTime(9, 41)), now), QStringLiteral("Today at 9:41 AM"));
        QCOMPARE(formatDate(QDateTime(QDate(2026, 12, 2), QTime(18, 52)), now), QStringLiteral("Yesterday at 6:52 PM"));
        QCOMPARE(formatDate(QDateTime(QDate(2018, 7, 14), QTime(18, 52)), now), QStringLiteral("14 Jul 2018 at 6:52 PM"));
        QCOMPARE(formatLongDate(QDateTime(QDate(2018, 7, 14), QTime(18, 52))), QStringLiteral("Saturday, 14 July 2018 at 6:52 PM"));
    }
    void folderErrors()
    {
        const QUrl root(QStringLiteral("file:///root")), nas(QStringLiteral("smb://nas/share"));
        QVERIFY(folderErrorText(KIO::ERR_CANNOT_ENTER_DIRECTORY, root, QStringLiteral("root"), QString()).contains(u"“root” can’t be opened"));
        QVERIFY(folderErrorText(KIO::ERR_DOES_NOT_EXIST, root, QStringLiteral("root"), QString()).contains(u"can’t be found"));
        QVERIFY(folderErrorText(KIO::ERR_CANNOT_CONNECT, nas, QStringLiteral("share"), QString()).contains(u"server “nas”"));
        QCOMPARE(folderErrorText(KIO::ERR_INTERNAL, root, QStringLiteral("root"), QStringLiteral("other")), QStringLiteral("other"));
    }
    void names()
    {
        QCOMPARE(copyName(QStringLiteral("a.txt"), {QStringLiteral("a.txt")}), QStringLiteral("a copy.txt"));
        QCOMPARE(copyName(QStringLiteral("a.txt"), {QStringLiteral("a.txt"), QStringLiteral("a copy.txt")}), QStringLiteral("a copy 2.txt"));
        QCOMPARE(copyName(QStringLiteral("a copy.txt"), {QStringLiteral("a.txt"), QStringLiteral("a copy.txt")}), QStringLiteral("a copy 2.txt"));
        QCOMPARE(copyName(QStringLiteral("Folder"), {QStringLiteral("Folder")}), QStringLiteral("Folder copy"));
        QCOMPARE(copyName(QStringLiteral(".bashrc"), {QStringLiteral(".bashrc")}), QStringLiteral(".bashrc copy"));
        QCOMPARE(keepBothName(QStringLiteral("a.txt"), {QStringLiteral("a.txt")}), QStringLiteral("a 2.txt"));
        QCOMPARE(keepBothName(QStringLiteral("a.txt"), {QStringLiteral("a.txt"), QStringLiteral("a 2.txt")}), QStringLiteral("a 3.txt"));
        QCOMPARE(keepBothName(QStringLiteral("a 2.txt"), {QStringLiteral("a 2.txt")}), QStringLiteral("a 3.txt"));
        QCOMPARE(keepBothName(QStringLiteral("Folder"), {QStringLiteral("Folder")}), QStringLiteral("Folder 2"));
        QCOMPARE(newFolderName({}), QStringLiteral("untitled folder"));
        QCOMPARE(newFolderName({QStringLiteral("untitled folder"), QStringLiteral("untitled folder 2")}), QStringLiteral("untitled folder 3"));
        QVERIFY(validFileName(QStringLiteral(" Report.pdf ")));
        QVERIFY(!validFileName(QStringLiteral("a/b")));
        QVERIFY(!validFileName(QStringLiteral("..")));
        QVERIFY(!validFileName(QStringLiteral("   ")));
        QVERIFY(naturalLess(QStringLiteral("file 2"), QStringLiteral("file 10")));
        QVERIFY(naturalLess(QStringLiteral("apple"), QStringLiteral("Banana")));
    }
    void goTo()
    {
        const QUrl cwd = QUrl::fromLocalFile(QStringLiteral("/home/u/Documents"));
        QCOMPARE(resolveGoTo(QStringLiteral("~"), cwd, QStringLiteral("/home/u")), QUrl::fromLocalFile(QStringLiteral("/home/u")));
        QCOMPARE(resolveGoTo(QStringLiteral("~/Downloads/"), cwd, QStringLiteral("/home/u")), QUrl::fromLocalFile(QStringLiteral("/home/u/Downloads")));
        QCOMPARE(resolveGoTo(QStringLiteral("x/../y"), cwd, QStringLiteral("/home/u")), QUrl::fromLocalFile(QStringLiteral("/home/u/Documents/y")));
        QCOMPARE(resolveGoTo(QStringLiteral("/etc"), cwd, QStringLiteral("/home/u")), QUrl::fromLocalFile(QStringLiteral("/etc")));
        QCOMPARE(resolveGoTo(QStringLiteral("trash:/"), cwd, QStringLiteral("/home/u")), QUrl(QStringLiteral("trash:/")));
        QCOMPARE(serverUrl(QStringLiteral("nas")), QUrl(QStringLiteral("smb://nas/")));
        QCOMPARE(serverUrl(QStringLiteral(" \\\\nas\\media ")), QUrl(QStringLiteral("smb://nas/media")));
        QCOMPARE(serverUrl(QStringLiteral("ssh://pi@raspberry/home/pi")), QUrl(QStringLiteral("sftp://pi@raspberry/home/pi")));
        QCOMPARE(serverUrl(QStringLiteral("https://cloud.example/dav")), QUrl(QStringLiteral("webdavs://cloud.example/dav")));
        QCOMPARE(serverUrl(QStringLiteral("smb://me:pw@nas/x")), QUrl(QStringLiteral("smb://me@nas/x")));
        for (const auto &bad : {"", "~/Documents", "/etc", "afp://mac", "vnc://mac", "smb://", "two words"})
            QVERIFY2(!serverUrl(QString::fromLatin1(bad)).isValid(), bad);
        QVERIFY(!resolveGoTo(QStringLiteral("  "), cwd, QStringLiteral("/home/u")).isValid());
        QCOMPARE(displayName(QUrl(QStringLiteral("trash:/")), QStringLiteral("/home/u")), QStringLiteral("Trash"));
        QCOMPARE(displayName(QUrl(QStringLiteral("remote:/")), QStringLiteral("/home/u")), QStringLiteral("Network"));
        QCOMPARE(displayName(QUrl::fromLocalFile(QStringLiteral("/home/u")), QStringLiteral("/home/u")), QStringLiteral("u"));
        QCOMPARE(displayName(QUrl::fromLocalFile(QStringLiteral("/")), QStringLiteral("/home/u")), QStringLiteral("Computer"));
        const auto chain = pathChain(QUrl::fromLocalFile(QStringLiteral("/home/u/Documents")));
        QCOMPARE(chain.size(), 4);
        QCOMPARE(chain.first(), QUrl::fromLocalFile(QStringLiteral("/")));
        QCOMPARE(chain.last(), QUrl::fromLocalFile(QStringLiteral("/home/u/Documents")));
    }
    void batchNaming()
    {
        const QStringList names{QStringLiteral("trip 1.tar.gz"), QStringLiteral("trip.old"), QStringLiteral("trip.d")};
        const QList<bool> folders{false, false, true};
        const auto made = [&](const QVariantMap &o) { return batchNames(names, folders, o, QDateTime(QDate(2026, 12, 23), QTime(19, 3, 32))); };
        QCOMPARE(made({{"mode", "replace"}, {"find", "trip"}, {"with", "Paris"}}), QStringList({"Paris 1.tar.gz", "Paris.old", "Paris.d"}));
        QCOMPARE(made({{"mode", "replace"}, {"find", "tar"}, {"with", "x"}}), names);   // the extension isn't part of it
        QCOMPARE(made({{"mode", "replace"}, {"find", ""}, {"with", "x"}}), names);
        QCOMPARE(made({{"mode", "add"}, {"text", " new"}, {"before", false}}), QStringList({"trip 1 new.tar.gz", "trip new.old", "trip.d new"}));
        QCOMPARE(made({{"mode", "format"}, {"style", "index"}, {"base", "P "}, {"start", 9}}), QStringList({"P 9.tar.gz", "P 10.old", "P 11"}));
        QCOMPARE(made({{"mode", "format"}, {"style", "counter"}, {"base", " P"}, {"start", 1}, {"before", true}}).constFirst(), QStringLiteral("00001 P.tar.gz"));
        const QStringList dated = batchNames({"a.txt", "b.txt"}, {false, false}, {{"mode", "format"}, {"style", "date"}, {"base", "P"}}, QDateTime(QDate(2026, 12, 23), QTime(19, 3, 32)));
        QCOMPARE(dated, QStringList({"P 2026-12-23 at 7.03.32 PM.txt", "P 2026-12-23 at 7.03.32 PM 2.txt"}));
    }

    static QByteArray content(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(none)"); }

    void batchRenaming()
    {
        QTemporaryDir dir;
        const auto at = [&](const QString &n) { return dir.filePath(n); };
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(at(n)).toString(); };
        const auto put = [&](const QString &n) { QFile f(at(n)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(n.toUtf8()); };
        for (const char *n : {"a", "b", "c", "other"}) put(QString::fromLatin1(n));
        const auto now = [&] { return QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name); };
        FileOps ops;
        // a chain and a circle: each one's content follows its name
        QCOMPARE(ops.batchRename({url("a"), url("b"), url("c")}, {"b", "c", "d"}), QString());
        QCOMPARE(content(at("b")) + content(at("c")) + content(at("d")), QByteArray("abc"));
        ops.undo();
        QCOMPARE(content(at("a")) + content(at("b")) + content(at("c")), QByteArray("abc"));
        QCOMPARE(ops.batchRename({url("a"), url("b"), url("c")}, {"b", "c", "a"}), QString());
        QCOMPARE(content(at("a")) + content(at("b")) + content(at("c")), QByteArray("cab"));
        QCOMPARE(now(), QStringList({"a", "b", "c", "other"}));
        ops.undo();
        QCOMPARE(content(at("a")) + content(at("b")) + content(at("c")), QByteArray("abc"));
        // refused before anything happens: a name in use, twice the same, not a name
        for (const QStringList &bad : {QStringList{"x", "other", "z"}, QStringList{"x", "x", "z"}, QStringList{"x", "y/z", "z"}, QStringList{"x", " ", "z"}}) {
            QVERIFY(!ops.batchRename({url("a"), url("b"), url("c")}, bad).isEmpty());
            QCOMPARE(now(), QStringList({"a", "b", "c", "other"}));
        }
        // fails in the middle (a name that is too long): what was done is undone
        QVERIFY(ops.batchRename({url("a"), url("b"), url("c")}, {"x", QString(300, u'n'), "z"}).contains(QStringLiteral("No item was renamed")));
        QCOMPARE(now(), QStringList({"a", "b", "c", "other"}));
        QCOMPARE(content(at("a")), QByteArray("a"));
        // one of them was deleted meanwhile; a folder that can't be written to
        QVERIFY(!ops.batchRename({url("a"), url("gone")}, {"x", "y"}).isEmpty());
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner);
        QVERIFY(!ops.batchRename({url("a"), url("b")}, {"x", "y"}).isEmpty());
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(now(), QStringList({"a", "b", "c", "other"}));
        QCOMPARE(ops.undoText(), QString());
        // an item whose name stays keeps it to the letter, also the spaces around it
        put(" kept ");
        QCOMPARE(ops.batchRename({url("a"), url(" kept ")}, {"x", " kept "}), QString());
        QVERIFY(now().contains(QStringLiteral(" kept ")) && now().contains(QStringLiteral("x")));
        ops.undo();
        QFile::remove(at(" kept "));
        QCOMPARE(now(), QStringList({"a", "b", "c", "other"}));
        // what is in a folder and the folder itself (search results): undo goes the way back
        QVERIFY(QDir(dir.path()).mkdir("in"));
        put("in/deep");
        QCOMPARE(ops.batchRename({url("in/deep"), url("in")}, {"deeper", "out"}), QString());
        QVERIFY(QFile::exists(at("out/deeper")));
        ops.undo();
        QVERIFY2(QFile::exists(at("in/deep")), qPrintable(now().join(u' ')));
        QDir(at("in")).removeRecursively();
        // undo when somebody took the old name meanwhile: nothing is overwritten
        QCOMPARE(ops.batchRename({url("a"), url("b")}, {"x", "y"}), QString());
        put("a");
        QSignalSpy failed(&ops, &FileOps::failed);
        ops.undo();
        QCOMPARE(failed.size(), 1);
        QCOMPARE(now(), QStringList({"a", "c", "other", "x", "y"}));
    }

    void selectionFolderAndAliases()
    {
        QTemporaryDir dir;
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(dir.filePath(n)).toString(); };
        for (const char *n : {"a", "b"}) touch(dir.filePath(QString::fromLatin1(n)), 10);
        FileOps ops;
        const QString made = ops.newFolderWith({url("a"), url("b")}, QUrl::fromLocalFile(dir.path()).toString());
        QCOMPARE(made, url("New Folder With Items"));
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath("New Folder With Items/b")) && !ops.undoText().isEmpty(); }));
        QVERIFY(!QFile::exists(dir.filePath("a")));
        ops.undo();
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath("a")) && QFile::exists(dir.filePath("b")) && !QFile::exists(dir.filePath("New Folder With Items")); }));
        // the items can't leave: the folder made for them goes again
        QVERIFY(QDir(dir.path()).mkdir("sub"));
        QSignalSpy failed(&ops, &FileOps::failed);
        ops.newFolderWith({url("gone")}, url("sub"));
        QVERIFY(waitFor([&] { return QDir(dir.filePath("sub")).isEmpty(); }));

        const QStringList alias = ops.makeAlias({url("a"), url("a")});
        QCOMPARE(alias, QStringList({url("a alias"), url("a alias 2")}));
        QCOMPARE(ops.original(alias.constFirst()), url("a"));
        QFile::remove(dir.filePath("a"));
        QCOMPARE(ops.original(alias.constFirst()), QString());
        ops.deleteNow({url("a alias"), url("b")});
        QVERIFY(waitFor([&] { return !QFileInfo(dir.filePath("a alias")).isSymLink() && !QFile::exists(dir.filePath("b")); }));
    }

    // What can lose files: Delete Immediately on aliases, and commands that only get half way
    void deleteAndHalfDone()
    {
        QTemporaryDir dir;
        const auto at = [&](const QString &n) { return dir.filePath(n); };
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(at(n)).toString(); };
        QVERIFY(QDir(dir.path()).mkpath("real/deep") && QDir(dir.path()).mkpath("full/sub"));
        touch(at("real/deep/keep"), 10); touch(at("real/keep"), 10); touch(at("other"), 10);
        FileOps ops;
        QSignalSpy failed(&ops, &FileOps::failed);
        // the alias goes, what it stands for stays; also inside a deleted folder, also when it points nowhere
        QVERIFY(QFile::link(at("real"), at("alias")) && QFile::link(at("real"), at("full/sub/alias")) && QFile::link(at("nowhere"), at("broken")));
        ops.deleteNow({url("alias"), url("full"), url("broken")});
        QVERIFY(waitFor([&] { return !QFileInfo(at("alias")).isSymLink() && !QFile::exists(at("full")); }));
        QTest::qWait(300);
        QVERIFY(QFile::exists(at("real/deep/keep")) && QFile::exists(at("real/keep")) && QFile::exists(at("other")));
        // names with characters of URLs
        touch(at("a#b?c%20d"), 10); touch(at("a"), 10);
        ops.deleteNow({url("a#b?c%20d")});
        QVERIFY(waitFor([&] { return !QFile::exists(at("a#b?c%20d")); }));
        QVERIFY(QFile::exists(at("a")));
        // a folder that can't be written to: nothing goes, it is said
        failed.clear();
        QFile::setPermissions(at("real"), QFile::ReadOwner | QFile::ExeOwner);
        ops.deleteNow({url("real/keep")});
        const bool said = waitFor([&] { return failed.size() > 0; });
        const bool kept = QFile::exists(at("real/keep"));
        const QStringList none = ops.makeAlias({url("real/keep")});
        const QString noFolder = ops.newFolderWith({url("other")}, url("real"));
        QFile::setPermissions(at("real"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(said && kept);
        QVERIFY(none.isEmpty() && noFolder.isEmpty() && QFile::exists(at("other")));
        QVERIFY(ops.undoText().isEmpty());
        // New Folder with Selection, one of two is gone: the other isn't lost and comes back with Undo
        ops.newFolderWith({url("other"), url("vanished")}, QUrl::fromLocalFile(dir.path()).toString());
        QTest::qWait(1500);
        QVERIFY(QFile::exists(at("other")) || QFile::exists(at("New Folder With Items/other")));
        if (!QFile::exists(at("other"))) {
            QVERIFY(!ops.undoText().isEmpty());
            ops.undo();
            QVERIFY(waitFor([&] { return QFile::exists(at("other")); }));
        }
        // an alias in the selection moves as an alias
        QVERIFY(QFile::link(at("real"), at("alias")));
        const QString made = ops.newFolderWith({url("alias")}, QUrl::fromLocalFile(dir.path()).toString());
        QVERIFY(!made.isEmpty());
        QVERIFY(waitFor([&] { return QFileInfo(QUrl(made).toLocalFile() + "/alias").isSymLink(); }));
        QVERIFY(QFile::exists(at("real/keep")));
        // a name of 255 bytes has no room for " alias"
        const QString longName(255, u'x');
        touch(at(longName), 1);
        failed.clear();
        QVERIFY(ops.makeAlias({url(longName)}).isEmpty());
        QCOMPARE(failed.size(), 1);
        QVERIFY(QFile::exists(at(longName)));
    }

    void groupsTagsAndSizes()
    {
        const QDateTime now(QDate(2026, 12, 23), QTime(12, 0));
        QCOMPARE(dateGroup(now.addDays(-1), now).title, QStringLiteral("Yesterday"));
        QCOMPARE(dateGroup(now.addDays(-7), now).title, QStringLiteral("Previous 7 Days"));
        QCOMPARE(dateGroup(now.addDays(-60), now).title, QStringLiteral("October"));
        QCOMPARE(dateGroup(now.addYears(-2), now).title, QStringLiteral("2024"));
        QVERIFY(dateGroup(now.addMonths(-3), now).rank < dateGroup(now.addMonths(-5), now).rank && dateGroup(now.addYears(-1), now).rank < dateGroup(now.addYears(-2), now).rank);
        QCOMPARE(nameGroup(QStringLiteral("élan")).title, QStringLiteral("E"));
        QCOMPARE(sizeGroup(0).title, QStringLiteral("Zero Bytes"));

        QTemporaryDir dir;
        touch(dir.filePath("b.txt"), 10); touch(dir.filePath("a.png"), 3000); touch(dir.filePath("c.txt"), 200);
        QVERIFY(QDir(dir.path()).mkpath("big/deep") && QDir(dir.path()).mkdir("small"));
        touch(dir.filePath("big/deep/x"), 50000); touch(dir.filePath("small/y"), 100);
        QVERIFY(::link(qPrintable(dir.filePath("big/deep/x")), qPrintable(dir.filePath("big/again"))) == 0);   // counts once
        QVERIFY(QFile::link("/usr", dir.filePath("big/link")));                                                // isn't followed
        FileOps ops;
        const QString b = QUrl::fromLocalFile(dir.filePath("b.txt")).toString();
        ops.setTag({b}, QStringLiteral("Red"), true);
        FolderModel m;
        QSignalSpy done(&m, &FolderModel::completed);
        m.setGroupBy(QStringLiteral("kind"));
        m.setUrl(QUrl::fromLocalFile(dir.path()));
        QVERIFY(done.wait());
        QCOMPARE(rowNames(m), QStringList({"big", "small", "b.txt", "c.txt", "a.png"}));
        const QVariantList g = m.groups();
        QCOMPARE(g.size(), 3);
        QCOMPARE(g.at(1).toMap().value("title").toString(), QStringLiteral("Documents"));
        QCOMPARE(g.at(1).toMap().value("first").toInt(), 2);
        QCOMPARE(g.at(1).toMap().value("count").toInt(), 2);
        m.setSortAscending(false);   // the headings stay where they are
        QCOMPARE(rowNames(m), QStringList({"small", "big", "c.txt", "b.txt", "a.png"}));
        // an opened folder's contents belong to its heading
        m.toggleExpanded(1);
        QVERIFY(waitFor([&] { return m.rowCount() == 8; }));
        QCOMPARE(m.groups().size(), 3);
        m.toggleExpanded(1);
        const bool xattrs = ops.tags(b) == QStringList("Red");   // not every file system has them
        if (xattrs) {
            m.setGroupBy(QStringLiteral("tags"));
            QCOMPARE(rowNames(m).constFirst(), QStringLiteral("b.txt"));
            QCOMPARE(m.get(0).value("tags").toStringList(), QStringList("Red"));
            ops.setTag({b}, QStringLiteral("Red"), false);
            m.refreshTags();
            QCOMPARE(m.groups().size(), 1);
        }
        m.setGroupBy({});
        m.setSortRole(QStringLiteral("size"));
        QCOMPARE(m.get(m.indexOfName("big")).value("sizeText").toString(), QStringLiteral("--"));
        m.setFolderSizes(true);
        QVERIFY(waitFor([&] { return rowNames(m).constFirst() == u"big"; }));
        const qint64 big = m.get(0).value("size").toLongLong();
        QCOMPARE(big, 50000 + 4);   // and the link itself
        QVERIFY(waitFor([&] { return m.get(m.indexOfName("small")).value("size").toLongLong() == 100; }));
        // gone in the middle of adding up
        for (int i = 0; i < 20; ++i) {
            auto *gone = new FolderModel;
            gone->setFolderSizes(true);
            gone->setUrl(QUrl::fromLocalFile(QStringLiteral("/usr/share")));
            QTest::qWait(i * 5);
            delete gone;
        }
        // created: a real order, newest last
        m.setSortRole(QStringLiteral("created"));
        m.setSortAscending(true);
        QVERIFY(m.indexOfName("b.txt") < m.indexOfName("small"));
    }

    void folderOptions()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("finder.json");
        const QUrl one = QUrl::fromLocalFile("/one"), two = QUrl::fromLocalFile("/two");
        {
            FinderConfig c(file);
            c.setOption(one, "groupBy", "kind");
            c.setOption(one, "iconSize", 96);
            c.setOption(one, "sortRole", "nonsense");
            c.addRecentFolder("file:///one");
            c.addRecentFolder("trash:/");
            QCOMPARE(c.options(two).value("groupBy").toString(), QString());
        }
        {
            FinderConfig c(file);
            QCOMPARE(c.options(one).value("groupBy").toString(), QStringLiteral("kind"));
            QCOMPARE(c.options(one).value("iconSize").toInt(), 96);
            QCOMPARE(c.options(one).value("sortRole").toString(), QStringLiteral("name"));
            QCOMPARE(c.recentFolders(), QStringList("file:///one"));
            c.useAsDefaults(one);
        }
        FinderConfig c(file);
        QCOMPARE(c.options(two).value("groupBy").toString(), QStringLiteral("kind"));
        // a file written by hand, with wrong values
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"options\":{\"file:///one\":{\"iconSize\":\"big\",\"groupBy\":5,\"sortAscending\":false}},\"recentFolders\":[1,\"http://x\"]}");
        f.close();
        FinderConfig odd(file);
        QCOMPARE(odd.options(one).value("iconSize").toInt(), 64);
        QCOMPARE(odd.options(one).value("groupBy").toString(), QString());
        QCOMPARE(odd.options(one).value("sortAscending").toBool(), false);
        QVERIFY(odd.recentFolders().isEmpty());
    }

    void config()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + QStringLiteral("/shelf/finder.json");
        const QUrl docs = QUrl::fromLocalFile(QStringLiteral("/home/u/Documents"));
        {
            FinderConfig c(file);
            QCOMPARE(c.viewFor(docs), QStringLiteral("icons"));
            c.setView(docs, QStringLiteral("columns"));
            c.setView(QUrl(QStringLiteral("trash:")), QStringLiteral("list"));
            c.setView(docs, QStringLiteral("bogus"));   // ignored
            c.setShowPathBar(true);
            c.save();
        }
        FinderConfig c(file);
        QCOMPARE(c.viewFor(docs), QStringLiteral("columns"));
        QCOMPARE(c.viewFor(QUrl::fromLocalFile(QStringLiteral("/home/u/Documents/"))), QStringLiteral("columns"));
        QCOMPARE(c.viewFor(QUrl(QStringLiteral("trash:/"))), QStringLiteral("list"));
        QCOMPARE(c.viewFor(QUrl::fromLocalFile(QStringLiteral("/tmp"))), QStringLiteral("icons"));
        QVERIFY(c.showPathBar());
    }
    void model()
    {
        QTemporaryDir dir;
        touch(dir.filePath(QStringLiteral("b 10.txt")), 10);
        touch(dir.filePath(QStringLiteral("b 2.txt")), 300);
        touch(dir.filePath(QStringLiteral("A.png")), 20);
        touch(dir.filePath(QStringLiteral(".hidden")));
        QDir(dir.path()).mkdir(QStringLiteral("sub"));
        touch(dir.filePath(QStringLiteral("sub/inner.txt")));
        FolderModel m;
        QSignalSpy done(&m, &FolderModel::completed);
        m.setUrl(QUrl::fromLocalFile(dir.path()));
        QVERIFY(done.wait(8000));
        QCOMPARE(rowNames(m), (QStringList{QStringLiteral("A.png"), QStringLiteral("b 2.txt"), QStringLiteral("b 10.txt"), QStringLiteral("sub")}));
        QCOMPARE(m.get(3).value(QStringLiteral("isDir")).toBool(), true);
        QCOMPARE(m.get(0).value(QStringLiteral("thumbable")).toBool(), true);
        QCOMPARE(m.get(1).value(QStringLiteral("sizeText")).toString(), QStringLiteral("300 bytes"));
        // cheap selection accessors (select all / shift ranges / type-select / drags) agree with get()
        QCOMPARE(m.urlAt(2), m.get(2).value(QStringLiteral("url")).toString());
        QCOMPARE(m.indexOfUrl(m.urlAt(3)), 3);
        QCOMPARE(m.urlsInRange(2, 0), (QStringList{m.urlAt(0), m.urlAt(1), m.urlAt(2)}));
        QCOMPARE(m.urlsInRange(0, 99).size(), 4);
        QVERIFY(m.isDirAt(3) && !m.isDirAt(0) && !m.isDirAt(42));
        QCOMPARE(m.findPrefix(QStringLiteral("B 1")), 2);
        QCOMPARE(m.findPrefix(QStringLiteral("su")), 3);
        QCOMPARE(m.findPrefix(QStringLiteral("zzz")), -1);
        QCOMPARE(m.dragUris({m.urlAt(0), m.urlAt(3)}), m.urlAt(0) + QStringLiteral("\r\n") + m.urlAt(3));
        m.setSortRole(QStringLiteral("size"));
        m.setSortAscending(false);
        QCOMPARE(m.get(0).value(QStringLiteral("name")).toString(), QStringLiteral("b 2.txt"));
        m.setSortRole(QStringLiteral("name"));
        m.setSortAscending(true);
        // disclosure triangle: children appear under the folder, one level deeper
        m.toggleExpanded(3);
        QVERIFY(waitFor([&] { return m.rowCount() == 5; }));
        QCOMPARE(m.get(4).value(QStringLiteral("name")).toString(), QStringLiteral("inner.txt"));
        QCOMPARE(m.get(4).value(QStringLiteral("depth")).toInt(), 1);
        m.toggleExpanded(3);
        QCOMPARE(m.rowCount(), 4);
        // hidden files
        m.setShowHidden(true);
        QVERIFY(done.wait(8000));
        QVERIFY(rowNames(m).contains(QStringLiteral(".hidden")));
        // live update: a new file shows up in sorted position
        m.setShowHidden(false);
        QVERIFY(done.wait(8000));
        touch(dir.filePath(QStringLiteral("b 3.txt")));
        QVERIFY(waitFor([&] { return m.indexOfName(QStringLiteral("b 3.txt")) == 2; }));
        // the url index follows live inserts
        QCOMPARE(m.indexOfUrl(QUrl::fromLocalFile(dir.filePath(QStringLiteral("b 10.txt"))).toString()), 3);
    }
    void searchUrls()
    {
        const QUrl docs = QUrl::fromLocalFile(QStringLiteral("/home/u/Documents"));
        const QUrl here = FolderModel::searchUrl(docs, QStringLiteral("rep ort"), false);
        QCOMPARE(here.scheme(), QStringLiteral("filenamesearch"));
        QCOMPARE(QUrlQuery(here).queryItemValue(QStringLiteral("search")), QStringLiteral("rep ort"));
        QCOMPARE(QUrlQuery(here).queryItemValue(QStringLiteral("url")), docs.toString());
        const QUrl mac = FolderModel::searchUrl(docs, QStringLiteral("report"), true);
        QCOMPARE(mac.scheme(), QStringLiteral("baloosearch"));
        QCOMPARE(QUrlQuery(mac).queryItemValue(QStringLiteral("query")), QStringLiteral("report"));
        // Recents, Trash, tags can't be walked by filenamesearch: they search This Mac
        QCOMPARE(FolderModel::searchUrl(QUrl(QStringLiteral("recentlyused:/files")), QStringLiteral("x"), false).scheme(), QStringLiteral("baloosearch"));
    }
    void bigFolder()
    {
        // the IDEA.md 6.1 gate's model side: 10,000 entries list and sort quickly
        QTemporaryDir dir;
        for (int i = 0; i < 10000; ++i)
            touch(dir.filePath(QStringLiteral("file %1.txt").arg(i)));
        FolderModel m;
        QSignalSpy done(&m, &FolderModel::completed);
        QElapsedTimer t;
        t.start();
        m.setUrl(QUrl::fromLocalFile(dir.path()));
        QVERIFY(done.wait(30000));
        const qint64 listMs = t.elapsed();
        QCOMPARE(m.rowCount(), 10000);
        QCOMPARE(m.get(2).value(QStringLiteral("name")).toString(), QStringLiteral("file 2.txt"));
        QCOMPARE(m.get(9999).value(QStringLiteral("name")).toString(), QStringLiteral("file 9999.txt"));
        t.restart();
        m.setSortRole(QStringLiteral("kind"));
        const qint64 sortMs = t.elapsed();
        qInfo("10k folder: listed+sorted in %lld ms, re-sort by kind %lld ms", listMs, sortMs);
        QVERIFY2(listMs < 10000, "10,000-entry listing too slow");
    }
    void fileOps()
    {
        QTemporaryDir dir;
        touch(dir.filePath(QStringLiteral("doc.txt")), 5);
        FileOps ops;
        QSignalSpy finished(&ops, &FileOps::finished);
        const QString d = QUrl::fromLocalFile(dir.path()).toString();
        // new folder
        const QString nf = ops.newFolder(d, {});
        QVERIFY(nf.endsWith(QStringLiteral("/untitled folder")));
        QVERIFY(waitFor([&] { return QFileInfo(dir.filePath(QStringLiteral("untitled folder"))).isDir(); }));
        QCOMPARE(ops.newFolder(d, {}).section(u'/', -1), QStringLiteral("untitled folder 2"));
        QVERIFY(waitFor([&] { return QFileInfo(dir.filePath(QStringLiteral("untitled folder 2"))).isDir(); }));
        // rename
        const QString renamed = ops.rename(QUrl::fromLocalFile(dir.filePath(QStringLiteral("doc.txt"))).toString(), QStringLiteral("notes.txt"));
        QVERIFY(renamed.endsWith(QStringLiteral("/notes.txt")));
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("notes.txt"))) && !QFile::exists(dir.filePath(QStringLiteral("doc.txt"))); }));
        QVERIFY(ops.rename(QUrl::fromLocalFile(dir.filePath(QStringLiteral("notes.txt"))).toString(), QStringLiteral("untitled folder")).isEmpty());
        // drop: copy with Option, move by default on the same volume
        ops.drop({QUrl::fromLocalFile(dir.filePath(QStringLiteral("notes.txt"))).toString()},
                 QUrl::fromLocalFile(dir.filePath(QStringLiteral("untitled folder"))).toString(), Qt::AltModifier);
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("untitled folder/notes.txt"))); }));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("notes.txt"))));
        QVERIFY(FileOps::dropMoves(QUrl::fromLocalFile(dir.filePath(QStringLiteral("notes.txt"))), QUrl::fromLocalFile(dir.path()), 0));
        QVERIFY(!FileOps::dropMoves(QUrl::fromLocalFile(dir.filePath(QStringLiteral("notes.txt"))), QUrl::fromLocalFile(dir.path()), Qt::AltModifier));
        // move to Trash (KIO trash worker into the private XDG_DATA_HOME)
        ops.trash({QUrl::fromLocalFile(dir.filePath(QStringLiteral("notes.txt"))).toString()});
        QVERIFY(waitFor([&] { return !QFile::exists(dir.filePath(QStringLiteral("notes.txt"))); }, 15000));
        QVERIFY(ops.trashFull());
        ops.emptyTrash();
        QVERIFY(waitFor([&] { return !ops.trashFull(); }, 15000));
        // info + path helpers
        const QVariantMap info = ops.info(QUrl::fromLocalFile(dir.filePath(QStringLiteral("untitled folder"))).toString());
        QCOMPARE(info.value(QStringLiteral("kind")).toString(), QStringLiteral("Folder"));
        QCOMPARE(ops.parentUrl(QUrl::fromLocalFile(dir.filePath(QStringLiteral("untitled folder"))).toString()), d);
        QVERIFY(ops.parentUrl(QStringLiteral("file:///")).isEmpty());
        QVERIFY(ops.completions(dir.path() + QStringLiteral("/unt"), d).size() == 2);
    }
    // M4 "no KDE UI": a KIO name conflict comes back as FileOps::askUser (Finder's Golden Gate alert), never as
    // KDE's RenameDialog, and each answer does what the button says
    void conflictAlerts()
    {
        QTemporaryDir src, dst;
        const auto write = [](const QString &path, const QByteArray &data) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        write(src.filePath(QStringLiteral("notes.txt")), "new");
        write(dst.filePath(QStringLiteral("notes.txt")), "old");
        const QString from = QUrl::fromLocalFile(src.filePath(QStringLiteral("notes.txt"))).toString();
        const QString into = QUrl::fromLocalFile(dst.path()).toString();
        const auto read = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        {
            // nobody listening (no QML): the job is answered with Stop instead of waiting forever, and no error alert
            FileOps ops;
            QSignalSpy failed(&ops, &FileOps::failed);
            QSignalSpy done(&ops, &FileOps::busyChanged);
            ops.drop({from}, into, Qt::AltModifier);
            QVERIFY(waitFor([&] { return !ops.busy(); }));
            QCOMPARE(read(dst.filePath(QStringLiteral("notes.txt"))), QByteArray("old"));
            QCOMPARE(failed.count(), 0);
        }
        FileOps ops;
        QSignalSpy failed(&ops, &FileOps::failed);
        QVariantMap prompt;
        QString choice;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &p) {
            prompt = p;
            QTimer::singleShot(0, &ops, [&ops, &choice, p] { ops.answer(p.value(QStringLiteral("id")).toInt(), choice); });
        });
        // Stop: nothing changes, no error alert
        choice = QStringLiteral("stop");
        ops.drop({from}, into, Qt::AltModifier);
        QVERIFY(waitFor([&] { return !prompt.isEmpty() && !ops.busy(); }));
        QCOMPARE(prompt.value(QStringLiteral("kind")).toString(), QStringLiteral("conflict"));
        QCOMPARE(prompt.value(QStringLiteral("title")).toString(),
                 QStringLiteral("An item named \u201cnotes.txt\u201d already exists in this location."));
        QCOMPARE(prompt.value(QStringLiteral("info")).toString(),
                 QStringLiteral("Do you want to replace it with the one you\u2019re copying? The older one goes to the Trash."));
        QStringList ids;
        for (const QVariant &b : prompt.value(QStringLiteral("buttons")).toList())
            ids << b.toMap().value(QStringLiteral("id")).toString();
        QCOMPARE(ids, (QStringList{QStringLiteral("replace"), QStringLiteral("keepBoth"), QStringLiteral("stop")}));
        QCOMPARE(read(dst.filePath(QStringLiteral("notes.txt"))), QByteArray("old"));
        QCOMPARE(failed.count(), 0);
        // Keep Both: "notes 2.txt" next to the old one
        prompt.clear();
        choice = QStringLiteral("keepBoth");
        ops.drop({from}, into, Qt::AltModifier);
        QVERIFY(waitFor([&] { return QFile::exists(dst.filePath(QStringLiteral("notes 2.txt"))); }));
        QCOMPARE(read(dst.filePath(QStringLiteral("notes 2.txt"))), QByteArray("new"));
        QCOMPARE(read(dst.filePath(QStringLiteral("notes.txt"))), QByteArray("old"));
        // Replace: the old one goes to the Trash
        prompt.clear();
        choice = QStringLiteral("replace");
        ops.drop({from}, into, Qt::AltModifier);
        QVERIFY(waitFor([&] { return read(dst.filePath(QStringLiteral("notes.txt"))) == "new"; }));
        QCOMPARE(failed.count(), 0);
        // pasting into another folder asks too (pasting next to the original still makes "notes copy.txt")
        prompt.clear();
        choice = QStringLiteral("stop");
        ops.copy({from});
        ops.paste(into, {QStringLiteral("notes.txt"), QStringLiteral("notes 2.txt")});
        QVERIFY(waitFor([&] { return !prompt.isEmpty() && !ops.busy(); }));
        QCOMPARE(prompt.value(QStringLiteral("kind")).toString(), QStringLiteral("conflict"));
    }
    // "Replace" never deletes: the old item is in the Trash, undo brings it back, and a job that stops or fails halfway
    // leaves it where it was
    void replaceKeepsTheOld()
    {
        QTemporaryDir root;
        const auto p = [&](const char *n) { return root.filePath(QString::fromLatin1(n)); };
        const auto url = [&](const char *n) { return QUrl::fromLocalFile(p(n)).toString(); };
        const auto write = [&](const char *n, const QByteArray &data) {
            QDir().mkpath(QFileInfo(p(n)).absolutePath());
            QFile f(p(n));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        const auto read = [&](const char *n) { QFile f(p(n)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("-"); };
        const QString trash = qEnvironmentVariable("XDG_DATA_HOME") + QStringLiteral("/Trash/");
        const auto trashed = [&] {
            QStringList all;
            QDirIterator it(trash + QStringLiteral("files"), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                QFile f(it.next());
                if (f.open(QIODevice::ReadOnly))
                    all << QString::fromLatin1(f.readAll());
            }
            all.sort();
            return all;
        };
        const auto infos = [&] { return QDir(trash + QStringLiteral("info")).entryList(QDir::Files).size(); };
        const auto clear = [&] {   // the directories stay: the running trash worker needs them
            for (const char *d : {"files", "info"}) {
                QDirIterator it(trash + QLatin1String(d), QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
                while (it.hasNext()) {
                    const QFileInfo fi = it.nextFileInfo();
                    fi.isDir() ? QDir(fi.filePath()).removeRecursively() : QFile::remove(fi.filePath());
                }
            }
        };
        clear();
        FileOps ops;
        QSignalSpy failed(&ops, &FileOps::failed);
        QStringList answers;   // one per question; the last one repeats
        bool all = false;
        int asked = 0;
        QStringList titles;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            ++asked;
            titles << q.value(QStringLiteral("title")).toString() + u' ' + q.value(QStringLiteral("info")).toString();
            const QString a = answers.size() > 1 ? answers.takeFirst() : answers.first();
            QTimer::singleShot(0, &ops, [&ops, &all, q, a] { ops.answer(q.value(QStringLiteral("id")).toInt(), a, all); });
        });
        const auto idle = [&] { return waitFor([&] { return !ops.busy(); }, 15000); };

        // copy over a file, undo
        write("a/f.txt", "new"); write("b/f.txt", "old");
        answers = {QStringLiteral("replace")};
        ops.drop({url("a/f.txt")}, url("b"), Qt::AltModifier);
        QVERIFY(idle());
        QCOMPARE(read("b/f.txt"), QByteArray("new"));
        QCOMPARE(trashed(), QStringList{QStringLiteral("old")});
        ops.undo();
        QVERIFY(waitFor([&] { return read("b/f.txt") == "old"; }, 15000));
        QCOMPARE(read("a/f.txt"), QByteArray("new"));
        QCOMPARE(trashed(), QStringList{QStringLiteral("new")});   // the undone copy
        QCOMPARE(infos(), 1);

        // move over a file, undo
        ops.drop({url("a/f.txt")}, url("b"), 0);
        QVERIFY(idle());
        QCOMPARE(read("b/f.txt"), QByteArray("new"));
        QCOMPARE(read("a/f.txt"), QByteArray("-"));
        QVERIFY(trashed().contains(QStringLiteral("old")));
        ops.undo();
        QVERIFY(waitFor([&] { return read("b/f.txt") == "old" && read("a/f.txt") == "new"; }, 15000));

        // several with Apply to All: asked once, every old one kept
        clear();
        write("m/1", "new1"); write("m/2", "new2"); write("m/3", "new3"); write("n/1", "old1"); write("n/2", "old2"); write("n/3", "old3");
        asked = 0; all = true;
        ops.drop({url("m/1"), url("m/2"), url("m/3")}, url("n"), 0);
        QVERIFY(idle());
        QCOMPARE(asked, 1);
        QCOMPARE(read("n/3"), QByteArray("new3"));
        QCOMPARE(trashed(), (QStringList{QStringLiteral("old1"), QStringLiteral("old2"), QStringLiteral("old3")}));
        ops.undo();
        QVERIFY(waitFor([&] { return read("n/1") == "old1" && read("n/2") == "old2" && read("n/3") == "old3" && read("m/2") == "new2"; }, 15000));

        // merge: KIO overwrites inside a merged folder without asking; only the common files make room, undo leaves the rest
        for (const bool move : {false, true}) {
            clear();
            QDir(p("s")).removeRecursively(); QDir(p("d")).removeRecursively();
            write("s/dir/both", "new"); write("s/dir/sub/both", "newsub"); write("s/dir/sub/only-new", "x"); write("s/dir/fresh/y", "y");
            write("s/dir/.hidden", "newh"); write("s/dir/kind", "file");
            write("d/dir/both", "old"); write("d/dir/sub/both", "oldsub"); write("d/dir/mine", "mine"); write("d/dir/.hidden", "oldh");
            write("d/dir/kind/inside", "wasfolder");
            asked = 0; all = false; titles.clear();
            ops.drop({url("s/dir")}, url("d"), move ? 0 : int(Qt::AltModifier));
            QVERIFY(idle());
            QCOMPARE(failed.count(), 0);
            QVERIFY2(asked == 1, qPrintable(titles.join(u'\n')));
            QCOMPARE(read("d/dir/both"), QByteArray("new"));
            QCOMPARE(read("d/dir/sub/both"), QByteArray("newsub"));
            QCOMPARE(read("d/dir/kind"), QByteArray("file"));
            QCOMPARE(read("d/dir/mine"), QByteArray("mine"));
            QCOMPARE(read("s/dir/both"), move ? QByteArray("-") : QByteArray("new"));
            QCOMPARE(trashed(), (QStringList{QStringLiteral("old"), QStringLiteral("oldh"), QStringLiteral("oldsub"), QStringLiteral("wasfolder")}));
            ops.undo();
            QVERIFY(waitFor([&] { return read("d/dir/both") == "old" && read("d/dir/sub/both") == "oldsub" && read("d/dir/.hidden") == "oldh"
                                         && read("d/dir/kind/inside") == "wasfolder"; }, 15000));
            QCOMPARE(read("d/dir/mine"), QByteArray("mine"));
            QCOMPARE(read("d/dir/fresh/y"), QByteArray("-"));
            QCOMPARE(read("d/dir/sub/only-new"), QByteArray("-"));
            QCOMPARE(read("s/dir/both"), QByteArray("new"));
            QCOMPARE(read("s/dir/sub/only-new"), QByteArray("x"));
        }

        // Stop at the second conflict: the first is replaced (old one in the Trash), the second untouched
        clear();
        write("m/1", "new1"); write("m/2", "new2"); write("n/1", "old1"); write("n/2", "old2");
        answers = {QStringLiteral("replace"), QStringLiteral("stop")};
        ops.drop({url("m/1"), url("m/2")}, url("n"), Qt::AltModifier);
        QVERIFY(idle());
        QCOMPARE(read("n/2"), QByteArray("old2"));
        QVERIFY(read("n/1") == "old1" || trashed() == QStringList{QStringLiteral("old1")});

        // the copy fails (unreadable source): the old file is back in its place
        if (::geteuid() != 0) {
            clear();
            write("q/f", "new"); write("r/f", "old");
            QVERIFY(QFile::setPermissions(p("q/f"), {}));
            answers = {QStringLiteral("replace"), QStringLiteral("stop")};
            ops.drop({url("q/f")}, url("r"), Qt::AltModifier);
            QVERIFY(idle());
            QCOMPARE(read("r/f"), QByteArray("old"));
            QVERIFY(trashed().isEmpty());
        }
        // the Trash can't take it: nothing happens
        failed.clear();
        write("t/f", "new"); write("u/f", "old");
        QVERIFY(QFile::setPermissions(p("u"), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        answers = {QStringLiteral("replace"), QStringLiteral("stop")};
        ops.drop({url("t/f")}, url("u"), 0);
        QVERIFY(idle());
        QVERIFY(QFile::setPermissions(p("u"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        QCOMPARE(read("u/f"), QByteArray("old"));
        QCOMPARE(read("t/f"), QByteArray("new"));
    }
    // run by replaceInterrupted(): replaces b/f with a/f and is killed once the old one is in the Trash
    void replaceChild()
    {
        const QString dir = qEnvironmentVariable("SHELF_REPLACE_CHILD");
        if (dir.isEmpty())
            QSKIP("only as a child process");
        FileOps ops;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            QTimer::singleShot(0, &ops, [&ops, q] { ops.answer(q.value(QStringLiteral("id")).toInt(), QStringLiteral("replace")); });
        });
        connect(&ops, &FileOps::trashChanged, this, [dir] {
            if (!QFile::exists(dir + QStringLiteral("/b/f")))
                ::kill(::getpid(), SIGKILL);
        });
        ops.drop({QUrl::fromLocalFile(dir + QStringLiteral("/a/f")).toString()}, QUrl::fromLocalFile(dir + QStringLiteral("/b")).toString(), Qt::AltModifier);
        waitFor([&] { return !ops.busy(); });
        QFAIL("wasn't killed");
    }
    // Finder is killed (logout, crash) between "the old one is in the Trash" and "the new one is there"
    void replaceInterrupted()
    {
        QTemporaryDir root;
        QDir(root.path()).mkpath(QStringLiteral("a"));
        QDir(root.path()).mkpath(QStringLiteral("b"));
        const auto write = [&](const char *n, const QByteArray &data) { QFile f(root.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data); };
        const auto read = [&](const char *n) { QFile f(root.filePath(QString::fromLatin1(n))); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("-"); };
        write("a/f", "new");
        write("b/f", "old");
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("SHELF_REPLACE_CHILD"), root.path());
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("replaceChild")});
        QVERIFY(child.waitForFinished(20000));
        QCOMPARE(child.exitStatus(), QProcess::CrashExit);
        QCOMPARE(read("b/f"), QByteArray("-"));
        FileOps ops;
        QSignalSpy failed(&ops, &FileOps::failed);
        QMetaObject::invokeMethod(&ops, "recoverInterrupted");
        QVERIFY(waitFor([&] { return read("b/f") == "old"; }));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY2(failed.at(0).at(0).toString().contains(u"\u201cf\u201d"), qPrintable(failed.at(0).at(0).toString()));
    }
    // While a Replace runs its journal is locked, and it says where the old item went
    void replaceJournalIsHeld()
    {
        QTemporaryDir root;
        const auto write = [&](const QString &n, const QByteArray &data) { QDir().mkpath(QFileInfo(root.filePath(n)).path()); QFile f(root.filePath(n)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data); };
        write(QStringLiteral("a/f"), "new");
        write(QStringLiteral("b/f"), "old");
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/shelf/finder-replace");
        QDir(dir).removeRecursively();
        FileOps ops;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            QTimer::singleShot(0, &ops, [&ops, q] { ops.answer(q.value(QStringLiteral("id")).toInt(), QStringLiteral("replace")); });
        });
        int seen = 0;
        connect(&ops, &FileOps::trashChanged, this, [&] {
            const QStringList names = QDir(dir).entryList(QDir::Files);
            if (seen || names.isEmpty())
                return;
            ++seen;
            QCOMPARE(names.size(), 1);
            QVERIFY(names.constFirst().endsWith(u".json"));
            QFile f(dir + u'/' + names.constFirst());
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY(::flock(f.handle(), LOCK_EX | LOCK_NB) != 0);
            QVERIFY(f.readAll().contains("\"trash\":"));
            FileOps other;                       // a second Finder leaves it alone
            QSignalSpy failed(&other, &FileOps::failed);
            other.recoverInterrupted();
            QCOMPARE(failed.count(), 0);
        });
        ops.drop({QUrl::fromLocalFile(root.filePath(QStringLiteral("a/f"))).toString()}, QUrl::fromLocalFile(root.filePath(QStringLiteral("b"))).toString(), Qt::AltModifier);
        QVERIFY(waitFor([&] { return !ops.busy(); }));
        QCOMPARE(seen, 1);
        QFile f(root.filePath(QStringLiteral("b/f")));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("new"));
        QVERIFY(QDir(dir).isEmpty());
    }
    // The next start puts back what the journal means and nothing else
    void recoverOnlyTheRightItem()
    {
        QTemporaryDir root;
        const QString trash = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash");
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/shelf/finder-replace");
        for (const QString &d : QStringList{trash + QStringLiteral("/files"), trash + QStringLiteral("/info"), dir, root.filePath(QStringLiteral("d"))})
            QVERIFY(QDir().mkpath(d));
        const auto put = [](const QString &path, const QByteArray &data) { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data); };
        const auto trashed = [&](const QString &name, const QString &from, const QByteArray &data) {
            put(trash + QStringLiteral("/files/") + name, data);
            put(trash + QStringLiteral("/info/") + name + QStringLiteral(".trashinfo"), "[Trash Info]\nPath=" + QUrl::toPercentEncoding(from, "/") + "\nDeletionDate=2026-12-23T10:00:00\n");
        };
        const auto journal = [&](const QByteArray &lines) { put(dir + QStringLiteral("/j.json"), lines); };
        const QByteArray since = QByteArray::number(QDateTime::currentMSecsSinceEpoch() - 60000);
        const QString x = root.filePath(QStringLiteral("d/recover-x")), y = root.filePath(QStringLiteral("d/recover-y")), z = root.filePath(QStringLiteral("d/recover-z"));
        const QString xInTrash = trash + QStringLiteral("/files/recover-x");
        const auto plan = [&](const QString &p) { return "{\"path\":\"" + p.toUtf8() + "\",\"since\":" + since + "}\n"; };
        const auto went = [&](const QString &p, const QString &t) { return "{\"path\":\"" + p.toUtf8() + "\",\"trash\":\"" + t.toUtf8() + "\"}\n"; };
        FileOps ops;

        // the Trash was emptied since, and something else has the name in it now
        trashed(QStringLiteral("recover-x"), QStringLiteral("/somewhere/else/recover-x"), "somebody else's");
        journal(plan(x) + went(x, xInTrash));
        ops.recoverInterrupted();
        QVERIFY(!QFile::exists(x));
        QVERIFY(QFile::exists(xInTrash));

        // the right one goes back; the one after it was never touched by Finder: the user put it in the Trash himself
        trashed(QStringLiteral("recover-x"), x, "x");
        trashed(QStringLiteral("recover-z"), z, "z");
        put(y, "y");
        journal(plan(x) + plan(y) + plan(z) + went(x, xInTrash));
        ops.recoverInterrupted();
        QVERIFY(QFile::exists(x));
        QVERIFY(!QFile::exists(xInTrash));
        QVERIFY(!QFile::exists(z));

        // never over something newer
        put(x, "newer");
        trashed(QStringLiteral("recover-x"), x, "old");
        journal(plan(x) + went(x, xInTrash));
        ops.recoverInterrupted();
        QFile f(x);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("newer"));
        QVERIFY(QFile::exists(xInTrash));
        QVERIFY(QDir(dir).entryList(QDir::Files).isEmpty());
        for (const char *n : {"files/recover-x", "info/recover-x.trashinfo", "files/recover-z", "info/recover-z.trashinfo"})
            QFile::remove(trash + u'/' + QString::fromLatin1(n));
    }
    // Cmd+Q while something is being replaced: Finder goes when the job is done, not in the middle of it
    void quitWaitsForJobs()
    {
        QTemporaryDir root;
        QDir(root.path()).mkpath(QStringLiteral("a"));
        QDir(root.path()).mkpath(QStringLiteral("b"));
        for (const char *n : {"a/f", "b/f"}) {
            QFile f(root.filePath(QString::fromLatin1(n)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(n);
        }
        FileOps ops;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            QTimer::singleShot(0, &ops, [&ops, q] { ops.answer(q.value(QStringLiteral("id")).toInt(), QStringLiteral("replace")); });
        });
        ops.drop({QUrl::fromLocalFile(root.filePath(QStringLiteral("a/f"))).toString()}, QUrl::fromLocalFile(root.filePath(QStringLiteral("b"))).toString(), Qt::AltModifier);
        QVERIFY(ops.busy());
        QEvent quit(QEvent::Quit);
        QCoreApplication::sendEvent(qApp, &quit);
        QVERIFY(!quit.isAccepted());
        QVERIFY(waitFor([&] { return !ops.busy(); }));
        QFile f(root.filePath(QStringLiteral("b/f")));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("a/f"));
    }
    // the same folder under two names (a linked folder): never moved into itself, never merged with itself
    void linkedFolders()
    {
        QTemporaryDir root;
        const auto p = [&](const char *n) { return root.filePath(QString::fromLatin1(n)); };
        const auto url = [&](const char *n) { return QUrl::fromLocalFile(p(n)).toString(); };
        QDir().mkpath(p("real/foo/sub"));
        for (const char *n : {"real/foo/one", "real/foo/two", "real/foo/sub/three"}) {
            QFile f(p(n));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(n);
        }
        QVERIFY(QFile::link(p("real"), p("alias")));
        const auto intact = [&] {
            for (const char *n : {"real/foo/one", "real/foo/two", "real/foo/sub/three"}) {
                QFile f(p(n));
                if (!f.open(QIODevice::ReadOnly) || f.readAll() != n)
                    return false;
            }
            return true;
        };
        FileOps ops;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            QString a = QStringLiteral("stop");
            for (const QVariant &b : q.value(QStringLiteral("buttons")).toList())
                if (b.toMap().value(QStringLiteral("id")).toString() == u"replace")
                    a = QStringLiteral("replace");
            QTimer::singleShot(0, &ops, [&ops, q, a] { ops.answer(q.value(QStringLiteral("id")).toInt(), a, false); });
        });
        const auto idle = [&] { return waitFor([&] { return !ops.busy(); }, 15000); };
        for (const int modifiers : {0, int(Qt::AltModifier)}) {
            ops.drop({url("real/foo")}, url("alias/foo/sub"), modifiers);
            QVERIFY(idle());
            QVERIFY2(intact(), modifiers ? "copy into itself" : "move into itself");
            ops.drop({url("real/foo")}, url("alias"), modifiers);
            QVERIFY(idle());
            QVERIFY2(intact(), modifiers ? "copy onto itself" : "move onto itself");
            // a folder elsewhere whose "sub" is a link to the one inside the source: the merge stops there
            QDir(p("other")).removeRecursively();
            QDir().mkpath(p("other/foo"));
            QVERIFY(QFile::link(p("real/foo/sub"), p("other/foo/sub")));
            ops.drop({url("real/foo")}, url("other"), modifiers);
            QVERIFY(idle());
            QVERIFY2(intact(), modifiers ? "copy over a link to itself" : "move over a link to itself");
        }
    }
    void undoAndArchives()
    {
        QTemporaryDir dir;
        touch(dir.filePath(QStringLiteral("a.txt")), 3);
        FileOps ops;
        const QString d = QUrl::fromLocalFile(dir.path()).toString();
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(dir.filePath(n)).toString(); };
        QVERIFY(ops.undoText().isEmpty());
        // duplicate -> "a copy.txt"; undo puts the copy in the Trash
        const QStringList dup = ops.duplicate({url(QStringLiteral("a.txt"))}, {QStringLiteral("a.txt")});
        QCOMPARE(dup, QStringList{url(QStringLiteral("a copy.txt"))});
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("a copy.txt"))) && !ops.undoText().isEmpty(); }));
        QCOMPARE(ops.undoText(), QStringLiteral("Undo Duplicate"));
        ops.undo();
        QVERIFY(waitFor([&] { return !QFile::exists(dir.filePath(QStringLiteral("a copy.txt"))); }, 15000));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("a.txt"))));
        // rename, then undo
        ops.rename(url(QStringLiteral("a.txt")), QStringLiteral("b.txt"));
        QVERIFY(waitFor([&] { return ops.undoText() == u"Undo Rename"; }));
        ops.undo();
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("a.txt"))) && !QFile::exists(dir.filePath(QStringLiteral("b.txt"))); }));
        // move to Trash, then undo brings it back
        ops.trash({url(QStringLiteral("a.txt"))});
        QVERIFY(waitFor([&] { return ops.undoText() == u"Undo Move to Trash"; }, 15000));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("a.txt"))));
        ops.undo();
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("a.txt"))); }, 15000));
        // new folder, then undo
        ops.newFolder(d, {});
        QVERIFY(waitFor([&] { return ops.undoText() == u"Undo New Folder"; }));
        ops.undo();
        QVERIFY(waitFor([&] { return !QFileInfo::exists(dir.filePath(QStringLiteral("untitled folder"))); }, 15000));
        // Put Back from the Trash
        ops.trash({url(QStringLiteral("a.txt"))});
        QVERIFY(waitFor([&] { return !QFile::exists(dir.filePath(QStringLiteral("a.txt"))); }, 15000));
        const QStringList trashed = QDir(qEnvironmentVariable("XDG_DATA_HOME") + QStringLiteral("/Trash/files")).entryList(QDir::Files);
        QVERIFY(trashed.contains(QStringLiteral("a.txt")));
        ops.putBack({QStringLiteral("trash:/0-a.txt")});
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("a.txt"))); }, 15000));
        // compress a folder -> pack.zip; expanding it gives the folder back (first free name: "pack 2")
        QDir(dir.path()).mkdir(QStringLiteral("pack"));
        touch(dir.filePath(QStringLiteral("pack/inner.txt")), 7);
        QSignalSpy finished(&ops, &FileOps::finished);
        ops.setArchiveTool(QStringLiteral(""));
        const QString zip = ops.compress({url(QStringLiteral("pack"))}, d);
        QCOMPARE(zip, url(QStringLiteral("pack.zip")));
        QVERIFY(waitFor([&] { return finished.count() > 0 && finished.last().at(0).toString() == u"compress"; }));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("pack.zip"))));
        QVERIFY(ops.isArchive(QStringLiteral("application/zip")) && !ops.isArchive(QStringLiteral("text/plain")));
        const QString out = ops.extract(zip);
        QCOMPARE(out, url(QStringLiteral("pack 2")));   // "pack" exists
        QVERIFY(waitFor([&] { return finished.last().at(0).toString() == u"extract"; }));
        QFile inner(dir.filePath(QStringLiteral("pack 2/inner.txt")));
        QVERIFY(inner.open(QIODevice::ReadOnly));
        QCOMPARE(inner.readAll().size(), 7);
        // the same through Archive Utility: the names it chose come back, and Undo knows them
        if (const QString tool = QCoreApplication::applicationDirPath() + QStringLiteral("/shelf-archive-utility"); QFile::exists(tool)) {
            ops.setArchiveTool(tool);
            finished.clear();
            ops.compress({url(QStringLiteral("pack"))}, d);
            QVERIFY(waitFor([&] { return finished.count() == 1; }));
            QCOMPARE(finished.last().at(1).toString(), url(QStringLiteral("pack 2.zip")));
            ops.extract(url(QStringLiteral("pack 2.zip")));
            QVERIFY(waitFor([&] { return finished.count() == 2; }));
            QCOMPARE(finished.last().at(0).toString(), QStringLiteral("extract"));
            QCOMPARE(finished.last().at(1).toString(), url(QStringLiteral("pack 3")));
            QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("pack 3/inner.txt"))).size(), 7);
        }
        QCOMPARE(FileOps::archiveStem(QStringLiteral("x.tar.gz")), QStringLiteral("x"));
        QCOMPARE(FileOps::archiveStem(QStringLiteral(".zip")), QStringLiteral(".zip"));
        // opening a file from Finder adds it to Recents (the XBEL history recentlyused:/ reads)
        // (KRecentDocument ignores files in the temp dir and paths with a hidden component, like this worktree's)
        QTemporaryDir notTemp(QStringLiteral("/var/tmp/shelf-recent-XXXXXX"));
        touch(notTemp.filePath(QStringLiteral("r.txt")));
        FileOps::noteRecent(QUrl::fromLocalFile(notTemp.filePath(QStringLiteral("r.txt"))));
        QVERIFY(KRecentDocument::recentUrls().contains(QUrl::fromLocalFile(notTemp.filePath(QStringLiteral("r.txt")))));
        // copy paths
        ops.copyPaths({url(QStringLiteral("a.txt")), url(QStringLiteral("pack"))});
        QCOMPARE(QGuiApplication::clipboard()->text(), dir.filePath(QStringLiteral("a.txt")) + u'\n' + dir.filePath(QStringLiteral("pack")));
    }
    // Redo, and what neither Undo nor Redo may do: write over a file somebody else put there, or lose one
    void redo()
    {
        QTemporaryDir dir;
        const auto path = [&](const QString &n) { return dir.filePath(n); };
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(dir.filePath(n)).toString(); };
        const auto size = [&](const QString &n) { const QFileInfo fi(dir.filePath(n)); return fi.exists() ? fi.size() : -1; };
        FileOps ops;
        QSignalSpy finished(&ops, &FileOps::finished);
        const auto undone = [&](const QString &redo) { return waitFor([&] { return ops.redoText() == redo && ops.busy() == 0; }, 15000); };
        const auto done = [&](const QString &undo) { return waitFor([&] { return ops.undoText() == undo && ops.busy() == 0; }, 15000); };
        const QString d = QUrl::fromLocalFile(dir.path()).toString();
        QVERIFY(ops.redoText().isEmpty());
        ops.redo();                                    // nothing to redo

        // rename: there and back, twice
        touch(path(u"a"_s), 3);
        ops.rename(url(u"a"_s), u"b"_s);
        QVERIFY(done(u"Undo Rename"_s));
        for (int i = 0; i < 2; ++i) {
            ops.undo();
            QVERIFY(undone(u"Redo Rename"_s));
            QCOMPARE(size(u"a"_s), 3);
            QCOMPARE(size(u"b"_s), -1);
            QVERIFY(ops.undoText().isEmpty());
            ops.redo();
            QVERIFY(done(u"Undo Rename"_s));
            QCOMPARE(size(u"b"_s), 3);
            QCOMPARE(size(u"a"_s), -1);
            QVERIFY(ops.redoText().isEmpty());
        }
        // the name has gone to another file meanwhile: Undo leaves both alone and can be tried again
        touch(path(u"a"_s), 5);
        ops.undo();                                    // nobody answers here: Stop
        QVERIFY(waitFor([&] { return ops.busy() == 0 && !ops.undoText().isEmpty(); }, 15000));
        QCOMPARE(size(u"a"_s), 5);
        QCOMPARE(size(u"b"_s), 3);
        QFile::remove(path(u"a"_s));
        ops.undo();
        QVERIFY(undone(u"Redo Rename"_s));
        QCOMPARE(size(u"a"_s), 3);
        // the same for Redo
        touch(path(u"b"_s), 9);
        ops.redo();
        QVERIFY(undone(u"Redo Rename"_s));
        QCOMPARE(size(u"a"_s), 3);
        QCOMPARE(size(u"b"_s), 9);
        QFile::remove(path(u"b"_s));

        // a new command empties Redo
        ops.newFolder(d, {});
        QVERIFY(done(u"Undo New Folder"_s));
        QVERIFY(ops.redoText().isEmpty());
        // something put into the new folder goes to the Trash and comes back with it
        touch(path(u"untitled folder/inside"_s), 4);
        ops.undo();
        QVERIFY(undone(u"Redo New Folder"_s));
        QVERIFY(!QFileInfo::exists(path(u"untitled folder"_s)));
        ops.redo();
        QVERIFY(done(u"Undo New Folder"_s));
        QCOMPARE(size(u"untitled folder/inside"_s), 4);

        // duplicate: the copy, edited before it was undone, comes back as it was
        ops.duplicate({url(u"a"_s)}, {u"a"_s});
        QVERIFY(done(u"Undo Duplicate"_s));
        touch(path(u"a copy"_s), 77);
        ops.undo();
        QVERIFY(undone(u"Redo Duplicate"_s));
        QCOMPARE(size(u"a copy"_s), -1);
        ops.redo();
        QVERIFY(done(u"Undo Duplicate"_s));
        QCOMPARE(size(u"a copy"_s), 77);

        // Move to Trash
        ops.trash({url(u"a"_s), url(u"a copy"_s)});
        QVERIFY(done(u"Undo Move to Trash"_s));
        ops.undo();
        QVERIFY(undone(u"Redo Move to Trash"_s));
        QCOMPARE(size(u"a copy"_s), 77);
        ops.redo();
        QVERIFY(done(u"Undo Move to Trash"_s));
        QCOMPARE(size(u"a"_s), -1);
        ops.undo();
        QVERIFY(undone(u"Redo Move to Trash"_s));
        QCOMPARE(size(u"a"_s), 3);

        // move into a folder; New Folder with Selection
        ops.drop({url(u"a"_s)}, url(u"untitled folder"_s), 0);
        QVERIFY(done(u"Undo Move"_s));
        ops.undo();
        QVERIFY(undone(u"Redo Move"_s));
        QCOMPARE(size(u"a"_s), 3);
        ops.redo();
        QVERIFY(done(u"Undo Move"_s));
        QCOMPARE(size(u"untitled folder/a"_s), 3);
        ops.undo();
        QVERIFY(undone(u"Redo Move"_s));
        ops.newFolderWith({url(u"a"_s), url(u"a copy"_s)}, d);
        QVERIFY(done(u"Undo New Folder with Selection"_s));
        ops.undo();
        QVERIFY(undone(u"Redo New Folder with Selection"_s));
        QVERIFY(!QFileInfo::exists(path(u"New Folder With Items"_s)));
        ops.redo();
        QVERIFY(done(u"Undo New Folder with Selection"_s));
        QCOMPARE(size(u"New Folder With Items/a copy"_s), 77);
        ops.undo();
        QVERIFY(undone(u"Redo New Folder with Selection"_s));

        // Rename Items
        QCOMPARE(ops.batchRename({url(u"a"_s), url(u"a copy"_s)}, {u"a copy"_s, u"a"_s}), QString());   // they swap
        ops.undo();
        QVERIFY(undone(u"Redo Rename of 2 Items"_s));
        QCOMPARE(size(u"a"_s), 3);
        ops.redo();
        QCOMPARE(size(u"a"_s), 77);
        ops.undo();
        QCOMPARE(size(u"a"_s), 3);

        // Cmd+Z pressed three times at once: one after the other, not on top of each other
        for (const QString &n : {u"b"_s, u"c"_s, u"d"_s}) {
            const QString from = n == u"b" ? u"a"_s : n == u"c" ? u"b"_s : u"c"_s;
            ops.rename(url(from), n);
            QVERIFY(waitFor([&] { return size(n) == 3 && ops.busy() == 0 && ops.undoText() == u"Undo Rename"; }, 15000));
        }
        ops.undo(); ops.undo(); ops.undo();
        QVERIFY(waitFor([&] { return size(u"a"_s) == 3 && ops.busy() == 0; }, 15000));
        ops.redo(); ops.redo(); ops.redo();
        QVERIFY(waitFor([&] { return size(u"d"_s) == 3 && ops.busy() == 0; }, 15000));
        // what to redo is gone by itself: nothing happens, nothing hangs
        ops.undo();
        QVERIFY(waitFor([&] { return size(u"c"_s) == 3 && ops.busy() == 0 && !ops.redoText().isEmpty(); }, 15000));
        QFile::remove(path(u"c"_s));
        ops.redo();
        QVERIFY(waitFor([&] { return ops.busy() == 0 && ops.redoText().isEmpty(); }, 15000));
    }
    void menuExport()
    {
        QCOMPARE(MenuExport::chord(QStringLiteral("\u21E7\u2318N")), (QStringList{QStringLiteral("Control"), QStringLiteral("Shift"), QStringLiteral("N")}));
        QCOMPARE(MenuExport::chord(QStringLiteral("\u2318\u232B")), (QStringList{QStringLiteral("Control"), QStringLiteral("BackSpace")}));
        QCOMPARE(MenuExport::chord(QStringLiteral("\u2325\u2318[")), (QStringList{QStringLiteral("Control"), QStringLiteral("Alt"), QStringLiteral("[")}));
        QVERIFY(MenuExport::chord(QString()).isEmpty());
        MenuExport menu;
        const auto item = [](const QString &text, const QString &command, bool enabled = true) {
            return QVariantMap{{QStringLiteral("text"), text}, {QStringLiteral("command"), command}, {QStringLiteral("enabled"), enabled},
                               {QStringLiteral("shortcut"), QStringLiteral("\u2318D")}};
        };
        const auto tree = [&](bool dupEnabled) {
            return QVariantList{QVariantMap{{QStringLiteral("text"), QStringLiteral("File")},
                                            {QStringLiteral("children"), QVariantList{item(QStringLiteral("New_Folder"), QStringLiteral("newFolder")),
                                                                                      QVariantMap{{QStringLiteral("separator"), true}},
                                                                                      item(QStringLiteral("Duplicate"), QStringLiteral("duplicate"), dupEnabled)}}}};
        };
        menu.setMenu(tree(false));
        const FinderMenuNode root = menu.layout(0, -1);
        QCOMPARE(root.children.size(), 1);
        const FinderMenuNode file = root.children.first();
        QCOMPARE(file.properties.value(QStringLiteral("children-display")).toString(), QStringLiteral("submenu"));
        QCOMPARE(file.children.size(), 3);
        QCOMPARE(file.children.at(0).properties.value(QStringLiteral("label")).toString(), QStringLiteral("New__Folder"));
        QCOMPARE(file.children.at(1).properties.value(QStringLiteral("type")).toString(), QStringLiteral("separator"));
        QVERIFY(!file.children.at(2).properties.value(QStringLiteral("enabled")).toBool());
        const int dupId = menu.idFor(QStringLiteral("duplicate"));
        QCOMPARE(file.children.at(2).id, dupId);
        QCOMPARE(menu.layout(file.id, 0).children.size(), 0);   // depth 0: the node only
        // a rebuild (AboutToShow) keeps ids and updates states
        menu.setMenu(tree(true));
        QCOMPARE(menu.idFor(QStringLiteral("duplicate")), dupId);
        QVERIFY(menu.layout(dupId, 0).properties.value(QStringLiteral("enabled")).toBool());
        QSignalSpy shown(&menu, &MenuExport::aboutToShowRequested);
        menu.aboutToShow(file.id);
        QCOMPARE(shown.count(), 1);
        QSignalSpy fired(&menu, &MenuExport::triggered);
        menu.event(dupId, QStringLiteral("clicked"));
        menu.event(dupId, QStringLiteral("hovered"));
        QVERIFY(fired.wait(1000));
        QCOMPARE(fired.count(), 1);
        QCOMPARE(fired.first().first().toString(), QStringLiteral("duplicate"));
        // the real D-Bus interface, as the shell's AppMenu reads it
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            QSKIP("no session bus");
        QDBusMessage call = QDBusMessage::createMethodCall(bus.baseService(), menu.objectPath(), QStringLiteral("com.canonical.dbusmenu"), QStringLiteral("GetLayout"));
        call << 0 << -1 << QStringList();
        QDBusPendingCall pending = bus.asyncCall(call, 3000);
        QVERIFY(waitFor([&] { return pending.isFinished(); }, 4000));
        const QDBusMessage reply = pending.reply();
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        FinderMenuNode remote;
        reply.arguments().at(1).value<QDBusArgument>() >> remote;
        QCOMPARE(remote.children.size(), 1);
        QCOMPARE(remote.children.first().children.at(2).id, dupId);
    }
};

QTEST_MAIN(TestFinder)
#include "tst_finder.moc"
