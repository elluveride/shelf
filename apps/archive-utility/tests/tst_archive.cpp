// Archives that are fine, broken, locked and hostile. After every failure the folder must be as it was.
#include "expander.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <archive.h>
#include <archive_entry.h>

#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using Archive::Result;

static const Archive::Report kGo = [](const Archive::Progress &) { return true; };

class ArchiveTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_root{QDir::currentPath() + u"/archive-XXXXXX"_s};
    int m_n = 0;
    QString m_dir;

    struct Item { QByteArray name = {}, data = {}, link = {}; mode_t mode = S_IFREG | 0644; bool hard = false; };
    QString path(const QString &name) const { return m_dir + u'/' + name; }
    static QByteArray get(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<none>"); }
    static void put(const QString &p, const QByteArray &d) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); if (f.open(QIODevice::WriteOnly)) f.write(d); }
    QStringList here() const { return QDir(m_dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name); }
    QString make(const QString &name, const QList<Item> &items, const char *password = nullptr)
    {
        archive *a = archive_write_new();
        if (name.endsWith(u".zip")) archive_write_set_format_zip(a);
        else if (name.endsWith(u".7z")) archive_write_set_format_7zip(a);
        else archive_write_set_format_pax_restricted(a);
        if (name.endsWith(u"gz")) archive_write_add_filter_gzip(a);
        if (password) {
            archive_write_set_options(a, "zip:encryption=aes256");
            archive_write_set_passphrase(a, password);
        }
        archive_write_open_filename(a, QFile::encodeName(path(name)).constData());
        for (const Item &i : items) {
            archive_entry *e = archive_entry_new();
            archive_entry_set_pathname(e, i.name.constData());
            archive_entry_set_mode(e, i.mode);
            archive_entry_set_mtime(e, 1000000000, 0);
            if (i.hard) archive_entry_set_hardlink(e, i.link.constData());
            else if (!i.link.isEmpty()) archive_entry_set_symlink(e, i.link.constData());
            archive_entry_set_size(e, i.data.size());
            archive_write_header(a, e);
            if (!i.data.isEmpty()) archive_write_data(a, i.data.constData(), i.data.size());
            archive_entry_free(e);
        }
        archive_write_close(a);
        archive_write_free(a);
        return path(name);
    }
    static constexpr mode_t kDir = S_IFDIR | 0755, kLink = S_IFLNK | 0777;

private Q_SLOTS:
    void init()
    {
        m_dir = m_root.path() + u'/' + QString::number(++m_n);
        QDir().mkpath(m_dir);
    }
    void cleanup() { ::chmod(QFile::encodeName(m_dir).constData(), 0755); }

    void formats_data()
    {
        QTest::addColumn<QString>("name");
        for (const char *n : {"pack.zip", "pack.tar", "pack.tar.gz", "pack.tgz", "pack.7z"}) QTest::newRow(n) << QString::fromLatin1(n);
    }
    void formats()
    {
        QFETCH(QString, name);
        const QString a = make(name, {{"one.txt", "1"}, {"sub", {}, {}, kDir}, {"sub/run.sh", "#!", {}, S_IFREG | 0755}, {"\u00fcber.txt", "u"}});
        const QByteArray before = get(a);
        const Result r = Archive::expand(a, {}, kGo);
        QVERIFY2(r.status == Result::Ok, qPrintable(r.reason));
        QCOMPARE(r.path, path(u"pack"_s));
        QCOMPARE(get(path(u"pack/one.txt"_s)), "1");
        QCOMPARE(get(path(u"pack/\u00fcber.txt"_s)), "u");
        QVERIFY(QFileInfo(path(u"pack/sub/run.sh"_s)).isExecutable());
        QCOMPARE(QFileInfo(path(u"pack/one.txt"_s)).lastModified().toSecsSinceEpoch(), 1000000000);
        QCOMPARE(here(), QStringList({u"pack"_s, name}));
        QCOMPARE(get(a), before);
        QVERIFY(QFileInfo(path(u"pack"_s)).permission(QFile::ReadGroup));
    }
    void oneItemHasNoFolderAroundIt()
    {
        QCOMPARE(Archive::expand(make(u"x.zip"_s, {{"Trip/", {}, {}, kDir}, {"Trip/a", "a"}, {"__MACOSX/Trip/._a", "junk"}}), {}, kGo).path, path(u"Trip"_s));
        QCOMPARE(Archive::expand(make(u"y.zip"_s, {{"photo.jpg", "p"}}), {}, kGo).path, path(u"photo.jpg"_s));
        put(path(u"notes.txt.gz"_s), {});
        QProcess::execute(u"sh"_s, {u"-c"_s, u"printf hello | gzip > \"$0\""_s, path(u"notes.txt.gz"_s)});
        const Result r = Archive::expand(path(u"notes.txt.gz"_s), {}, kGo);
        QCOMPARE(r.path, path(u"notes.txt"_s));
        QCOMPARE(get(r.path), "hello");
        QProcess::execute(u"sh"_s, {u"-c"_s, u"head -c 20000 /dev/zero | gzip > \"$0\""_s, path(u"disk.img.gz"_s)});
        const Result zeros = Archive::expand(path(u"disk.img.gz"_s), {}, kGo);
        QCOMPARE(zeros.path, path(u"disk.img"_s));
        QCOMPARE(get(zeros.path), QByteArray(20000, '\0'));
    }
    void neverReplacesAnything()
    {
        put(path(u"photo.jpg"_s), "mine");
        put(path(u"pack/keep"_s), "mine");
        QVERIFY(QFile::link(u"/nowhere"_s, path(u"photo 2.jpg"_s)));       // a dangling link counts as taken
        const QString one = make(u"one.zip"_s, {{"photo.jpg", "new"}});
        QCOMPARE(Archive::expand(one, {}, kGo).path, path(u"photo 3.jpg"_s));
        QCOMPARE(Archive::expand(one, {}, kGo).path, path(u"photo 4.jpg"_s));
        QCOMPARE(Archive::expand(make(u"pack.tar"_s, {{"a", "1"}, {"b", "2"}}), {}, kGo).path, path(u"pack 2"_s));
        QCOMPARE(get(path(u"photo.jpg"_s)), "mine");
        QCOMPARE(get(path(u"pack/keep"_s)), "mine");
        QCOMPARE(QDir(path(u"pack"_s)).entryList(QDir::Files).size(), 1);
        QVERIFY(QFileInfo(path(u"photo 2.jpg"_s)).isSymLink() && !QFile::exists(u"/nowhere"_s));
    }

    void hostile_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<int>("which");
        for (const char *ext : {"zip", "tar"})
            for (int i = 0; i < 6; ++i) {
                if (i == 3 && qstrcmp(ext, "zip") == 0) continue;   // zips have no hard links
                QTest::addRow("%s %d", ext, i) << u"evil."_s + QLatin1String(ext) << i;
            }
    }
    void hostile()
    {
        QFETCH(QString, name);
        QFETCH(int, which);
        const QString victim = m_root.path() + u"/victim-%1"_s.arg(m_n);
        QDir().mkpath(victim);
        put(victim + u"/file"_s, "safe");
        const QByteArray v = QFile::encodeName(victim), rel = "../victim-" + QByteArray::number(m_n);
        const QList<QList<Item>> attacks{
            {{"ok", "1"}, {rel + "/evil", "x"}},                                                       // up and out
            {{"ok", "1"}, {"a/../../" + rel.mid(3) + "/evil", "x"}},
            {{"ok", "1"}, {"link", {}, v, kLink}, {"link/evil", "x"}},                                 // through a link
            {{"ok", "1"}, {"hard", {}, rel + "/file", S_IFREG | 0644, true}, {"hard", "x"}},
            {{"ok", "1"}, {"link", {}, v + "/file", kLink}, {"link", "overwritten"}},                   // a file over a link
            {{"ok", "1"}, {v + "/evil", "x"}},                                                         // absolute: stays inside
        };
        const QString a = make(name, attacks.at(which));
        const Result r = Archive::expand(a, {}, kGo);
        QCOMPARE(QDir(victim).entryList(QDir::Files), QStringList{u"file"_s});
        QCOMPARE(get(victim + u"/file"_s), "safe");
        if (which < 4) {
            QCOMPARE(r.status, Result::Failed);
            QVERIFY2(r.reason.contains(u"outside its own folder"_s) || which == 3, qPrintable(r.reason));
            QCOMPARE(here(), QStringList{name});
        } else {
            QCOMPARE(r.status, Result::Ok);
            QCOMPARE(here(), QStringList({u"evil"_s, name}));
        }
    }
    void noSetuidNoDevices()
    {
        const Result r = Archive::expand(make(u"s.tar"_s, {{"su", "x", {}, S_IFREG | 04755}, {"b", "y"}, {"pipe", {}, {}, S_IFIFO | 0644}}), {}, kGo);
        QCOMPARE(r.status, Result::Ok);
        struct stat st;
        QCOMPARE(::stat(QFile::encodeName(path(u"s/su"_s)).constData(), &st), 0);
        QCOMPARE(st.st_mode & 07000, 0u);
        QVERIFY(!QFileInfo::exists(path(u"s/pipe"_s)));
    }
    void lockedFoldersInside()
    {
        const Result r = Archive::expand(make(u"ro.tar"_s, {{"Box", {}, {}, S_IFDIR | 0555}, {"Box/a", "1"}}), {}, kGo);
        QVERIFY2(r.status == Result::Ok, qPrintable(r.reason));
        QCOMPARE(get(path(u"Box/a"_s)), "1");
    }

    void password_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("zip AES") << u"p.zip"_s;
        QTest::newRow("zip old") << u"old.zip"_s;
        QTest::newRow("7z") << u"p.7z"_s;
        QTest::newRow("7z, names hidden") << u"hidden.7z"_s;
    }
    void password()
    {
        QFETCH(QString, name);
        if (name == u"p.zip") {
            make(name, {{"a", "secret text"}, {"b", "2"}}, "Zugspitze");
        } else {
            if (QStandardPaths::findExecutable(u"7z"_s).isEmpty()) QSKIP("no 7z");
            const QString src = m_root.path() + u"/src-%1"_s.arg(m_n);
            put(src + u"/a"_s, "secret text");
            put(src + u"/b"_s, "2");
            QStringList args{u"a"_s, u"-bso0"_s, u"-pZugspitze"_s, name.endsWith(u"7z") ? u"-t7z"_s : u"-tzip"_s};
            if (name == u"hidden.7z") args << u"-mhe=on"_s;
            QProcess p;
            p.setWorkingDirectory(src);
            p.start(u"7z"_s, args << path(name) << u"a"_s << u"b"_s);
            QVERIFY(p.waitForFinished() && p.exitCode() == 0);
        }
        QCOMPARE(Archive::expand(path(name), {}, kGo).status, Result::NeedsPassword);
        QCOMPARE(here(), QStringList{name});
        QCOMPARE(Archive::expand(path(name), "nope", kGo).status, Result::WrongPassword);
        QCOMPARE(here(), QStringList{name});
        const Result r = Archive::expand(path(name), "Zugspitze", kGo);
        QVERIFY2(r.status == Result::Ok, qPrintable(r.reason));
        QCOMPARE(get(r.path + u"/a"_s), "secret text");
    }

    void broken_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QString>("says");
        init();
        QByteArray noise(300000, '\0');
        for (int i = 0; i < noise.size(); ++i) noise[i] = char((i * 7919) ^ (i >> 7) ^ (i * i >> 11));
        const QByteArray zip = get(make(u"z.zip"_s, {{"a", noise}, {"b", "2"}})), tgz = get(make(u"t.tar.gz"_s, {{"a", noise}, {"b", "2"}}));
        QByteArray flipped = zip;
        flipped[zip.size() / 3] = char(flipped[zip.size() / 3] ^ 0x55);
        QTest::newRow("zip cut off") << u"z.zip"_s << zip.left(zip.size() / 2) << u"damaged"_s;
        QTest::newRow("zip cut off after its first file") << u"z.zip"_s << zip.left(zip.indexOf("PK\3\4", 4)) << u"damaged"_s;
        QTest::newRow("zip without its list") << u"z.zip"_s << zip.left(zip.indexOf("PK\1\2")) << u"damaged"_s;
        QTest::newRow("zip with a wrong byte") << u"z.zip"_s << flipped << u"damaged"_s;
        QTest::newRow("tgz cut off") << u"t.tar.gz"_s << tgz.left(tgz.size() / 2) << u"damaged"_s;
        QTest::newRow("text") << u"z.zip"_s << QByteArray("just some text, no archive\n") << u"isn\u2019t an archive"_s;
        QTest::newRow("nothing") << u"z.zip"_s << QByteArray() << u"empty"_s;
    }
    void broken()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, bytes);
        QFETCH(QString, says);
        put(path(name), bytes);
        const Result r = Archive::expand(path(name), {}, kGo);
        QCOMPARE(r.status, Result::Failed);
        QVERIFY2(r.reason.contains(says), qPrintable(r.reason));
        QCOMPARE(here(), QStringList{name});
    }
    void cancel()
    {
        const QString a = make(u"big.tar.gz"_s, {{"a", QByteArray(300000000, 'x')}, {"b", "2"}});
        int n = 0;
        QCOMPARE(Archive::expand(a, {}, [&](const Archive::Progress &p) { return ++n < 2 || p.done == 0; }).status, Result::Cancelled);
        QCOMPARE(here(), QStringList{u"big.tar.gz"_s});
        QCOMPARE(Archive::compress({a}, m_dir, [](const Archive::Progress &) { return false; }).status, Result::Cancelled);
        QCOMPARE(here(), QStringList{u"big.tar.gz"_s});
    }
    void folderThatCantBeWritten()
    {
        const QString a = make(u"a.zip"_s, {{"a", "1"}});
        ::chmod(QFile::encodeName(m_dir).constData(), 0555);
        const Result r = Archive::expand(a, {}, kGo), c = Archive::compress({a}, m_dir, kGo);
        QCOMPARE(r.status, Result::Failed);
        QVERIFY2(r.reason.contains(u"permission"_s), qPrintable(r.reason));
        QCOMPARE(c.status, Result::Failed);
        QVERIFY(Archive::expand(path(u"none.zip"_s), {}, kGo).reason.contains(u"doesn\u2019t exist"_s));
    }
    void fullDisk()
    {
        // a real full disk needs a mount; a user namespace can make a tiny one
        const QString self = QCoreApplication::applicationFilePath();
        make(u"big.tar.gz"_s, {{"a", QByteArray(3000000, 'x')}});
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(u"unshare"_s, {u"-rm"_s, u"sh"_s, u"-c"_s, u"mkdir \"$0/small\" && mount -t tmpfs -o size=1m none \"$0/small\" && cp \"$0/big.tar.gz\" \"$0/small/\" && SHELF_EXPAND=\"$0/small/big.tar.gz\" \"$1\"; ls -A \"$0/small\""_s, m_dir, self});
        QVERIFY(p.waitForFinished(20000));
        const QString out = QString::fromUtf8(p.readAll());
        if (out.contains(u"unshare:"_s) || out.contains(u"mount:"_s)) QSKIP(qPrintable(out.trimmed()));
        QVERIFY2(out.contains(u"free space"_s), qPrintable(out));
        QCOMPARE(out.trimmed().split(u'\n').last(), u"big.tar.gz"_s);
    }

    void compressAndBack()
    {
        put(path(u"Season/a.txt"_s), "one");
        put(path(u"Season/deep/\u00e9t\u00e9.txt"_s), "two");
        put(path(u"Season/run"_s), "#!");
        ::chmod(QFile::encodeName(path(u"Season/run"_s)).constData(), 0755);
        QDir(m_dir).mkpath(u"Season/empty"_s);
        const QString outside = m_root.path() + u"/outside-%1"_s.arg(m_n);
        put(outside + u"/private"_s, "not in the zip");
        QVERIFY(QFile::link(outside, path(u"Season/link"_s)));
        put(path(u"Season.zip"_s), "mine");
        const Result z = Archive::compress({path(u"Season"_s)}, m_dir, kGo);
        QVERIFY2(z.status == Result::Ok, qPrintable(z.reason));
        QCOMPARE(z.path, path(u"Season 2.zip"_s));
        QCOMPARE(get(path(u"Season.zip"_s)), "mine");
        QVERIFY(QFileInfo(z.path).permission(QFile::ReadGroup));
        const Result r = Archive::expand(z.path, {}, kGo);
        QCOMPARE(r.path, path(u"Season 2"_s));
        QCOMPARE(get(r.path + u"/a.txt"_s), "one");
        QCOMPARE(get(r.path + u"/deep/\u00e9t\u00e9.txt"_s), "two");
        QVERIFY(QFileInfo(r.path + u"/run"_s).isExecutable());
        QVERIFY(QFileInfo(r.path + u"/empty"_s).isDir());
        QCOMPARE(QFileInfo(r.path + u"/link"_s).symLinkTarget(), outside);
        const Result two = Archive::compress({path(u"Season/a.txt"_s), path(u"Season/run"_s)}, m_dir, kGo);
        QCOMPARE(two.path, path(u"Archive.zip"_s));
        QCOMPARE(QProcess::execute(u"bsdtar"_s, {u"-tf"_s, two.path}), 0);
        QVERIFY(!here().join(u' ').contains(u".zip-"_s));
    }
    // items picked from several folders (a search, an open tree): none may hide another in the zip
    void compressSameNames()
    {
        put(path(u"a/x.txt"_s), "from a");
        put(path(u"b/x.txt"_s), "from b");
        put(path(u"c/x 2.txt"_s), "from c");
        put(path(u"d/pack/x"_s), "one");
        put(path(u"e/pack/x"_s), "two");
        put(path(u"e/pack/deep/y"_s), "three");
        const Result z = Archive::compress({path(u"a/x.txt"_s), path(u"b/x.txt"_s), path(u"c/x 2.txt"_s), path(u"d/pack"_s), path(u"e/pack"_s)}, m_dir, kGo);
        QVERIFY2(z.status == Result::Ok, qPrintable(z.reason));
        const Result r = Archive::expand(z.path, {}, kGo);
        QVERIFY2(r.status == Result::Ok, qPrintable(r.reason));
        QByteArrayList all;
        QDirIterator it(r.path, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) all << get(it.next());
        std::sort(all.begin(), all.end());
        QCOMPARE(all, QByteArrayList({"from a", "from b", "from c", "one", "three", "two"}));
        QCOMPARE(get(r.path + u"/x.txt"_s), "from a");
        QCOMPARE(get(r.path + u"/pack 2/deep/y"_s), "three");
    }
    void zipThatHoldsANameTwice()   // made by others, or by Shelf before it knew better
    {
        const Result r = Archive::expand(make(u"twice.zip"_s, {{"x.txt", "1"}, {"x.txt", "2"}, {"x.txt", "3"}}), {}, kGo);
        QVERIFY2(r.status == Result::Ok, qPrintable(r.reason));
        QCOMPARE(get(r.path + u"/x.txt"_s), "1");
        QCOMPARE(get(r.path + u"/x 2.txt"_s), "2");
        QCOMPARE(get(r.path + u"/x 3.txt"_s), "3");
        // in a tar the later one is an update of the first ("tar -r")
        const Result t = Archive::expand(make(u"twice.tar"_s, {{"y.txt", "1"}, {"y.txt", "2"}, {"z", "0"}}), {}, kGo);
        QCOMPARE(get(t.path + u"/y.txt"_s), "2");
    }
    void namesThatArentUtf8()   // from an old disk or zip: kept apart and readable
    {
        QDir().mkpath(path(u"old"_s));
        const QByteArray d = QFile::encodeName(path(u"old/"_s));
        for (const char *n : {"caf\xe9", "caf\xe8", "caf\xc3\xa9"}) {
            FILE *f = std::fopen(QByteArray(d + n).constData(), "w");
            QVERIFY(f);
            std::fputs(n, f);
            std::fclose(f);
        }
        const Result z = Archive::compress({path(u"old"_s)}, m_dir, kGo);
        QVERIFY2(z.status == Result::Ok, qPrintable(z.reason));
        const Result r = Archive::expand(z.path, {}, kGo);
        QCOMPARE(QDir(r.path).entryList(QDir::Files).size(), 3);
        QCOMPARE(get(r.path + u"/caf\u00e8"_s), "caf\xe8");
    }
    void compressNothing()   // a socket or pipe alone: no empty zip that looks like a success
    {
        QCOMPARE(::mkfifo(QFile::encodeName(path(u"p"_s)).constData(), 0600), 0);
        QCOMPARE(Archive::compress({path(u"p"_s)}, m_dir, kGo).status, Result::Failed);
        QCOMPARE(here(), QStringList{u"p"_s});
    }
    void compressUnreadable()
    {
        put(path(u"d/ok"_s), "1");
        put(path(u"d/locked"_s), "2");
        ::chmod(QFile::encodeName(path(u"d/locked"_s)).constData(), 0);
        const Result r = Archive::compress({path(u"d"_s)}, m_dir, kGo);
        QCOMPARE(r.status, Result::Failed);
        QVERIFY2(r.reason.contains(u"locked"_s), qPrintable(r.reason));
        QCOMPARE(here(), QStringList{u"d"_s});
    }
    void dosNames()
    {
        const Result r = Archive::expand(make(u"dos.tar"_s, {{"M\x81nchen.txt", "x"}}), {}, kGo);
        QCOMPARE(r.path, path(u"M\u00fcnchen.txt"_s));
    }
};

int main(int argc, char **argv)
{
    std::setlocale(LC_ALL, "C.UTF-8");
    QCoreApplication app(argc, argv);
    if (const QString file = qEnvironmentVariable("SHELF_EXPAND"); !file.isEmpty()) {
        std::puts(qPrintable(Archive::expand(file, {}, kGo).reason));
        return 0;
    }
    ArchiveTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_archive.moc"
