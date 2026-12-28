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
#include <KIO/JobUiDelegateExtension>
#include <KIO/JobUiDelegateFactory>
#include <KJobUiDelegate>
#include <KRecentDocument>
#include <QProcess>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QStorageInfo>
#include <csignal>
#include <sys/file.h>
#include <unistd.h>

#include "fileops.h"
#include "finderconfig.h"
#include "finderutil.h"
#include "foldermodel.h"
#include "jobui.h"
#include "menuexport.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QRandomGenerator>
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
    using Tree = QMap<QString, QByteArray>;   // path -> "d", "f" + contents or "l" + where it leads
    static Tree tree(const QString &root)
    {
        Tree t;
        const std::function<void(const QString &)> walk = [&](const QString &dir) {
            for (const QFileInfo &fi : QDir(root + dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
                const QString path = dir + u'/' + fi.fileName();
                if (fi.isSymLink()) {
                    t.insert(path, "l" + QFile::encodeName(fi.readSymLink()));
                } else if (fi.isDir()) {
                    t.insert(path, "d");
                    walk(path);
                } else {
                    QFile f(fi.filePath());
                    t.insert(path, f.open(QIODevice::ReadOnly) ? "f" + f.readAll() : QByteArray("?"));
                }
            }
        };
        walk({});
        return t;
    }
    static QString difference(const Tree &want, const Tree &got)
    {
        QStringList out;
        for (auto it = want.begin(); it != want.end(); ++it)
            if (!got.contains(it.key())) out << u"- "_s + it.key() + u' ' + QString::fromUtf8(it.value());
            else if (got.value(it.key()) != it.value()) out << u"! "_s + it.key() + u' ' + QString::fromUtf8(it.value()) + u" is "_s + QString::fromUtf8(got.value(it.key()));
        for (auto it = got.begin(); it != got.end(); ++it)
            if (!want.contains(it.key())) out << u"+ "_s + it.key() + u' ' + QString::fromUtf8(it.value());
        return out.join(u'\n');
    }
    static QString trashDir() { return qEnvironmentVariable("XDG_DATA_HOME") + u"/Trash"_s; }
    static void unlock(const QString &root)   // every folder can be written to again, or nobody can clear the test's files away
    {
        for (const QFileInfo &fi : QDir(root).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoSymLinks | QDir::NoDotAndDotDot)) {
            QFile::setPermissions(fi.filePath(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            unlock(fi.filePath());
        }
    }
    // The two folders stay: the running trash worker needs them. Nothing may stay behind in them without its .trashinfo (a folder
    // that can't be written to): KIO overwrites what it doesn't know there.
    static void clearTrash()
    {
        unlock(trashDir() + u"/files"_s);
        for (const QString &d : QStringList{trashDir() + u"/files"_s, trashDir() + u"/info"_s})
            for (const QFileInfo &fi : QDir(d).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
                fi.isDir() && !fi.isSymLink() ? QDir(fi.filePath()).removeRecursively() : QFile::remove(fi.filePath());
    }
    static bool settled(const FileOps &ops)   // also between two waiting steps
    {
        int quiet = 0;
        return waitFor([&] { quiet = ops.busy() == 0 ? quiet + 1 : 0; return quiet > 1; }, 30000);
    }
    static void seeds(int rounds)
    {
        QTest::addColumn<int>("seed");
        const int first = qEnvironmentVariableIntValue("SHELF_UNDO_SEED"), more = qEnvironmentVariableIntValue("SHELF_UNDO_ROUNDS");
        for (int i = first; i < first + (more ? more : rounds); ++i)
            QTest::addRow("%d", i) << i;
    }
    static void plant(const QString &root, QRandomGenerator &rnd, int &id)
    {
        QStringList dirs{QString()};
        for (int i = 0; i < 14; ++i) {
            const QString in = dirs.at(rnd.bounded(dirs.size())), path = in + u'/' + QChar(u'a' + rnd.bounded(6));
            if (QFileInfo(root + path).exists() || in.count(u'/') > 2) continue;
            if (rnd.bounded(5) < 2) {
                QDir().mkdir(root + path);
                dirs << path;
            } else {
                QFile f(root + path);
                if (f.open(QIODevice::WriteOnly)) f.write("id" + QByteArray::number(++id));
            }
        }
    }
    // does something in the folder, as the menus would; what it was
    static QString command(FileOps &ops, const QString &root, const Tree &t, QRandomGenerator &rnd)
    {
        const QStringList paths = t.keys();
        if (paths.isEmpty()) return u"nothing left"_s;
        const auto url = [&](const QString &p) { return QUrl::fromLocalFile(root + p).toString(); };
        const auto some = [&](int most) {
            QStringList out;
            for (int i = 1 + rnd.bounded(most); i > 0; --i)
                if (const QString p = paths.at(rnd.bounded(paths.size())); !out.contains(p)) out << p;
            return out;
        };
        const auto urls = [&](const QStringList &l) { QStringList u; for (const QString &p : l) u << url(p); return u; };
        QStringList dirs{QString()};
        for (auto it = t.begin(); it != t.end(); ++it) if (it.value() == "d") dirs << it.key();
        const QString into = dirs.at(rnd.bounded(dirs.size()));
        const auto name = [&] { return QString(QChar(u'a' + rnd.bounded(7))); };
        switch (const int what = rnd.bounded(12)) {
        case 0: { const QString p = some(1).constFirst(), n = name(); ops.rename(url(p), n); return u"rename %1 to %2"_s.arg(p, n); }
        case 1: case 2: case 3: {
            const QStringList l = some(6);
            QStringList names;
            for (qsizetype i = 0; i < l.size(); ++i) names << name();
            if (rnd.bounded(3) == 0 && l.size() > 1) {   // they pass their names round
                names.clear();
                for (qsizetype i = 0; i < l.size(); ++i) names << l.at((i + 1) % l.size()).section(u'/', -1);
            }
            const QString why = ops.batchRename(urls(l), names);
            return u"rename %1 to %2 %3"_s.arg(l.join(u' '), names.join(u' '), why);
        }
        case 4: case 5: { const QStringList l = some(3); ops.trash(urls(l)); return u"trash "_s + l.join(u' '); }
        case 6: { const QStringList l = some(2); ops.duplicate(urls(l), {}); return u"duplicate "_s + l.join(u' '); }
        case 7: ops.newFolder(url(into), {}); return u"new folder in "_s + into;
        case 8: { const QStringList l = some(3); ops.newFolderWith(urls(l), url(into)); return u"new folder in %1 with %2"_s.arg(into, l.join(u' ')); }
        case 9: { const QStringList l = some(2); ops.makeAlias(urls(l)); return u"alias "_s + l.join(u' '); }
        default: {
            const QStringList l = some(3);
            ops.drop(urls(l), url(into), what == 10 ? 0 : int(Qt::AltModifier));
            return (what == 10 ? u"move %1 into %2"_s : u"copy %1 into %2"_s).arg(l.join(u' '), into);
        }
        }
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
            c.setClosedSections({QStringLiteral("Tags")});
            c.save();
        }
        FinderConfig c(file);
        QCOMPARE(c.closedSections(), QStringList{QStringLiteral("Tags")});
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
    // Smart Folders: whatever the search, its name and its folder are called, the same search comes out again; damaged ones are
    // searches for nothing in particular, never anything else
    void closedSections()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + u"/finder.json"_s;
        {
            FinderConfig c(file);
            QVERIFY(c.closedSections().isEmpty());
            c.setClosedSections({u"Tags"_s, u"Favorites"_s});
            c.setClosedSections({u"Tags"_s, u"Tags"_s, QString()});
            c.save();
        }
        QCOMPARE(FinderConfig(file).closedSections(), QStringList{u"Tags"_s});
    }

    void smartFolders()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + u"/finder.json"_s;
        const QStringList odd{u"plain"_s, u"R&D = 1+1"_s, u"100%"_s, u"a%41b"_s, u"50% #1?"_s, u"\u00fc\u4e16 \U0001F600"_s, u"q=x&in=file:///etc"_s, u"../..%2Fetc"_s, u"\"quoted\" \\ ;$(touch x)"_s, u"-rf *"_s};
        QStringList urls;
        {
            FinderConfig c(file);
            for (const QString &t : odd) {
                const QUrl folder = QUrl::fromLocalFile(u"/home/u/"_s + QString(t).replace(u'/', u'_'));
                const QString url = c.addSmartFolder(t, t, folder.toString());
                QVERIFY(url.startsWith(u"smart:/"));
                urls << url;
                const QUrl target = FolderModel::smartTarget(QUrl(url));
                QCOMPARE(target.scheme(), u"filenamesearch"_s);
                // as the worker reads it
                QCOMPARE(QUrlQuery(target).queryItemValue(u"search"_s, QUrl::FullyDecoded), t);
                QCOMPARE(QUrl(QUrlQuery(target).queryItemValue(u"url"_s, QUrl::FullyDecoded)).toLocalFile(), folder.toLocalFile());
                const QUrl mac = FolderModel::smartTarget(QUrl(c.addSmartFolder(t, t, {})));
                QCOMPARE(mac.scheme(), u"baloosearch"_s);
                QCOMPARE(QUrlQuery(mac).queryItemValue(u"query"_s, QUrl::FullyDecoded), t);
            }
            QVERIFY(c.addSmartFolder(u" "_s, u"x"_s, {}).isEmpty() && c.addSmartFolder(u"x"_s, u" "_s, {}).isEmpty());
            c.save();
        }
        FinderConfig c(file);
        const QVariantList kept = c.smartFolders();
        QCOMPARE(kept.size(), 2 * odd.size());
        for (qsizetype i = 0; i < odd.size(); ++i) {
            QCOMPARE(kept.at(2 * i).toMap().value(u"url"_s).toString(), urls.at(i));
            QCOMPARE(kept.at(2 * i).toMap().value(u"name"_s).toString(), QString(odd.at(i)).replace(u'/', u':'));
        }
        for (const QString &u : urls) c.removeSmartFolder(u);
        QCOMPARE(c.smartFolders().size(), odd.size());
        for (const char *bad : {"smart:/", "smart:/x", "smart:/x?q=", "smart:/x?in=trash:/&q=a", "smart:/x?in=file:///a&in=b&q=%ff%00", "smart:///x?q=a#b"}) {
            const QString scheme = FolderModel::smartTarget(QUrl(QString::fromLatin1(bad))).scheme();
            QVERIFY2(scheme == u"baloosearch" || scheme == u"filenamesearch", bad);
        }
        // places of icons that can't be
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("{'smartFolders': [1, null, 'file:///', 'smart:/ok?q=a', {'a': 1}], 'places': {'file:///x': {'a': [1e300, -5], 'b': ['1', 2], 'c': 3, 'd': [40, 50]}, 'file:///y': 7}}").replace('\'', '"'));
        }
        FinderConfig damaged(file);
        QCOMPARE(damaged.smartFolders().size(), 1);
        const QVariantMap at = damaged.places(QUrl(u"file:///x"_s));
        QCOMPARE(at.keys(), QStringList({u"a"_s, u"d"_s}));
        QVERIFY(at.value(u"a"_s).toList().at(0).toDouble() <= 100000 && at.value(u"a"_s).toList().at(1).toDouble() >= 0);
        QCOMPARE(at.value(u"d"_s).toList(), (QVariantList{40.0, 50.0}));
    }
    void searchUrls()
    {
        const QUrl docs = QUrl::fromLocalFile(QStringLiteral("/home/u/Documents"));
        const QUrl here = FolderModel::searchUrl(docs, QStringLiteral("rep ort"), false);
        QCOMPARE(here.scheme(), QStringLiteral("filenamesearch"));
        QCOMPARE(QUrlQuery(here).queryItemValue(QStringLiteral("search"), QUrl::FullyDecoded), QStringLiteral("rep ort"));
        QCOMPARE(QUrlQuery(here).queryItemValue(QStringLiteral("url"), QUrl::FullyDecoded), docs.toString());
        const QUrl mac = FolderModel::searchUrl(docs, QStringLiteral("report"), true);
        QCOMPARE(mac.scheme(), QStringLiteral("baloosearch"));
        QCOMPARE(QUrlQuery(mac).queryItemValue(QStringLiteral("query"), QUrl::FullyDecoded), QStringLiteral("report"));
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
    // Column view empties the window's own model while that still lists: nothing may arrive afterwards
    void emptiedWhileListing()
    {
        QTemporaryDir dir, other;
        for (int i = 0; i < 3000; ++i)
            touch(dir.filePath(QStringLiteral("file %1.txt").arg(i)));
        touch(other.filePath(QStringLiteral("one.txt")));
        FolderModel m;
        m.setUrl(QUrl::fromLocalFile(dir.path()));
        m.setUrl(QUrl());
        QTest::qWait(1500);
        QCOMPARE(m.rowCount(), 0);
        QVERIFY(!m.loading());
        // another folder in the middle of a listing: still loading until its own files are there, and only those
        m.setUrl(QUrl::fromLocalFile(dir.path()));
        m.setUrl(QUrl::fromLocalFile(other.path()));
        QVERIFY(m.loading());
        QTRY_VERIFY_WITH_TIMEOUT(!m.loading(), 10000);
        QCOMPARE(m.rowCount(), 1);
    }
    // files that arrive in an open folder land where sorting puts them
    void arriveSorted()
    {
        QTemporaryDir dir;
        for (int i = 0; i < 200; i += 2)
            touch(dir.filePath(QStringLiteral("file %1.txt").arg(i)));
        FolderModel m;
        QSignalSpy done(&m, &FolderModel::completed);
        m.setUrl(QUrl::fromLocalFile(dir.path()));
        QVERIFY(done.wait(10000));
        for (int i = 1; i < 200; i += 2)
            touch(dir.filePath(QStringLiteral("file %1.txt").arg(i)));
        QTRY_COMPARE_WITH_TIMEOUT(m.rowCount(), 200, 15000);
        for (int i = 0; i < 200; ++i)
            QCOMPARE(m.get(i).value(QStringLiteral("name")).toString(), QStringLiteral("file %1.txt").arg(i));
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
    // Return may not be what deletes, nor what waves a warning through (a server whose key has changed)
    void returnNeverDeletes()
    {
        FileOps ops;
        QVariantMap q;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &p) { q = p; });
        FinderAskUser ui(&ops, &ops);
        const auto def = [&] {
            for (const QVariant &b : q.value(QStringLiteral("buttons")).toList())
                if (b.toMap().value(QStringLiteral("default")).toBool())
                    return b.toMap();
            return QVariantMap();
        };
        using U = KIO::AskUserActionInterface;
        for (const auto type : {U::Delete, U::DeleteInsteadOfTrash, U::EmptyTrash}) {
            ui.askUserDelete({QUrl(QStringLiteral("file:///x/a"))}, type, U::ForceConfirmation, nullptr);
            QCOMPARE(def().value(QStringLiteral("id")).toString(), QStringLiteral("cancel"));
        }
        for (const auto type : {U::WarningTwoActions, U::WarningTwoActionsCancel, U::WarningContinueCancel}) {
            q.clear();
            ui.requestUserMessageBox(type, QStringLiteral("The host key has changed"), {}, QStringLiteral("Connect Anyway"), QStringLiteral("Cancel Connection"), {}, {}, {}, {}, nullptr);
            QVERIFY(def().value(QStringLiteral("cancel")).toBool());
        }
        ui.requestUserMessageBox(U::QuestionTwoActions, QStringLiteral("Sure?"), {}, {}, {}, {}, {}, {}, {}, nullptr);
        QCOMPARE(def().value(QStringLiteral("text")).toString(), QStringLiteral("Yes"));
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
    // KIOWidgets, loaded by a plugin, gives every new job KDE's delegate: Finder's own still answers (it crashed on the first conflict)
    void foreignDelegate()
    {
        struct Factory : KIO::JobUiDelegateFactory {
            KJobUiDelegate *createDelegate() const override { ++made; return new KJobUiDelegate; }
            KJobUiDelegate *createDelegate(KJobUiDelegate::Flags, QWidget *) const override { ++made; return new KJobUiDelegate; }
            mutable int made = 0;
        } factory;
        auto *before = KIO::defaultJobUiDelegateFactory();
        KIO::setDefaultJobUiDelegateFactory(&factory);
        const auto restore = qScopeGuard([before] { KIO::setDefaultJobUiDelegateFactory(before); });
        QTemporaryDir src, dst;
        for (const QTemporaryDir *d : {&src, &dst}) {
            QFile f(d->filePath(QStringLiteral("a.txt")));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        FileOps ops;
        int asked = 0;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &p) {
            ++asked;
            QTimer::singleShot(0, &ops, [&ops, p] { ops.answer(p.value(QStringLiteral("id")).toInt(), QStringLiteral("keepBoth")); });
        });
        ops.drop({QUrl::fromLocalFile(src.filePath(QStringLiteral("a.txt"))).toString()}, QUrl::fromLocalFile(dst.path()).toString(), Qt::AltModifier);
        QVERIFY(waitFor([&] { return !ops.busy(); }));
        QVERIFY(factory.made > 0);
        QCOMPARE(asked, 1);
        QVERIFY(QFile::exists(dst.filePath(QStringLiteral("a 2.txt"))));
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
                                         && read("d/dir/kind/inside") == "wasfolder" && !ops.busy(); }, 15000));
            QCOMPARE(read("d/dir/mine"), QByteArray("mine"));
            QCOMPARE(read("d/dir/fresh/y"), QByteArray("-"));
            QCOMPARE(read("d/dir/sub/only-new"), QByteArray("-"));
            QCOMPARE(read("s/dir/both"), QByteArray("new"));
            QCOMPARE(read("s/dir/sub/only-new"), QByteArray("x"));
        }

        // a folder in place of a file, empty or not: the file goes to the Trash, the folder is there, undo swaps them back
        for (const bool move : {false, true}) {
            for (const bool full : {false, true}) {
                clear();
                QDir(p("s")).removeRecursively(); QDir(p("d")).removeRecursively();
                QVERIFY(QDir().mkpath(p("s/x")));
                if (full) write("s/x/in", "in");
                write("d/x", "file");
                answers = {QStringLiteral("replace")}; all = false;
                ops.drop({url("s/x")}, url("d"), move ? 0 : int(Qt::AltModifier));
                QVERIFY(idle());
                QVERIFY(QFileInfo(p("d/x")).isDir());
                QCOMPARE(read("d/x/in"), full ? QByteArray("in") : QByteArray("-"));
                QCOMPARE(QFileInfo(p("s/x")).isDir(), !move);
                QCOMPARE(trashed(), QStringList{QStringLiteral("file")});
                ops.undo();
                QVERIFY(waitFor([&] { return read("d/x") == "file" && QFileInfo(p("s/x")).isDir() && !ops.busy(); }, 15000));
                QCOMPARE(read("s/x/in"), full ? QByteArray("in") : QByteArray("-"));
            }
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
        QVERIFY(waitFor([&] { return ops.undoText() == u"Undo Rename" && !ops.busy(); }));
        ops.undo();
        QVERIFY(waitFor([&] { return QFile::exists(dir.filePath(QStringLiteral("a.txt"))) && !QFile::exists(dir.filePath(QStringLiteral("b.txt"))); }));
        // move to Trash, then undo brings it back
        ops.trash({url(QStringLiteral("a.txt"))});
        QVERIFY(waitFor([&] { return ops.undoText() == u"Undo Move to Trash" && !ops.busy(); }, 15000));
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
    // ---- Undo and Redo against snapshots of the folder
    // Items of one name from different folders, "Replace" each time: KIO asked once and let the second overwrite the first for good
    void sameNameTwice()
    {
        for (const int modifiers : {0, int(Qt::AltModifier)}) {
            clearTrash();
            QTemporaryDir dir;
            const QString root = QFileInfo(dir.path()).canonicalFilePath();
            const auto url = [&](const QString &n) { return QUrl::fromLocalFile(root + u'/' + n).toString(); };
            const auto write = [&](const QString &n, const QByteArray &data) {
                QDir().mkpath(QFileInfo(root + u'/' + n).absolutePath());
                QFile f(root + u'/' + n);
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(data);
            };
            const auto contents = [&] {
                QSet<QByteArray> all;
                for (const QString &d : QStringList{root, trashDir() + u"/files"_s})
                    for (const QByteArray &v : tree(d))
                        if (v.startsWith('f')) all.insert(v);
                return all;
            };
            for (const QString &d : {u"1"_s, u"2"_s, u"3"_s}) {
                write(d + u"/n"_s, "n" + d.toUtf8());
                write(d + u"/n2"_s, "n2" + d.toUtf8());     // its path begins like the other's
                write(d + u"/m/x"_s, "x" + d.toUtf8());     // and folders that are merged
                write(d + u"/m/only"_s + d, "only" + d.toUtf8());
            }
            write(u"into/n"_s, "old"); write(u"into/n2"_s, "old2"); write(u"into/m/x"_s, "oldx");
            const Tree before = tree(root);
            const QSet<QByteArray> had = contents();
            FileOps ops;
            int asked = 0;
            connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
                ++asked;
                QTimer::singleShot(0, &ops, [&ops, q] { ops.answer(q.value(u"id"_s).toInt(), u"replace"_s, true); });
            });
            QStringList all;
            for (const QString &n : {u"n"_s, u"n2"_s, u"m"_s})
                for (const QString &d : {u"1"_s, u"2"_s, u"3"_s}) all << url(d + u'/' + n);
            const auto whole = [&](const char *when) {
                QSet<QByteArray> lost = had;
                lost.subtract(contents());
                if (!lost.isEmpty()) qWarning("%s: lost %s", when, QByteArrayList(lost.begin(), lost.end()).join(' ').constData());
                return lost.isEmpty();
            };
            ops.drop(all, url(u"into"_s), modifiers);
            QVERIFY(settled(ops));
            QVERIFY(whole("drop"));
            QCOMPARE(asked, 1);   // Apply to All
            QCOMPARE(tree(root + u"/into"_s).value(u"/n"_s), QByteArray("fn3"));
            ops.undo();
            QVERIFY(settled(ops));
            QVERIFY(whole("undo"));
            QVERIFY2(tree(root) == before, qPrintable(difference(before, tree(root))));
            if (modifiers) {
                ops.copy(all);
                ops.paste(url(u"into"_s), {}, true);   // Move Item Here
            } else {
                ops.newFolderWith(all, QUrl::fromLocalFile(root).toString());
            }
            QVERIFY(settled(ops));
            QVERIFY(whole("second"));
            ops.undo();
            QVERIFY(settled(ops));
            QVERIFY2(tree(root) == before, qPrintable(difference(before, tree(root))));
        }
    }

    void undoRedoCorners()
    {
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(root + u'/' + n).toString(); };
        const auto write = [&](const QString &n, const QByteArray &data) {
            QDir().mkpath(QFileInfo(root + u'/' + n).absolutePath());
            QFile f(root + u'/' + n);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        const auto read = [&](const QString &n) { QFile f(root + u'/' + n); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("-"); };
        FileOps ops;
        QString choice = u"stop"_s;
        int asked = 0, open = 0;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            ++asked;
            ++open;
            QTimer::singleShot(50, &ops, [&ops, &choice, &open, q] { --open; ops.answer(q.value(u"id"_s).toInt(), choice); });
        });
        const auto step = [&](bool undo) { undo ? ops.undo() : ops.redo(); return settled(ops) && QTest::qWaitFor([&] { return open == 0; }); };

        // two folders swap names and something in one of them gets another name: undo finds the right "b"
        write(u"x/a"_s, "xa"); write(u"x/c"_s, "xc"); write(u"y/b"_s, "yb");
        const Tree swap = tree(root);
        QCOMPARE(ops.batchRename({url(u"x"_s), url(u"y"_s), url(u"x/a"_s)}, {u"y"_s, u"x"_s, u"b"_s}), QString());
        QCOMPARE(read(u"y/b"_s), QByteArray("xa"));
        QCOMPARE(read(u"x/b"_s), QByteArray("yb"));
        const Tree swapped = tree(root);
        for (int i = 0; i < 2; ++i) {
            QVERIFY(step(true));
            QVERIFY2(tree(root) == swap, qPrintable(difference(swap, tree(root))));
            QVERIFY(step(false));
            QVERIFY2(tree(root) == swapped, qPrintable(difference(swapped, tree(root))));
        }
        // one of them is gone: the others get their names back all the same
        QFile::remove(root + u"/y/b"_s);
        QVERIFY(step(true));
        QCOMPARE(read(u"x/c"_s), QByteArray("xc"));
        QCOMPARE(read(u"y/b"_s), QByteArray("yb"));
        // the name is taken: it can be tried again
        QCOMPARE(ops.batchRename({url(u"x/c"_s), url(u"y/b"_s)}, {u"c2"_s, u"b2"_s}), QString());
        write(u"y/b"_s, "other");
        QVERIFY(step(true));
        QCOMPARE(read(u"x/c2"_s), QByteArray("xc"));
        QCOMPARE(ops.undoText(), u"Undo Rename of 2 Items"_s);
        QFile::remove(root + u"/y/b"_s);
        QVERIFY(step(true));
        QCOMPARE(read(u"x/c"_s) + read(u"y/b"_s), QByteArray("xcyb"));

        // Cmd+Z once too often, then Shift+Cmd+Z: nothing is left waiting for the next Cmd+Z
        FileOps keys;
        write(u"k"_s, "k");
        keys.rename(url(u"k"_s), u"k2"_s);
        QVERIFY(settled(keys));
        keys.undo(); keys.undo(); keys.redo();
        QVERIFY(settled(keys));
        QTest::qWait(100);
        QCOMPARE(read(u"k2"_s), QByteArray("k"));
        // a question that comes back for every key pressed meanwhile would be asked five times
        connect(&keys, &FileOps::askUser, this, [&](const QVariantMap &q) {
            ++asked;
            QTimer::singleShot(50, &keys, [&keys, q] { keys.answer(q.value(u"id"_s).toInt(), u"stop"_s); });
        });
        write(u"k"_s, "other");
        asked = 0;
        for (int i = 0; i < 5; ++i) keys.undo();
        QVERIFY(settled(keys));
        QCOMPARE(asked, 1);
        QCOMPARE(read(u"k"_s) + read(u"k2"_s), QByteArray("otherk"));

        // Undo of a rename replaces what has the name now; Redo brings that back
        ops.rename(url(u"k2"_s), u"k3"_s);
        QVERIFY(settled(ops));
        write(u"k2"_s, "newer");
        choice = u"replace"_s;
        QVERIFY(step(true));
        QCOMPARE(read(u"k2"_s), QByteArray("k"));
        QVERIFY(step(false));
        QCOMPARE(read(u"k3"_s) + read(u"k2"_s), QByteArray("knewer"));

        // the Trash was emptied, and another "same" from elsewhere is in it now: neither Undo nor Redo takes that one
        write(u"one/same"_s, "mine"); write(u"two/same"_s, "foreign");
        ops.trash({url(u"one/same"_s)});
        QVERIFY(settled(ops));
        clearTrash();
        QVERIFY(QFile::moveToTrash(root + u"/two/same"_s));
        QVERIFY(step(true));
        QCOMPARE(read(u"one/same"_s), QByteArray("-"));
        QVERIFY(!tree(trashDir() + u"/files"_s).isEmpty());
        // the folder it was in is gone: it is made again
        write(u"gone/deep/f"_s, "f");
        ops.trash({url(u"gone/deep/f"_s)});
        QVERIFY(settled(ops));
        QVERIFY(QDir(root + u"/gone"_s).removeRecursively());
        QVERIFY(step(true));
        QCOMPARE(read(u"gone/deep/f"_s), QByteArray("f"));
        // a folder and what was in it, into the Trash one after the other
        const Tree nested = tree(root);
        ops.trash({url(u"gone/deep/f"_s), url(u"gone/deep"_s), url(u"gone"_s)});
        QVERIFY(settled(ops));
        QVERIFY(step(true));
        QVERIFY2(tree(root) == nested, qPrintable(difference(nested, tree(root))));
        // two of one name into one folder, the second in place of the first
        write(u"p/n"_s, "pn"); write(u"q/n"_s, "qn"); QDir().mkpath(root + u"/into"_s);
        const Tree apart = tree(root);
        for (const int modifiers : {0, int(Qt::AltModifier)}) {
            ops.drop({url(u"p/n"_s), url(u"q/n"_s)}, url(u"into"_s), modifiers);
            QVERIFY(settled(ops));
            QCOMPARE(read(u"into/n"_s), QByteArray("qn"));
            QVERIFY(step(true));
            QVERIFY2(tree(root) == apart, qPrintable(difference(apart, tree(root))));
        }
    }

    // An Undo that can't be done says why, once, and can be left as it is: what was done before it can be undone then.
    // Whatever is answered, no file is lost.
    // a morning's work and all of it back: copied, a folder made, moved into it, thrown away; four times Undo, four times Redo
    void undoAcrossFolders()
    {
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(root + u'/' + n).toString(); };
        QVERIFY(QDir(root).mkpath(u"from"_s) && QDir(root).mkpath(u"docs"_s));
        touch(root + u"/from/plan.txt"_s, 40);
        FileOps ops;
        QStringList said;
        connect(&ops, &FileOps::failed, this, [&](const QString &m) { said << m; });
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) { said << q.value(u"kind"_s).toString(); });
        QList<Tree> states{tree(root)};
        const auto did = [&] { QVERIFY(settled(ops)); QTest::qWait(60); states << tree(root); QVERIFY(states.at(states.size() - 2) != states.constLast()); };
        ops.copy({url(u"from/plan.txt"_s)});
        ops.paste(url(u"docs"_s), {});
        did();
        ops.newFolder(url(u"docs"_s), {u"plan.txt"_s});
        did();
        ops.copy({url(u"docs/plan.txt"_s)});
        ops.paste(url(u"docs/untitled folder"_s), {}, true);
        did();
        ops.trash({url(u"docs/untitled folder/plan.txt"_s)});
        did();
        for (int i = 3; i >= 0; --i) {
            ops.undo();
            QVERIFY(settled(ops));
            QTest::qWait(60);
            QVERIFY2(tree(root) == states.at(i), qPrintable(QString::number(i) + difference(states.at(i), tree(root)) + said.join(u'|')));
        }
        for (int i = 1; i <= 4; ++i) {
            ops.redo();
            QVERIFY(settled(ops));
            QTest::qWait(60);
            QVERIFY2(tree(root) == states.at(i), qPrintable(QString::number(i) + difference(states.at(i), tree(root)) + said.join(u'|')));
        }
        QVERIFY2(said.isEmpty(), qPrintable(said.join(u'|')));
    }

    // What the user did last is what was started last. Cmd+Z while it is still at work waits for exactly that and never takes
    // back what was done before it, for every kind of job; and it is only pressed again because nothing seems to happen.
    void undoWhileItRuns_data()
    {
        QTest::addColumn<QString>("job");
        for (const char *j : {"trash", "move", "copy", "duplicate", "rename", "newfolder", "folderwith", "compress", "extract", "archive tool", "putback"})
            QTest::newRow(j) << QString::fromLatin1(j);
    }
    void undoWhileItRuns()
    {
        QFETCH(QString, job);
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(root + u'/' + n).toString(); };
        QDir(root).mkpath(u"many"_s); QDir(root).mkpath(u"into"_s);
        for (int i = 0; i < 80; ++i) touch(root + u"/many/f%1"_s.arg(i), i);
        touch(root + u"/first"_s, 5);
        FileOps ops;
        ops.setArchiveTool(u""_s);
        QStringList said;
        connect(&ops, &FileOps::failed, this, [&](const QString &m) { said << m; });
        if (job == u"extract") {
            ops.compress({url(u"many"_s)}, url(QString()));
            QVERIFY(settled(ops));
        } else if (job == u"putback") {
            ops.trash({url(u"many"_s)});
            QVERIFY(settled(ops));
        }
        ops.rename(url(u"first"_s), u"renamed"_s);
        QVERIFY(settled(ops));
        const Tree before = tree(root);
        QCOMPARE(before.value(u"/renamed"_s).size(), 6);
        QStringList all;
        for (int i = 0; i < 80; ++i) all << url(u"many/f%1"_s.arg(i));
        if (job == u"trash") ops.trash(all);
        else if (job == u"move") ops.drop(all, url(u"into"_s), 0);
        else if (job == u"copy") ops.drop(all, url(u"into"_s), Qt::AltModifier);
        else if (job == u"duplicate") ops.duplicate(all, {});
        else if (job == u"rename") ops.rename(url(u"many"_s), u"lots"_s);
        else if (job == u"newfolder") ops.newFolder(url(QString()), {});
        else if (job == u"folderwith") ops.newFolderWith(all, url(QString()));
        else if (job == u"compress") ops.compress({url(u"many"_s)}, url(QString()));
        else if (job == u"extract") ops.extract(url(u"many.zip"_s));
        else if (job == u"putback") ops.putBack({u"trash:/0-many"_s});
        else {
            const QString tool = QCoreApplication::applicationDirPath() + u"/shelf-archive-utility"_s;
            if (!QFile::exists(tool)) QSKIP("without Archive Utility");
            ops.setArchiveTool(tool);
            ops.compress({url(u"many"_s)}, url(QString()));
        }
        QVERIFY(ops.busy());
        const QString label = ops.undoText();
        QVERIFY2(!label.isEmpty() && label != u"Undo Rename" + (job == u"rename" ? u"!"_s : QString()), qPrintable(label));
        for (int i = 0; i < 5; ++i) ops.undo();
        QVERIFY(QFile::exists(root + u"/renamed"_s));
        QVERIFY(settled(ops));
        QTest::qWait(100);
        QVERIFY(settled(ops));
        QVERIFY2(tree(root) == before, qPrintable(difference(before, tree(root)).left(2000) + said.join(u'|')));
        QCOMPARE(ops.undoText(), u"Undo Rename"_s);
        QCOMPARE(ops.redoText(), QString(label).replace(u"Undo"_s, u"Redo"_s));
        ops.redo();
        QVERIFY(settled(ops));
        const Tree again = tree(root);
        QVERIFY(again != before);
        ops.undo();
        QVERIFY(settled(ops));
        QVERIFY2(tree(root) == before, qPrintable(difference(before, tree(root)).left(2000)));
        QVERIFY2(said.isEmpty(), qPrintable(said.join(u'|')));
    }

    // Several at once, one that does nothing, one that is stopped halfway, and commands that have no Undo
    void undoWhileSeveralRun()
    {
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(root + u'/' + n).toString(); };
        const auto quiet = [&](FileOps &ops) { const bool a = settled(ops); QTest::qWait(80); return a && settled(ops); };
        for (const char *d : {"a", "b", "into", "to"}) QDir(root).mkpath(QString::fromLatin1(d));
        for (int i = 0; i < 80; ++i) { touch(root + u"/a/a%1"_s.arg(i), 1); touch(root + u"/b/b%1"_s.arg(i), 2); }
        touch(root + u"/x"_s, 3);
        FileOps ops;
        QList<QVariantMap> asked;      // stays open until the test answers: as slow as a job can be
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) { asked << q; });
        const auto answer = [&](const QString &a) { ops.answer(asked.takeFirst().value(u"id"_s).toInt(), a); };
        QStringList as, bs;
        for (int i = 0; i < 80; ++i) { as << url(u"a/a%1"_s.arg(i)); bs << url(u"b/b%1"_s.arg(i)); }
        const Tree start = tree(root);

        // a long one and a short one started after it, done before it: that one is last. Then the long one's turn
        ops.drop(as, url(u"into"_s), 0);
        ops.rename(url(u"x"_s), u"y"_s);
        QVERIFY(waitFor([&] { return QFile::exists(root + u"/y"_s); }));
        ops.undo();
        QVERIFY(waitFor([&] { return QFile::exists(root + u"/x"_s); }));
        ops.undo();
        QVERIFY(quiet(ops));
        QVERIFY2(tree(root) == start, qPrintable(difference(start, tree(root)).left(1000)));
        QVERIFY(ops.undoText().isEmpty());
        ops.redo(); QVERIFY(quiet(ops));
        ops.redo(); QVERIFY(quiet(ops));
        QVERIFY(QFile::exists(root + u"/y"_s) && QDir(root + u"/into"_s).count() == 82);
        ops.undo(); ops.undo(); QVERIFY(quiet(ops));
        QVERIFY(tree(root) == start);

        // two long ones and something new after the key: the key was about none of them any more
        ops.drop(as, url(u"into"_s), 0);
        ops.drop(bs, url(u"to"_s), Qt::AltModifier);
        ops.undo();
        ops.rename(url(u"x"_s), u"y"_s);
        QVERIFY(quiet(ops));
        QVERIFY(QFile::exists(root + u"/y"_s) && QDir(root + u"/into"_s).count() == 82 && QDir(root + u"/to"_s).count() == 82);
        for (int i = 0; i < 3; ++i) { ops.undo(); QVERIFY(quiet(ops)); }
        QVERIFY(tree(root) == start);

        // an alert is open: Undo waits. Stopped before anything was done: nothing is undone, and what could be redone still can
        ops.rename(url(u"x"_s), u"z"_s); QVERIFY(quiet(ops));
        ops.rename(url(u"z"_s), u"zz"_s); QVERIFY(quiet(ops));
        ops.undo(); QVERIFY(quiet(ops));
        QCOMPARE(ops.redoText(), u"Redo Rename"_s);
        touch(root + u"/into/a0"_s, 9);
        const Tree taken = tree(root);
        ops.drop({url(u"a/a0"_s)}, url(u"into"_s), 0);
        QVERIFY(waitFor([&] { return asked.size() == 1; }));
        QVERIFY(ops.redoText().isEmpty());
        ops.undo(); ops.undo(); ops.redo();
        QTest::qWait(100);
        QVERIFY(tree(root) == taken);
        answer(u"stop"_s);
        QVERIFY(quiet(ops));
        QVERIFY2(tree(root) == taken, qPrintable(difference(taken, tree(root))));
        QCOMPARE(ops.undoText(), u"Undo Rename"_s);
        QCOMPARE(ops.redoText(), u"Redo Rename"_s);
        // stopped after some of it: that much is undone, no more
        ops.drop({url(u"a/a1"_s), url(u"a/a2"_s), url(u"a/a0"_s), url(u"a/a3"_s)}, url(u"into"_s), 0);
        QVERIFY(waitFor([&] { return asked.size() == 1; }));
        ops.undo();
        answer(u"stop"_s);
        QVERIFY(quiet(ops));
        QVERIFY2(tree(root) == taken, qPrintable(difference(taken, tree(root))));
        QCOMPARE(ops.undoText(), u"Undo Rename"_s);
        QFile::remove(root + u"/into/a0"_s);

        // no way back from these, and nothing before them is taken back instead
        ops.deleteNow({url(u"b/b0"_s)});
        QVERIFY(ops.undoText().isEmpty());
        ops.undo();
        QVERIFY(quiet(ops));
        QVERIFY(!QFile::exists(root + u"/b/b0"_s) && QFile::exists(root + u"/z"_s));
        QVERIFY(ops.undoText().isEmpty());
        ops.undo();
        QVERIFY(quiet(ops));
        QVERIFY(QFile::exists(root + u"/z"_s));
        // tags
        ops.setTag({url(u"z"_s)}, u"Red"_s, true);
        ops.setTag({url(u"z"_s)}, u"Blue"_s, true);
        ops.undo();
        QCOMPARE(ops.tags(url(u"z"_s)), QStringList{u"Red"_s});
        ops.redo();
        QCOMPARE(ops.tags(url(u"z"_s)), (QStringList{u"Red"_s, u"Blue"_s}));
    }

    // To another disk, stopped halfway: a folder is on both sides, some files here, some there. Undo has to make one of it again
    void undoHalfAMove()
    {
        clearTrash();
        QTemporaryDir here, there(qEnvironmentVariable("XDG_RUNTIME_DIR") + u"/shelf-finder-XXXXXX"_s);
        if (!there.isValid() || QStorageInfo(here.path()).device() == QStorageInfo(there.path()).device() || geteuid() == 0)
            QSKIP("no second file system");
        QVERIFY(QDir(here.path()).mkpath(u"f/sub"_s) && QDir(here.path()).mkpath(u"f/last"_s));
        for (int i = 0; i < 40; ++i) {
            for (const char *d : {"f", "f/sub", "f/last"}) {
                QFile f(here.filePath(QString::fromLatin1(d) + u"/n%1"_s.arg(i)));
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(d + QByteArray::number(i));
            }
        }
        QFile::setPermissions(here.filePath(u"f/sub/n20"_s), {});   // it can't be read
        const auto rest = [&](bool readable) { QFile::setPermissions(here.filePath(u"f/sub/n20"_s), readable ? QFile::ReadOwner | QFile::WriteOwner : QFile::Permissions()); };
        const Tree a = tree(here.path());
        FileOps ops;
        QStringList asked;
        bool some = false;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            asked << q.value(u"title"_s).toString();
            some = !tree(there.path()).isEmpty();
            ops.undo(); ops.undo();
            QTimer::singleShot(50, &ops, [&ops, q] { ops.answer(q.value(u"id"_s).toInt(), u"stop"_s); });
        });
        const auto url = [&](const QString &p) { return QUrl::fromLocalFile(p).toString(); };
        ops.drop({url(here.filePath(u"f"_s))}, url(there.path()), Qt::MetaModifier);
        QVERIFY(settled(ops));
        QTest::qWait(100);
        QVERIFY(settled(ops));
        QVERIFY(some);
        QVERIFY2(tree(here.path()) == a, qPrintable(difference(a, tree(here.path()))));
        QVERIFY2(tree(there.path()).isEmpty(), qPrintable(difference({}, tree(there.path()))));
        QCOMPARE(asked.size(), 1);
        rest(true);
        ops.redo();     // what had gone over goes over again
        QVERIFY(settled(ops));
        QVERIFY(!tree(there.path()).isEmpty());
        ops.undo();
        QVERIFY(settled(ops));
        rest(false);
        QVERIFY2(tree(here.path()) == a && tree(there.path()).isEmpty(), qPrintable(difference(a, tree(here.path()))));
        rest(true);
        // the originals can't be deleted: they are here and there; the ones there go
        QFile::setPermissions(here.filePath(u"f/last"_s), QFile::ReadOwner | QFile::ExeOwner);
        const Tree b = tree(here.path());
        ops.drop({url(here.filePath(u"f"_s))}, url(there.path()), Qt::MetaModifier);
        QVERIFY(settled(ops));
        QTest::qWait(100);
        QVERIFY(settled(ops));
        const Tree now = tree(here.path());
        QFile::setPermissions(here.filePath(u"f/last"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY2(now == b, qPrintable(difference(b, now)));
    }

    void openFolderGoes()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(u"a/b"_s));
        touch(dir.filePath(u"a/b/x"_s), 5);
        FolderModel m;
        QSignalSpy done(&m, &FolderModel::completed), gone(&m, &FolderModel::folderGone);
        m.setUrl(QUrl::fromLocalFile(dir.filePath(u"a/b"_s)));
        QVERIFY(done.wait());
        QVERIFY(QFile::remove(dir.filePath(u"a/b/x"_s)));
        QVERIFY(waitFor([&] { return m.rowCount() == 0; }));
        QCOMPARE(gone.size(), 0);          // empty isn't gone
        QVERIFY(QDir(dir.path()).rmdir(u"a/b"_s));
        QVERIFY(waitFor([&] { return gone.size() == 1; }));
    }

    void undoThatCantBeDone()
    {
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        const auto url = [&](const QString &n) { return QUrl::fromLocalFile(root + u'/' + n).toString(); };
        const auto write = [&](const QString &n, const QByteArray &data) {
            QDir().mkpath(QFileInfo(root + u'/' + n).absolutePath());
            QFile f(root + u'/' + n);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        const auto read = [&](const QString &n) { QFile f(root + u'/' + n); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("-"); };
        const auto lock = [&](const QString &n, bool on) {
            QFile::setPermissions(root + u'/' + n, on ? QFile::ReadOwner | QFile::ExeOwner : QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        FileOps ops;
        QStringList choices;
        QList<QVariantMap> asked;
        QStringList said;
        connect(&ops, &FileOps::failed, this, [&](const QString &m) { said << m; });
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            asked << q;
            const QString c = choices.isEmpty() ? u"cancel"_s : choices.takeFirst();
            if (c == u"wait") return;
            QTimer::singleShot(20, &ops, [&ops, &lock, c, q] {
                if (c == u"retry") lock(u"from"_s, false);   // the user has seen to it meanwhile
                ops.answer(q.value(u"id"_s).toInt(), c);
            });
        });
        const auto undo = [&] { ops.undo(); const bool done = settled(ops); QTest::qWait(80); return done && settled(ops); };
        write(u"from/a"_s, "a"); write(u"from/b"_s, "b"); write(u"to/z"_s, "z"); write(u"first"_s, "1");
        ops.rename(url(u"first"_s), u"second"_s);
        QVERIFY(settled(ops));
        ops.drop({url(u"from/a"_s), url(u"from/b"_s)}, url(u"to"_s), Qt::MetaModifier);
        QVERIFY(settled(ops));
        QCOMPARE(read(u"to/a"_s) + read(u"to/b"_s), QByteArray("ab"));
        lock(u"from"_s, true);
        const Tree moved = tree(root);

        // Cancel: it stays the next thing to undo
        QVERIFY(undo());
        QCOMPARE(asked.size(), 1);   // one alert for both items, and no second one from the job
        QVERIFY2(said.isEmpty(), qPrintable(said.join(u'|')));
        QCOMPARE(asked.first().value(u"kind"_s).toString(), u"undo"_s);
        const QString info = asked.first().value(u"info"_s).toString();
        QVERIFY2(!info.startsWith(u"2 items"), qPrintable(info));   // it begins with the reason
        QVERIFY2(info.contains(u"2 items are still where they were"), qPrintable(info));
        QCOMPARE(ops.undoText(), u"Undo Move"_s);
        QVERIFY(tree(root) == moved);
        // while its alert is open Cmd+Z does nothing
        asked.clear();
        choices = {u"wait"_s};
        ops.undo(); QTRY_COMPARE(asked.size(), 1); ops.undo();
        QVERIFY(settled(ops)); QTest::qWait(100);
        QCOMPARE(asked.size(), 1);
        ops.answer(asked.first().value(u"id"_s).toInt(), u"cancel"_s);
        QVERIFY(tree(root) == moved);
        // Leave As Is: nothing moves, and the rename before it can be undone
        choices = {u"leave"_s};
        QVERIFY(undo());
        QVERIFY(tree(root) == moved);
        QCOMPARE(ops.undoText(), u"Undo Rename"_s);
        QVERIFY(undo());
        QCOMPARE(read(u"first"_s), QByteArray("1"));
        QCOMPARE(read(u"to/a"_s) + read(u"to/b"_s), QByteArray("ab"));

        // Try Again, after the reason is gone
        lock(u"from"_s, false);
        ops.drop({url(u"to/z"_s)}, url(u"from"_s), Qt::MetaModifier);
        QVERIFY(settled(ops));
        ops.undo();
        QVERIFY(settled(ops));
        ops.redo();
        QVERIFY(settled(ops));
        ops.undo();
        QVERIFY(settled(ops));
        write(u"from/c"_s, "c");
        ops.drop({url(u"from/c"_s)}, url(u"to"_s), Qt::MetaModifier);
        QVERIFY(settled(ops));
        lock(u"from"_s, true);
        choices = {u"retry"_s};
        QVERIFY(undo());
        QCOMPARE(read(u"from/c"_s), QByteArray("c"));
        QVERIFY(ops.undoText() != u"Undo Move"_s);

        // names back that are taken: all or none, and it doesn't block either
        write(u"n/1"_s, "1"); write(u"n/2"_s, "2");
        ops.trash({url(u"to/z"_s)});
        QVERIFY(settled(ops));
        QCOMPARE(ops.batchRename({url(u"n/1"_s), url(u"n/2"_s)}, {u"1x"_s, u"2x"_s}), QString());
        write(u"n/2"_s, "other");
        choices = {u"leave"_s};
        asked.clear(); said.clear();
        QVERIFY(undo());
        QCOMPARE(asked.size(), 1);
        QVERIFY(said.isEmpty());
        QCOMPARE(read(u"n/1x"_s) + read(u"n/2x"_s) + read(u"n/2"_s), QByteArray("12other"));
        QCOMPARE(ops.undoText(), u"Undo Move to Trash"_s);
        QVERIFY(undo());
        QCOMPARE(read(u"to/z"_s), QByteArray("z"));

        // copies that can't be taken away, and a Redo that can't be done
        write(u"c/one"_s, "one"); QDir().mkpath(root + u"/copies"_s);
        ops.drop({url(u"c/one"_s)}, url(u"copies"_s), Qt::AltModifier);
        QVERIFY(settled(ops));
        QCOMPARE(read(u"copies/one"_s), QByteArray("one"));
        lock(u"copies"_s, true);
        choices = {u"leave"_s};
        asked.clear();
        QVERIFY(undo());
        QCOMPARE(asked.size(), 1);
        QVERIFY(ops.undoText() != u"Undo Copy"_s);
        QCOMPARE(read(u"copies/one"_s), QByteArray("one"));
        lock(u"copies"_s, false);
        ops.rename(url(u"c/one"_s), u"uno"_s);
        QVERIFY(settled(ops));
        QVERIFY(undo());
        lock(u"c"_s, true);
        choices = {u"leave"_s};
        asked.clear();
        ops.redo();
        QVERIFY(settled(ops));
        QTRY_VERIFY(ops.redoText().isEmpty());
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().value(u"kind"_s).toString(), u"redo"_s);
        QCOMPARE(read(u"c/one"_s), QByteArray("one"));
        lock(u"c"_s, false);

        // Stop in the conflict alert: the user knows why, and is asked the second time
        ops.rename(url(u"c/one"_s), u"uno"_s);
        QVERIFY(settled(ops));
        write(u"c/one"_s, "new");
        choices = {u"stop"_s, u"stop"_s, u"leave"_s};
        asked.clear();
        QVERIFY(undo());
        QCOMPARE(asked.size(), 1);
        QVERIFY(undo());
        QCOMPARE(asked.size(), 3);
        QCOMPARE(asked.last().value(u"kind"_s).toString(), u"undo"_s);
        QCOMPARE(read(u"c/one"_s) + read(u"c/uno"_s), QByteArray("newone"));
        QVERIFY(ops.undoText() != u"Undo Rename"_s);
    }

    // Another disk (the runtime folder is a tmpfs): what is moved is copied and deleted
    void undoRedoAcrossDisks()
    {
        QTemporaryDir here, there(qEnvironmentVariable("XDG_RUNTIME_DIR") + u"/shelf-finder-XXXXXX"_s);
        if (!there.isValid() || QStorageInfo(here.path()).device() == QStorageInfo(there.path()).device())
            QSKIP("no second file system");
        QVERIFY(QDir(here.path()).mkpath(u"f/sub"_s));
        touch(here.filePath(u"f/sub/a"_s), 100000); touch(here.filePath(u"g"_s), 7);
        QVERIFY(QFile::link(u"sub/a"_s, here.filePath(u"f/link"_s)));
        const Tree a = tree(here.path()), b = tree(there.path());
        FileOps ops;
        ops.drop({QUrl::fromLocalFile(here.filePath(u"f"_s)).toString(), QUrl::fromLocalFile(here.filePath(u"g"_s)).toString()}, QUrl::fromLocalFile(there.path()).toString(), Qt::MetaModifier);
        QVERIFY(settled(ops));
        const Tree moved = tree(there.path());
        QCOMPARE(moved.size(), a.size());
        for (int i = 0; i < 2; ++i) {
            ops.undo();
            QVERIFY(settled(ops));
            QVERIFY(tree(here.path()) == a && tree(there.path()) == b);
            ops.redo();
            QVERIFY(settled(ops));
            QVERIFY(tree(here.path()).isEmpty() && tree(there.path()) == moved);
        }
        // no way back in: nothing is lost, and it can be tried again
        QFile::setPermissions(here.path(), QFile::ReadOwner | QFile::ExeOwner);
        ops.undo();
        const bool ended = settled(ops);
        QFile::setPermissions(here.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(ended && tree(there.path()) == moved && !ops.undoText().isEmpty());
        ops.undo();
        QVERIFY(settled(ops));
        QVERIFY(tree(here.path()) == a && tree(there.path()) == b);
    }

    // Random commands, then a random walk of Undo and Redo: every step has to give exactly the folder that was there.
    // SHELF_UNDO_SEED and SHELF_UNDO_ROUNDS for longer runs.
    void undoRedoRandom_data() { seeds(8); }
    void undoRedoRandom()
    {
        QFETCH(int, seed);
        QRandomGenerator rnd(seed);
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        int id = 0;
        plant(root, rnd, id);
        FileOps ops;
        QString choice = u"replace"_s;
        QStringList questions, failures, log;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            questions << q.value(u"title"_s).toString() + u' ' + q.value(u"info"_s).toString();
            QTimer::singleShot(0, &ops, [&ops, &choice, q] { ops.answer(q.value(u"id"_s).toInt(), choice); });
        });
        connect(&ops, &FileOps::failed, this, [&](const QString &m) { failures << m; });
        QList<Tree> states{tree(root)};
        for (int n = 0; n < 7; ++n) {
            const Tree before = states.constLast();
            const int depth = ops.undoDepth();
            choice = QStringList{u"replace"_s, u"keepBoth"_s, u"stop"_s}.at(rnd.bounded(3));
            log << command(ops, root, before, rnd) + u" ("_s + choice + u')';
            QVERIFY2(settled(ops), qPrintable(log.join(u'\n')));
            const Tree now = tree(root);
            if (ops.undoDepth() == depth && now.size() < before.size() && !difference(before, now).contains(u'!') && now.values().count("d") + before.size() - now.size() == before.values().count("d"))
                return;   // an empty folder merged into another one: there is nothing to bring back but the empty folder
            if (ops.undoDepth() == depth)
                QVERIFY2(now == before, qPrintable(log.join(u'\n') + u"\nchanged without an Undo:\n"_s + difference(before, now)));
            else
                states << now;
        }
        choice = u"replace"_s;   // Redo of a command that replaced something asks again
        int at = int(states.size()) - 1;
        for (int n = 0; n < 30 && states.size() > 1; ++n) {
            const bool undo = at == states.size() - 1 || (at > 0 && rnd.bounded(100) < (n < 15 ? 65 : 45));
            questions.clear(); failures.clear();
            undo ? ops.undo() : ops.redo();
            at += undo ? -1 : 1;
            log << (undo ? u"UNDO to %1"_s : u"REDO to %1"_s).arg(at);
            QVERIFY2(settled(ops), qPrintable(log.join(u'\n')));
            const Tree now = tree(root);
            const QString what = log.join(u'\n') + u'\n' + difference(states.at(at), now) + u"\nasked: "_s + questions.join(u" | "_s) + u"\nfailed: "_s + failures.join(u" | "_s);
            QVERIFY2(now == states.at(at), qPrintable(what));
            QVERIFY2(!undo || questions.isEmpty(), qPrintable(what));
            QCOMPARE(ops.undoText().isEmpty(), at == 0);
            QCOMPARE(ops.redoText().isEmpty(), at == states.size() - 1);
        }
    }

    // The same while others work in the folder too: files appear, change and go, the Trash is emptied, a folder can't be written
    // to, the keys are pressed faster than the disk answers. Nothing that was there before a step may be gone after it.
    void undoRedoDisturbed_data() { seeds(8); }
    void undoRedoDisturbed()
    {
        QFETCH(int, seed);
        QRandomGenerator rnd(seed + 7000);
        clearTrash();
        QTemporaryDir dir;
        const QString root = QFileInfo(dir.path()).canonicalFilePath();
        int id = 0;
        plant(root, rnd, id);
        FileOps ops;
        QStringList log;
        connect(&ops, &FileOps::askUser, this, [&](const QVariantMap &q) {
            QStringList ids;
            for (const QVariant &b : q.value(u"buttons"_s).toList()) ids << b.toMap().value(u"id"_s).toString();
            const QString a = ids.at(rnd.bounded(ids.size()));
            log << u"  asked: "_s + q.value(u"title"_s).toString() + u" -> "_s + a;
            QTimer::singleShot(rnd.bounded(3), &ops, [&ops, q, a] { ops.answer(q.value(u"id"_s).toInt(), a == u"retry" ? u"stop"_s : a); });
        });
        connect(&ops, &FileOps::failed, this, [&](const QString &m) { log << u"  failed: "_s + m; });
        const auto contents = [&] {
            QSet<QByteArray> all;
            for (const QString &d : QStringList{root, trashDir() + u"/files"_s})
                for (const QByteArray &v : tree(d))
                    if (v.startsWith('f')) all.insert(v);
            return all;
        };
        for (int n = 0; n < 40; ++n) {
            const Tree now = tree(root);
            const QStringList paths = now.keys();
            const QString some = paths.isEmpty() ? QString() : paths.at(rnd.bounded(paths.size()));
            const auto write = [&](const QString &path) {
                QFile f(root + path);
                if (!QFileInfo(root + path).isSymLink() && f.open(QIODevice::WriteOnly)) f.write("other" + QByteArray::number(++id));
                log << u"* writes "_s + path;
            };
            QString locked;
            switch (rnd.bounded(9)) {   // somebody else
            case 0: if (now.value(some).startsWith('f')) write(some); break;
            case 1: write(u'/' + QString(QChar(u'a' + rnd.bounded(6)))); break;
            case 2: if (now.value(some) == "d") write(some + u'/' + QChar(u'a' + rnd.bounded(6))); break;
            case 3: if (now.value(some) != "d") { QFile::remove(root + some); log << u"* removes "_s + some; } break;
            case 4: if (rnd.bounded(3) == 0) { clearTrash(); log << u"* empties the Trash"_s; } break;
            case 5: if (now.value(some) == "d") { locked = root + some; QFile::setPermissions(locked, QFile::ReadOwner | QFile::ExeOwner); log << u"* locks "_s + some; } break;
            case 6: if (!some.isEmpty()) { ::rename(qPrintable(root + some), qPrintable(root + some + u'~')); log << u"* renames "_s + some; } break;
            default: break;
            }
            const QSet<QByteArray> had = contents();
            const int what = rnd.bounded(10);
            if (what < 3) {
                log << command(ops, root, tree(root), rnd);
            } else {
                for (int k = rnd.bounded(4); k >= 0; --k) {
                    const bool undo = rnd.bounded(100) < 60;
                    log << (undo ? u"UNDO "_s + ops.undoText() : u"REDO "_s + ops.redoText());
                    undo ? ops.undo() : ops.redo();
                }
            }
            const bool ended = settled(ops);
            if (!locked.isEmpty()) {   // wherever it is by now
                unlock(root);
                unlock(trashDir() + u"/files"_s);
            }
            QVERIFY2(ended, qPrintable(log.join(u'\n')));
            QSet<QByteArray> lost = had;
            lost.subtract(contents());
            QVERIFY2(lost.isEmpty(), qPrintable(log.join(u'\n') + u"\nLOST "_s + QString::fromUtf8(QByteArrayList(lost.begin(), lost.end()).join(' '))));
        }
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
