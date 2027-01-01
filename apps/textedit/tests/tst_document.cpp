// TextEdit's promise: no file is ever lost or changed by accident. Encodings, line endings, failed writes, read-only files,
// links, files another program changes, crash recovery, rich text.
#include "document.h"
#include "rtf.h"
#include "safesave.h"
#include "textcodec.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextList>
#include <QTextTable>
#include <QTextCursor>
#include <QTextDocument>
#include <QBuffer>
#include <QImage>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QtTest>

#include <csignal>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using Saved = Document::Saved;

class TestDocument : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/textedit-XXXXXX"_s};
    int m_n = 0;

    QString file(const QByteArray &bytes, const QString &name = u"note.txt"_s)
    {
        const QString d = m_dir.path() + u'/' + QString::number(++m_n);
        QDir().mkpath(d);
        put(d + u'/' + name, bytes);
        return d + u'/' + name;
    }
    static void put(const QString &path, const QByteArray &bytes)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bytes);
    }
    static QByteArray get(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<unreadable>");
    }
    static QStringList names(const QString &path) { return QDir(QFileInfo(path).path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot); }
    static void type(Document &d, const QString &text, bool atEnd = true)
    {
        QTextCursor c(d.text());
        if (atEnd) c.movePosition(QTextCursor::End);
        c.insertText(text);
    }
    static QStringList versions() 
    {
        QStringList out;
        QDirIterator it(Document::stateDir() + u"/versions"_s, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) out << it.next();
        return out;
    }

private Q_SLOTS:
    // Baloo takes the atomic swap for a deletion; only the end of a write on the document's own name brings it back into Spotlight
    void savedFileIsAnnounced()
    {
        const QString p = m_dir.filePath(u"announced.txt"_s);
        put(p, "one");
        const int fd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(::inotify_add_watch(fd, QFile::encodeName(m_dir.path()).constData(), IN_CLOSE_WRITE | IN_MOVED_FROM | IN_DELETE) >= 0);
        const auto o = SafeSave::write(p, "two", SafeSave::stamp(p), m_dir.path());
        QCOMPARE(o.result, SafeSave::Result::Ok);
        QCOMPARE(SafeSave::stamp(p), o.stamp);       // same file, same date: no "changed by another application"
        alignas(inotify_event) char buf[8192];
        QStringList last;
        for (ssize_t n; (n = ::read(fd, buf, sizeof buf)) > 0;)
            for (char *at = buf; at < buf + n; at += sizeof(inotify_event) + reinterpret_cast<inotify_event *>(at)->len) {
                const auto *e = reinterpret_cast<inotify_event *>(at);
                if (QByteArray(e->name) == "announced.txt") last << (e->mask & IN_CLOSE_WRITE ? u"written"_s : u"gone"_s);
            }
        ::close(fd);
        QVERIFY2(!last.isEmpty() && last.constLast() == u"written", qPrintable(last.join(u' ')));
    }

    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.path() + u"/state"_s));
    }
    void init() { QDir(m_dir.path() + u"/state"_s).removeRecursively(); Document::setAutosaveInPlace(true); }

    // every byte comes back: open, edit in the middle, undo nothing, save
    void roundTrip_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<bool>("locked");
        const auto utf = [](QStringConverter::Encoding e, bool bom) {
            QStringEncoder enc(e, bom ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default);
            return QByteArray(enc.encode(u"Hello \U0001F600 w\u00F6rld\r\nzwei\r\n"_s));
        };
        QTest::newRow("empty") << QByteArray() << false;
        QTest::newRow("no final newline") << QByteArray("a\nb") << false;
        QTest::newRow("final newlines") << QByteArray("a\nb\n\n\n") << false;
        QTest::newRow("crlf") << QByteArray("a\r\nb\r\n") << false;
        QTest::newRow("cr") << QByteArray("a\rb\r") << false;
        QTest::newRow("mixed") << QByteArray("a\r\nb\nc\rd\r\n\re\n\r\n") << false;
        QTest::newRow("utf8 bom") << QByteArray("\xEF\xBB\xBFh\xC3\xA9\n") << false;
        QTest::newRow("double bom") << QByteArray("\xEF\xBB\xBF\xEF\xBB\xBFx\n") << false;
        QTest::newRow("only a bom") << QByteArray("\xEF\xBB\xBF") << false;
        QTest::newRow("nbsp and odd breaks") << QByteArray("a\xC2\xA0" "b\xE2\x80\xA8" "c\xE2\x80\xA9" "d\x0B" "e\x0C" "f\n") << false;
        QTest::newRow("noncharacters") << QByteArray("a\xEF\xB7\x90" "b\xEF\xB7\x91" "c\xEF\xBF\xBC" "d") << false;
        QTest::newRow("latin1") << QByteArray("caf\xE9 \x81\n") << false;
        QTest::newRow("cp1252") << QByteArray("\x93quoted\x94 \x80 5\n") << false;
        QTest::newRow("cut utf8 sequence") << QByteArray("abc\xE2\x82") << false;
        QTest::newRow("utf16le bom") << utf(QStringConverter::Utf16LE, true) << false;
        QTest::newRow("utf16be bom") << utf(QStringConverter::Utf16BE, true) << false;
        QTest::newRow("utf16le") << utf(QStringConverter::Utf16LE, false) << false;
        QTest::newRow("utf16be") << utf(QStringConverter::Utf16BE, false) << false;
        QTest::newRow("utf32le bom") << utf(QStringConverter::Utf32LE, true) << false;
        QTest::newRow("utf32be bom") << utf(QStringConverter::Utf32BE, true) << false;
        QTest::newRow("odd utf16") << QByteArray("\xFF\xFE" "a\0b", 5) << true;
        QTest::newRow("binary") << QByteArray("\x7F" "ELF\0\1\2\xFF\0\0\r\n", 12) << true;
        QTest::newRow("escape codes") << QByteArray("\x1B[31mred\x1B[0m\x07\n") << false;
    }
    void roundTrip()
    {
        QFETCH(QByteArray, bytes);
        QFETCH(bool, locked);
        const QString p = file(bytes);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY2(d.open(p, &error), qPrintable(error));
        QCOMPARE(d.locked(), locked);
        QVERIFY(!d.edited());
        if (locked) {   // nothing here may write it
            type(d, u"!"_s);
            QCOMPARE(d.save(), Saved::Locked);
            QCOMPARE(get(p), bytes);
            return;
        }
        bool lossless = false;
        QCOMPARE(TextCodec::encode(d.text(), d.format(), &lossless), bytes);
        QVERIFY(lossless);
        // a change in the last line only changes the last line
        type(d, u"!"_s);
        QCOMPARE(d.save(), Saved::Ok);
        QTextCursor c(d.text());
        c.movePosition(QTextCursor::End);
        c.deletePreviousChar();
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), bytes);
    }
    void newLinesFollowTheFile()
    {
        const QString p = file("a\r\nb\nc\r\n");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        QTextCursor c(d.text()->findBlockByNumber(0));
        c.movePosition(QTextCursor::EndOfBlock);
        c.insertText(u"\nnew"_s);
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), QByteArray("a\r\nnew\r\nb\nc\r\n"));
    }
    void characterOutsideTheEncoding()
    {
        const QString p = file("caf\xE9\n");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"\U0001F600"_s);
        QCOMPARE(d.save(), Saved::Encoding);
        QCOMPARE(get(p), QByteArray("caf\xE9\n"));
        QSignalSpy ask(&d, &Document::needsAttention);
        d.autosave();
        QCOMPARE(ask.count(), 1);
        QCOMPARE(Document::recoverable().size(), 1);   // the emoji is safe meanwhile
        d.setEncoding(TextCodec::Encoding::Utf8);
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), u"caf\u00E9\n\U0001F600"_s.toUtf8());
        QVERIFY(Document::recoverable().isEmpty());
    }

    // ---- failed writes
    void failedWrite_data()
    {
        QTest::addColumn<bool>("hardLink");
        QTest::newRow("atomic") << false;
        QTest::newRow("in place") << true;
    }
    void failedWrite()
    {
        QFETCH(bool, hardLink);
        const QByteArray before(3000, 'x');
        const QString p = file(before);
        if (hardLink) QVERIFY(::link(QFile::encodeName(p).constData(), QFile::encodeName(p + u".link"_s).constData()) == 0);
        const QStringList around = names(p);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, QString(200000, u'y'));
        // no file may grow past 64 KB: write() fails half way, like on a full disk
        ::signal(SIGXFSZ, SIG_IGN);
        rlimit old;
        QCOMPARE(::getrlimit(RLIMIT_FSIZE, &old), 0);
        rlimit small{65536, old.rlim_max};
        QCOMPARE(::setrlimit(RLIMIT_FSIZE, &small), 0);
        const Saved s = d.save();
        ::setrlimit(RLIMIT_FSIZE, &old);
        QCOMPARE(s, Saved::Failed);
        QVERIFY(!d.reason().isEmpty());
        QCOMPARE(get(p), before);
        QCOMPARE(names(p), around);       // no temporary file left behind
        QVERIFY(d.edited());
        QCOMPARE(d.save(), Saved::Ok);    // and it works once there is room
        QCOMPARE(get(p).size(), 203000);
        if (hardLink) QCOMPARE(get(p + u".link"_s), get(p));
    }
    // the last resort: the new contents don't fit over the old file, which must come back whole
    void inPlaceWriteUndone()
    {
        const QString p = file(QByteArray(3000, 'x'));
        QVERIFY(::link(QFile::encodeName(p).constData(), QFile::encodeName(p + u".link"_s).constData()) == 0);
        QTemporaryDir elsewhere;          // the backup dir has room, the file's disk doesn't
        const auto known = SafeSave::stamp(p);
        const auto o = SafeSave::write(p, [&](QIODevice &out) {
            // after this copy is made, only 4 KB per file
            const bool ok = out.write(QByteArray(90000, 'y')) == 90000 && static_cast<QFile &>(out).flush();
            ::signal(SIGXFSZ, SIG_IGN);
            rlimit l;
            ::getrlimit(RLIMIT_FSIZE, &l);
            l.rlim_cur = 4096;
            ::setrlimit(RLIMIT_FSIZE, &l);
            return ok;
        }, known, elsewhere.path());
        rlimit l;
        ::getrlimit(RLIMIT_FSIZE, &l);
        l.rlim_cur = l.rlim_max;
        ::setrlimit(RLIMIT_FSIZE, &l);
        QCOMPARE(o.result, SafeSave::Result::Failed);
        QVERIFY(o.backup.isEmpty());
        QCOMPARE(get(p), QByteArray(3000, 'x'));
    }
    // a crash or the power in the middle of an in-place write: the next start completes the file, and only such a one
    void inPlaceWriteCutOff()
    {
        const QByteArray was(5000, 'o'), longer(9000, 'n'), shorter(2000, 'n');
        struct { QByteArray now, next, after; } cases[] = {
            {longer.left(3000) + was.mid(3000), longer, longer}, {longer.left(7000), longer, longer}, {shorter + was.mid(2000), shorter, shorter},
            {shorter.left(100) + was.mid(100), shorter, shorter}, {was, longer, was}, {longer, longer, longer}, {"somebody else's", longer, "somebody else's"},
            {QByteArray(5000, 'z'), longer, QByteArray(5000, 'z')}, {"", longer, ""}};
        for (const auto &c : cases) {
            QTemporaryDir state;
            const QString p = file(c.now), id = state.filePath(u"7"_s), old = id + u"-note.txt"_s;
            const auto put = [](const QString &to, const QByteArray &b) { QFile f(to); QVERIFY(f.open(QIODevice::WriteOnly) && f.write(b) == b.size()); };
            put(id + u".new"_s, c.next);
            put(old, was);
            put(id + u".path"_s, QFile::encodeName(p) + '\0' + QFile::encodeName(old));
            const ino_t inode = SafeSave::stamp(p).inode;
            const QStringList done = SafeSave::finishInterrupted(state.path());
            QCOMPARE(get(p), c.after);
            QCOMPARE(done, c.after == c.now ? QStringList() : QStringList{p});
            QCOMPARE(SafeSave::stamp(p).inode, quint64(inode));
            QVERIFY(!QFileInfo::exists(id + u".path"_s) && !QFileInfo::exists(id + u".new"_s));
            const bool theirs = c.after != c.next && c.after != was;
            QCOMPARE(QFileInfo::exists(old), theirs);   // not ours any more: what was there is kept
        }
        QVERIFY(SafeSave::finishInterrupted(u"/nonexistent"_s).isEmpty());
    }
    void producerFails()
    {
        const QString p = file("keep");
        const auto o = SafeSave::write(p, [](QIODevice &d) { d.write("half"); return false; }, SafeSave::stamp(p), m_dir.path());
        QCOMPARE(o.result, SafeSave::Result::Failed);
        QCOMPARE(get(p), QByteArray("keep"));
        QCOMPARE(names(p), QStringList{u"note.txt"_s});
    }
    void folderGone()
    {
        const QString p = file("text");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u" more"_s);
        QVERIFY(QDir(QFileInfo(p).path()).removeRecursively());
        QCOMPARE(d.save(), Saved::Conflict);
        QVERIFY(d.fileMissing());
        QCOMPARE(d.save(true), Saved::Failed);   // no folder to write to
        d.autosave();
        QCOMPARE(Document::recoverable().size(), 1);
    }

    // ---- read-only
    void readOnlyFile()
    {
        const QString p = file("locked\n");
        QVERIFY(::chmod(QFile::encodeName(p).constData(), 0444) == 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        QVERIFY(d.locked());
        type(d, u"x"_s);
        QCOMPARE(d.save(), Saved::Locked);
        QCOMPARE(d.save(true), Saved::Locked);
        d.autosave();
        QCOMPARE(get(p), QByteArray("locked\n"));
        QCOMPARE(QFileInfo(p).permissions() & 0x0222, QFile::Permissions());
        // locked after it was opened: the folder would allow a rename, the file doesn't
        const QString q = file("later\n");
        Document e(Document::Kind::Plain);
        QVERIFY(e.open(q, &error));
        type(e, u"x"_s);
        QVERIFY(::chmod(QFile::encodeName(q).constData(), 0444) == 0);
        QCOMPARE(e.save(), Saved::Failed);
        QCOMPARE(get(q), QByteArray("later\n"));
    }
    void readOnlyFolder()   // the file may be written, its folder not: in place
    {
        const QString p = file("one\n");
        const QByteArray dir = QFile::encodeName(QFileInfo(p).path());
        QVERIFY(::chmod(dir.constData(), 0555) == 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        QVERIFY(!d.locked());
        type(d, u"two\n"_s);
        const Saved s = d.save();
        ::chmod(dir.constData(), 0755);
        QCOMPARE(s, Saved::Ok);
        QCOMPARE(get(p), QByteArray("one\ntwo\n"));
        QCOMPARE(names(p), QStringList{u"note.txt"_s});
        QVERIFY(QDir(Document::stateDir() + u"/backup"_s).isEmpty());
    }

    // ---- links, permissions, tags
    void symlink()
    {
        const QString p = file("target\n", u"real.txt"_s);
        const QString dir = QFileInfo(p).path();
        QVERIFY(QDir(dir).mkdir(u"links"_s));
        QVERIFY(::symlink("../real.txt", QFile::encodeName(dir + u"/links/a.txt"_s).constData()) == 0);
        QVERIFY(::symlink("a.txt", QFile::encodeName(dir + u"/links/b.txt"_s).constData()) == 0);
        const QString l = dir + u"/links/b.txt"_s;
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(l, &error));
        QCOMPARE(d.name(), u"b.txt"_s);
        type(d, u"more\n"_s);
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), QByteArray("target\nmore\n"));
        QCOMPARE(QFileInfo(l).readSymLink(), u"a.txt"_s);
        QCOMPARE(names(l), (QStringList{u"a.txt"_s, u"b.txt"_s}));
        // the file behind the link changed: seen through the link
        put(p, "elsewhere\n");
        type(d, u"x"_s);
        QCOMPARE(d.save(), Saved::Conflict);
        QCOMPARE(get(p), QByteArray("elsewhere\n"));
    }
    // dotfiles: ~/cfg is a link to data/dot/cfg, and the file in it is a link to ../real, which is data/dot/real
    void relativeLinkInALinkedFolder()
    {
        const QString p = file("old\n", u"decoy"_s), dir = QFileInfo(p).path();   // <dir>/real is another file
        QVERIFY(QFile::rename(p, dir + u"/real"_s));
        QVERIFY(QDir(dir).mkpath(u"data/dot/cfg"_s));
        put(dir + u"/data/dot/real"_s, "right\n");
        QVERIFY(::symlink("data/dot/cfg", QFile::encodeName(dir + u"/cfg"_s).constData()) == 0);
        QVERIFY(::symlink("../real", QFile::encodeName(dir + u"/data/dot/cfg/f"_s).constData()) == 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(dir + u"/cfg/f"_s, &error));
        type(d, u"more\n"_s);
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(dir + u"/data/dot/real"_s), QByteArray("right\nmore\n"));
        QCOMPARE(get(dir + u"/real"_s), QByteArray("old\n"));
        // the target is gone: written where the link points, not beside it
        QVERIFY(QFile::remove(dir + u"/data/dot/real"_s) && QFile::remove(dir + u"/real"_s));
        QCOMPARE(d.save(true), Saved::Ok);
        QVERIFY(QFile::exists(dir + u"/data/dot/real"_s) && !QFile::exists(dir + u"/real"_s));
    }
    void longNames()   // names as long as the disk allows, also in the folders where old contents are kept
    {
        for (const QString &name : QStringList{QString(251, u'n') + u".txt"_s, QString(83, QChar(0x6F22)) + u".txt"_s, QString(62, u'x').replace(u'x', u"\U0001F600"_s) + u".txt"_s}) {
            const QString p = file("old\n", name);
            QVERIFY(::link(QFile::encodeName(p).constData(), QFile::encodeName(QFileInfo(p).path() + u"/l"_s).constData()) == 0);
            Document d(Document::Kind::Plain);
            QString error;
            QVERIFY(d.open(p, &error));
            type(d, u"x"_s);
            QCOMPARE(d.save(), Saved::Ok);
            QVERIFY(d.canRevert());
            put(p, "theirs, longer\n");
            type(d, u"y"_s);
            QCOMPARE(d.save(), Saved::Conflict);
            QCOMPARE(d.save(true), Saved::Ok);
            QVERIFY(d.reload(&error, true));
        }
    }
    void danglingLink()
    {
        const QString p = file("x", u"other.txt"_s);
        const QString dir = QFileInfo(p).path(), l = dir + u"/l.txt"_s;
        QVERIFY(::symlink("made.txt", QFile::encodeName(l).constData()) == 0);
        Document d(Document::Kind::Plain);
        type(d, u"new"_s);
        QCOMPARE(d.saveAs(l, SafeSave::stamp(l)), Saved::Ok);
        QVERIFY(QFileInfo(l).isSymLink());
        QCOMPARE(get(dir + u"/made.txt"_s), QByteArray("new"));
    }
    void keepsModeAndTags()
    {
        const QString p = file("#!/bin/sh\n", u"run.sh"_s);
        const QByteArray n = QFile::encodeName(p);
        QVERIFY(::chmod(n.constData(), 0751) == 0);
        const bool tags = ::setxattr(n.constData(), "user.xdg.tags", "Red", 3, 0) == 0;
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"exit 0\n"_s);
        QCOMPARE(d.save(), Saved::Ok);
        struct stat st;
        QCOMPARE(::stat(n.constData(), &st), 0);
        QCOMPARE(st.st_mode & 07777, 0751u);
        if (!tags) QSKIP("no extended attributes here");
        char buf[8] = {};
        QCOMPARE(::getxattr(n.constData(), "user.xdg.tags", buf, sizeof buf), 3);
        QCOMPARE(QByteArray(buf), QByteArray("Red"));
    }
    void hardLinkStaysLinked()
    {
        const QString p = file("a\n");
        const QString l = p + u".2"_s;
        QVERIFY(::link(QFile::encodeName(p).constData(), QFile::encodeName(l).constData()) == 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"b\n"_s);
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(l), QByteArray("a\nb\n"));
        QCOMPARE(SafeSave::stamp(l), SafeSave::stamp(p));
    }

    // ---- another program
    void changedOnDisk()
    {
        const QString p = file("one\n");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        // not edited here: the window follows
        QSignalSpy reloaded(&d, &Document::reloaded);
        put(p, "changed\n");
        QTRY_COMPARE(reloaded.count(), 1);
        QCOMPARE(d.text()->toPlainText(), u"changed\n"_s);
        QVERIFY(!d.edited());
        // edited here: nothing is written, the user is asked, both survive
        type(d, u"mine\n"_s);
        QSignalSpy ask(&d, &Document::needsAttention);
        put(p, "theirs, longer\n");
        QTRY_COMPARE(ask.count(), 1);
        QCOMPARE(ask.first().first().value<Document::Saved>(), Saved::Conflict);
        QCOMPARE(d.save(), Saved::Conflict);
        d.autosave();
        QCOMPARE(get(p), QByteArray("theirs, longer\n"));
        QCOMPARE(Document::recoverable().size(), 1);
        // Save Anyway keeps their version aside
        QCOMPARE(d.save(true), Saved::Ok);
        QCOMPARE(get(p), QByteArray("changed\nmine\n"));
        const QStringList kept = versions();
        QVERIFY(std::any_of(kept.begin(), kept.end(), [](const QString &v) { return get(v) == "theirs, longer\n"; }));
        // Revert keeps mine aside
        type(d, u"again\n"_s);
        put(p, "theirs 2\n");
        QVERIFY(d.reload(&error, true));
        QCOMPARE(d.text()->toPlainText(), u"theirs 2\n"_s);
        const QStringList after = versions();
        QVERIFY(std::any_of(after.begin(), after.end(), [](const QString &v) { return get(v) == "changed\nmine\nagain\n"; }));
    }
    void sameSizeAndRenamedOver()   // editors that save by renaming, with the same length
    {
        const QString p = file("aaaa");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"!"_s);
        put(p + u".new"_s, "bbbb");
        QVERIFY(::rename(QFile::encodeName(p + u".new"_s).constData(), QFile::encodeName(p).constData()) == 0);
        QCOMPARE(d.save(), Saved::Conflict);
        QCOMPARE(get(p), QByteArray("bbbb"));
    }
    void changedBetweenCheckAndWrite()   // while the new contents are being written
    {
        const QString p = file("aaaa");
        const auto known = SafeSave::stamp(p);
        const auto o = SafeSave::write(p, [&](QIODevice &d) { put(p, "theirs"); return d.write("mine") == 4; }, known, m_dir.path());
        QCOMPARE(o.result, SafeSave::Result::Conflict);
        QCOMPARE(get(p), QByteArray("theirs"));
        QCOMPARE(names(p), QStringList{u"note.txt"_s});
        // a new name someone else takes first
        const QString q = p + u".fresh"_s;
        const auto n = SafeSave::write(q, [&](QIODevice &d) { put(q, "theirs"); return d.write("mine") == 4; }, {}, m_dir.path());
        QCOMPARE(n.result, SafeSave::Result::Conflict);
        QCOMPARE(get(q), QByteArray("theirs"));
    }
    void deletedOnDisk()
    {
        const QString p = file("a\n");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        QVERIFY(QFile::remove(p));
        QTest::qWait(400);
        QCOMPARE(d.text()->toPlainText(), u"a\n"_s);
        type(d, u"b"_s);
        QCOMPARE(d.save(), Saved::Conflict);
        QVERIFY(d.fileMissing());
        QCOMPARE(d.save(true), Saved::Ok);
        QCOMPARE(get(p), QByteArray("a\nb"));
    }

    // ---- autosave, versions, recovery
    void autosaveAndRevert()
    {
        const QString p = file("first\n");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        QVERIFY(!d.canRevert());
        type(d, u"second\n"_s);
        QTRY_COMPARE_WITH_TIMEOUT(get(p), QByteArray("first\nsecond\n"), 5000);
        QVERIFY(!d.edited());
        type(d, u"third\n"_s);
        d.autosave();
        QVERIFY(d.canRevert());
        QVERIFY(d.revertToOpened());
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), QByteArray("first\n"));
        d.text()->undo();
        QCOMPARE(d.text()->toPlainText(), u"first\nsecond\nthird\n"_s);
        QCOMPARE(QFileInfo(Document::stateDir() + u"/versions"_s).permissions() & 0x0077, QFile::Permissions());
    }
    void askInsteadOfAutosave()
    {
        Document::setAutosaveInPlace(false);
        const QString p = file("a");
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"b"_s);
        d.autosave();
        QCOMPARE(get(p), QByteArray("a"));
        QVERIFY(d.edited());
        QCOMPARE(Document::recoverable().size(), 1);
    }
    void recovery()
    {
        const QString p = file("caf\xE9\r\n");
        {
            Document untitled(Document::Kind::Plain), named(Document::Kind::Plain);
            type(untitled, u"never saved"_s);
            untitled.autosave();
            QString error;
            QVERIFY(named.open(p, &error));
            type(named, u"\u4E2D"_s);     // doesn't fit Latin 1: only the recovery file has it
            named.autosave();
        }                                  // the process dies here
        const QStringList ids = Document::recoverable();
        QCOMPARE(ids.size(), 2);
        QStringList texts;
        for (const QString &id : ids) {
            std::unique_ptr<Document> d(Document::recover(id));
            QVERIFY(d);
            QVERIFY(d->edited());
            texts << d->text()->toPlainText();
            if (!d->path().isEmpty()) {
                QCOMPARE(d->path(), p);
                QCOMPARE(d->format().eol, TextCodec::CRLF);
                QCOMPARE(d->save(), Saved::Encoding);
                d->setEncoding(TextCodec::Encoding::Utf8);
                QCOMPARE(d->save(), Saved::Ok);
            } else {
                d->discardRecovery();
            }
        }
        texts.sort();
        QCOMPARE(texts, (QStringList{u"caf\u00E9\n\u4E2D"_s, u"never saved"_s}));
        QCOMPARE(get(p), u"caf\u00E9\r\n\u4E2D"_s.toUtf8());
        QVERIFY(Document::recoverable().isEmpty());
    }
    void saveAsNeverReplacesUnasked()
    {
        const QString p = file("theirs");
        Document d(Document::Kind::Plain);
        type(d, u"mine"_s);
        QCOMPARE(d.save(), Saved::NeedsPath);
        QCOMPARE(d.saveAs(p, {}), Saved::Conflict);      // the user was told there is nothing there
        QCOMPARE(get(p), QByteArray("theirs"));
        QCOMPARE(d.saveAs(QFileInfo(p).path(), {}), Saved::Failed);   // a folder
        QCOMPARE(d.saveAs(p, SafeSave::stamp(p)), Saved::Ok);
        QCOMPARE(get(p), QByteArray("mine"));
        QCOMPARE(d.path(), p);
    }
    void notAFile()
    {
        const QString p = m_dir.path() + u"/fifo"_s;
        QVERIFY(::mkfifo(QFile::encodeName(p).constData(), 0600) == 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(!d.open(p, &error));           // and it doesn't hang
        QVERIFY(!d.open(m_dir.path(), &error));
        QVERIFY(!d.open(m_dir.path() + u"/gone"_s, &error));
        QVERIFY(!error.isEmpty());
    }
    void largeFile()
    {
        QByteArray bytes;
        for (int i = 0; bytes.size() < 60 << 20; ++i) bytes += QByteArray::number(i) + " the quick brown fox jumps over the lazy dog\r\n";
        const QString p = file(bytes);
        Document d(Document::Kind::Plain);
        QString error;
        QElapsedTimer t;
        t.start();
        QVERIFY(d.open(p, &error));
        qInfo("window after %lld ms", t.elapsed());
        QVERIFY(d.loading());
        QCOMPARE(d.save(), Saved::Locked);
        QTRY_VERIFY_WITH_TIMEOUT(!d.loading(), 100000);
        qInfo("60 MB opened in %lld ms", t.restart());
        QVERIFY(!d.savesInPlace() && !d.locked());   // no 60 MB rewrite at every pause
        type(d, u"end"_s);
        QCOMPARE(d.save(), Saved::Ok);
        qInfo("60 MB saved in %lld ms", t.elapsed());
        QCOMPARE(get(p), QByteArray(bytes + "end"));
    }

    // ---- rich text
    void rtfRoundTrip()
    {
        const QByteArray cocoa = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2822\n\\cocoatextscaling0\\cocoaplatform0{\\fonttbl\\f0\\fswiss\\fcharset0 Helvetica;\\f1\\fswiss\\fcharset0 Helvetica-Bold;}\n"
            "{\\colortbl;\\red255\\green255\\blue255;\\red251\\green2\\blue7;}\n{\\*\\expandedcolortbl;;\\cssrgb\\c100000\\c14913\\c0;}\n"
            "\\margl1440\\margr1440\\vieww11520\\viewh8400\\viewkind0\n\\pard\\tx566\\tx1133\\pardirnatural\\qc\\partightenfactor0\n\n"
            "\\f0\\fs24 \\cf0 Plain \n\\f1\\b bold\n\\f0\\b0  \\i it\\'e9\\i0  \\ul under\\ulnone  \\cf2 red\\cf0 \\\n\\pard\\ql\n"
            "{\\field{\\*\\fldinst{HYPERLINK \"https://example.org/\"}}{\\fldrslt link}} \\uc0\\u55357 \\u56832 \\{x\\}}";
        QTextDocument doc;
        const Rtf::Read r = Rtf::read(cocoa, &doc, 0.75);
        QVERIFY(r.ok);
        QCOMPARE(r.lost, QStringList());
        QCOMPARE(doc.toPlainText(), u"Plain bold it\u00E9 under red\nlink \U0001F600{x}"_s);
        const auto formatAt = [](const QTextDocument &d, const QString &word) {
            QTextCursor c(const_cast<QTextDocument *>(&d));
            c.setPosition(int(d.toPlainText().indexOf(word)) + 1);
            return c.charFormat();
        };
        const auto look = [&](const QTextDocument &d) {
            QVERIFY(formatAt(d, u"bold"_s).fontWeight() >= QFont::Bold);
            QVERIFY(formatAt(d, u"it\u00E9"_s).fontItalic());
            QVERIFY(formatAt(d, u"under"_s).fontUnderline());
            QCOMPARE(formatAt(d, u"red"_s).foreground().color(), QColor(251, 2, 7));
            QCOMPARE(formatAt(d, u"Plain"_s).foreground().style(), Qt::NoBrush);   // follows Dark Mode
            QCOMPARE(formatAt(d, u"Plain"_s).fontPointSize(), 9.0);
            QCOMPARE(formatAt(d, u"link"_s).anchorHref(), u"https://example.org/"_s);
            QCOMPARE(d.firstBlock().blockFormat().alignment(), Qt::AlignHCenter);
            QCOMPARE(d.lastBlock().blockFormat().alignment(), Qt::AlignLeft);
        };
        look(doc);
        QTextDocument again;
        const QByteArray written = Rtf::write(&doc, 0.75);
        const Rtf::Read r2 = Rtf::read(written, &again, 0.75);
        QVERIFY(r2.ok);
        QCOMPARE(r2.lost, QStringList());
        QCOMPARE(again.toPlainText(), doc.toPlainText());
        look(again);
        QCOMPARE(Rtf::write(&again, 0.75), written);      // stable
    }
    // ---- tables: cells, their text and the file's own words for them come back
    void tablesSurvive_data()
    {
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<QStringList>("cells");      // of each row, by |
        QTest::addColumn<QByteArrayList>("words");   // must be in the file afterwards
        const QByteArray edge = "\\clbrdrt\\brdrs\\brdrw20\\brdrcf2 \\clbrdrl\\brdrs\\brdrw20\\brdrcf2 \\clbrdrb\\brdrs\\brdrw20\\brdrcf2 \\clbrdrr\\brdrs\\brdrw20\\brdrcf2 \\clpadl100 \\clpadr100 ";
        const QByteArray cocoa = "\\itap1\\trowd \\taflags1 \\trgaph108\\trleft-108 \\trbrdrt\\brdrnil \\trbrdrl\\brdrnil \\trbrdrr\\brdrnil \n"
            "\\clvertalc \\clshdrawnil \\clwWidth4300\\clftsWidth3 " + edge + "\\gaph\\cellx4320\n\\clvertalc \\clcbpat3 \\clwWidth4300\\clftsWidth3 " + edge + "\\gaph\\cellx8640\n";
        const QByteArray p = "\\pard\\intbl\\itap1\\pardeftab720\\partightenfactor0\n\\cf0 ";
        QTest::newRow("macOS's TextEdit") << "Before\\\n" + cocoa + p + "one\\cell \n" + p + "{\\b two}\\cell \\row\n" + cocoa + p + "three\\\nmore\\cell \n" + p + "\\cell \\lastrow\\row\n\\pard\\ql After"
            << QStringList{u"one|two"_s, u"three/more|"_s} << QByteArrayList{"\\clvertalc", "\\trgaph108", "\\trleft-108", "\\clpadl100", "\\clshdrawnil", "\\brdrw20", "\\cellx4320", "\\cellx8640"};
        const QByteArray w = "\\trowd \\irow0\\irowband0\\ltrrow\\ts15\\trgaph108\\trrh567\\trhdr\\trautofit1\\trpaddl108\\trpaddr108\\trpaddfl3\\trpaddfr3\\tblrsid123\\tblind0\\tblindtype3 ";
        QTest::newRow("Word: a wide cell, a tall cell, the words twice") << w + "\\clvmgf\\cltxlrtb\\clftsWidth3\\clwWidth2000 \\cellx2000\\cltxlrtb \\cellx8000 \\pard\\intbl tall\\cell wide\\cell " + w
                + "\\clvmgf\\cellx2000\\cellx8000 \\row " + w + "\\clvmrg\\cellx2000\\cellx5000\\cellx8000 \\pard\\intbl\\cell b\\cell c\\cell\\row " + w + "\\clvmrg\\cellx2000\\cellx5000\\cellx8000 \\pard\\intbl\\cell d\\cell e\\cell\\row \\pard end"
            << QStringList{u"tall|wide"_s, u"^|b|c"_s, u"^|d|e"_s} << QByteArrayList{"\\clvmgf", "\\clvmrg", "\\trrh567", "\\trhdr", "\\cellx5000"};
        QTest::newRow("cells joined the old way") << QByteArray("\\trowd\\clmgf\\cellx1000\\clmrg\\cellx2000\\cellx3000\\pard\\intbl a\\cell\\cell b\\cell\\row\\trowd\\cellx1000\\cellx2000\\cellx3000\\pard\\intbl c\\cell d\\cell e\\cell\\row\\pard")
            << QStringList{u"a|b"_s, u"c|d|e"_s} << QByteArrayList{"\\cellx2000"};
        QTest::newRow("rows of different lengths") << QByteArray("\\trowd\\cellx1000\\cellx2000\\cellx3000\\pard\\intbl a\\cell b\\cell c\\cell\\row\\trowd\\cellx1000\\pard\\intbl d\\cell\\row\\pard\\par x")
            << QStringList{u"a|b|c"_s, u"d"_s} << QByteArrayList{"\\cellx3000"};
        QTest::newRow("words only once") << QByteArray("\\trowd\\cellx1000\\cellx2000\\pard\\intbl a\\cell b\\cell\\row\\pard\\intbl c\\cell d\\cell\\row\\pard")
            << QStringList{u"a|b"_s, u"c|d"_s} << QByteArrayList{"\\cellx1000"};
        QTest::newRow("text in a cell that only continues") << QByteArray("\\trowd\\clvmgf\\cellx1000\\cellx2000\\pard\\intbl a\\cell b\\cell\\row\\trowd\\clvmrg\\cellx1000\\cellx2000\\pard\\intbl hidden\\cell d\\cell\\row\\pard")
            << QStringList{u"a/hidden|b"_s, u"^|d"_s} << QByteArrayList{"\\clvmrg"};
    }
    static QStringList cellsOf(const QTextTable *t)
    {
        QStringList rows;
        for (int r = 0; r < t->rows(); ++r) {
            QStringList cells;
            for (int c = 0; c < t->columns();) {
                const QTextTableCell cell = t->cellAt(r, c);
                c = cell.column() + cell.columnSpan();
                if (cell.format().boolProperty(Rtf::NoCell)) continue;
                QStringList text;
                if (cell.row() == r) for (QTextBlock b = cell.firstCursorPosition().block(); b.isValid() && b.position() <= cell.lastPosition(); b = b.next()) text << b.text();
                else text << u"^"_s;
                cells << text.join(u'/');
            }
            rows << cells.join(u'|');
        }
        return rows;
    }
    static QList<QTextTable *> tablesOf(const QTextDocument &d)
    {
        QList<QTextTable *> out;
        for (QTextFrame *f : d.rootFrame()->childFrames()) if (auto *t = qobject_cast<QTextTable *>(f)) out << t;
        return out;
    }
    void tablesSurvive()
    {
        QFETCH(QByteArray, body);
        QFETCH(QStringList, cells);
        QFETCH(QByteArrayList, words);
        QTextDocument doc;
        const Rtf::Read r = Rtf::read("{\\rtf1\\ansi{\\fonttbl\\f0 Helvetica;}{\\colortbl;\\red255\\green255\\blue255;\\red191\\green0\\blue1;\\red1\\green2\\blue3;}\n" + body + "}", &doc, 1);
        QVERIFY(r.ok);
        QVERIFY2(r.lost.isEmpty(), qPrintable(r.lost.join(u',')));
        QCOMPARE(tablesOf(doc).size(), 1);
        QCOMPARE(cellsOf(tablesOf(doc).first()), cells);
        const QByteArray out = Rtf::write(&doc, 1);
        for (const QByteArray &word : std::as_const(words)) QVERIFY2(out.contains(word), QByteArray(word + " is not in " + out).constData());
        if (body.contains("\\brdrcf2")) {        // the number is another one, the colour the same
            QVERIFY(out.contains("\\red191\\green0\\blue1;") && out.contains("\\red1\\green2\\blue3;"));
            QCOMPARE(out.count("\\brdrcf"), 16);
        }
        QTextDocument again;
        const Rtf::Read r2 = Rtf::read(out, &again, 1);
        QVERIFY(r2.ok && r2.lost.isEmpty());
        QCOMPARE(Rtf::outline(&again), Rtf::outline(&doc));
        QCOMPARE(cellsOf(tablesOf(again).first()), cells);
        QCOMPARE(Rtf::write(&again, 1), out);
        // copied, as Duplicate and Revert do it
        QTextDocument copy;
        QTextCursor all(&doc);
        all.select(QTextCursor::Document);
        QTextCursor(&copy).insertFragment(all.selection());
        QCOMPARE(Rtf::outline(&copy), Rtf::outline(&doc));
        QCOMPARE(Rtf::write(&copy, 1), out);
    }
    void tablesBetweenParagraphs()
    {
        const QByteArray t = "\\trowd\\cellx1000\\pard\\intbl a\\cell\\row ";
        for (const QByteArray &body : QByteArrayList{t, t + "\\pard\\par " + t + "\\pard x", "\\par " + t + "\\pard", "x\\par\\par " + t + "\\pard\\par\\par y", t + "\\trowd\\cellx1000\\cellx2000\\pard\\intbl b\\cell c\\cell\\row\\pard"}) {
            QTextDocument doc, again;
            QVERIFY(Rtf::read("{\\rtf1\\ansi " + body + "}", &doc, 1).lost.isEmpty());
            const QByteArray out = Rtf::write(&doc, 1);
            QVERIFY(Rtf::read(out, &again, 1).lost.isEmpty());
            QCOMPARE(Rtf::outline(&again), Rtf::outline(&doc));
            QCOMPARE(Rtf::write(&again, 1), out);
            QCOMPARE(out.count("\\par\n"), body.count("\\par ") + body.count("\\par\\") + (body.endsWith("\\par") ? 1 : 0));   // no paragraph more, none less
        }
    }
    void tablesThatCannotBeKept()
    {
        const QByteArray nested = "{\\rtf1\\ansi \\trowd\\cellx5000\\pard\\intbl out{\\pard\\intbl\\itap2 in\\nestcell{\\*\\nesttableprops\\trowd\\cellx900\\nestrow}}\\cell\\row\\pard end}";
        const QByteArray crooked = "{\\rtf1\\ansi \\trowd\\cellx5000\\pard\\intbl out\\cell in\\cell\\row\\pard end}";
        const QByteArray open = "{\\rtf1\\ansi \\trowd\\cellx5000\\pard\\intbl out\\cell in\\pard end}";
        int n = 0;
        for (const QByteArray &bytes : {nested, crooked, open}) {
            const QString p = file(bytes, u"odd%1.rtf"_s.arg(++n));
            Document d(Document::Kind::Rich);
            QString error;
            QVERIFY(d.open(p, &error));
            QCOMPARE(d.lost(), QStringList{u"tables"_s});
            for (const QString &w : {u"out"_s, u"in"_s, u"end"_s}) QVERIFY2(d.text()->toPlainText().contains(w), qPrintable(w + u" in "_s + d.text()->toPlainText()));
            type(d, u"x"_s);
            d.autosave();
            QCOMPARE(get(p), bytes);
        }
    }
    void tableIsEditedAndSaved()
    {
        Document d(Document::Kind::Rich);
        QTextCursor c(d.text());
        c.insertText(u"above"_s);
        QTextTable *t = Rtf::insertTable(c, 2, 2);
        c.insertText(u"first"_s);
        t->cellAt(1, 1).firstCursorPosition().insertText(u"last"_s);
        t->insertRows(1, 1);
        t->insertColumns(1, 1);
        Rtf::evenColumns(t);
        t->mergeCells(0, 1, 1, 2);
        t->cellAt(1, 0).firstCursorPosition().insertText(u"new"_s);
        QTextCursor end(d.text());
        end.movePosition(QTextCursor::End);
        end.insertText(u"below"_s);
        const QString p = m_dir.path() + u"/table.rtf"_s;
        QCOMPARE(d.saveAs(p, {}), Saved::Ok);
        QVERIFY2(get(p).contains("\\clftsWidth2\\clwWidth1667") && get(p).contains("\\brdrw20"), get(p).constData());
        Document e(Document::Kind::Rich);
        QString error;
        QVERIFY(e.open(p, &error));
        QVERIFY(e.lost().isEmpty() && e.savesInPlace());
        QCOMPARE(cellsOf(tablesOf(*e.text()).first()), QStringList({u"first|"_s, u"new||"_s, u"||last"_s}));
        QCOMPARE(Rtf::plainText(e.text()).replace(QChar(0x2029), u'\n'), u"above\nfirst\t\nnew\t\t\n\t\tlast\nbelow"_s);
        // Undo takes the whole table back
        d.text()->undo();
        for (int i = 0; i < 12 && !tablesOf(*d.text()).isEmpty(); ++i) d.text()->undo();
        QCOMPARE(tablesOf(*d.text()).size(), 0);
        // and a row less is a row less in the file
        QTextCursor(e.text()).insertText(u"x"_s);
        tablesOf(*e.text()).first()->removeRows(0, 1);
        e.autosave();
        QCOMPARE(QString::fromLatin1(get(p)).count(u"\\row\n"_s), 2);
    }
    // ---- lists, tab stops, faces
    void listsSurvive()
    {
        const QByteArray cocoa = "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2822\n{\\fonttbl\\f0\\fswiss\\fcharset0 Helvetica;}\n"
            "{\\*\\listtable{\\list\\listtemplateid1\\listhybrid{\\listlevel\\levelnfc23\\levelnfcn23\\leveljc0\\leveljcn0\\levelfollow0\\levelstartat1\\levelspace360\\levelindent0{\\*\\levelmarker \\{hyphen\\}}{\\leveltext\\leveltemplateid1\\'01\\uc0\\u8259 ;}{\\levelnumbers;}\\fi-360\\li720\\lin720 }"
            "{\\listlevel\\levelnfc4\\levelnfcn4\\leveljc0\\leveljcn0\\levelfollow0\\levelstartat3\\levelspace360\\levelindent0{\\*\\levelmarker \\{lower-alpha\\})}{\\leveltext\\leveltemplateid2\\'02\\'01);}{\\levelnumbers\\'01;}\\fi-360\\li1440\\lin1440 }{\\listname ;}\\listid1}}\n"
            "{\\*\\listoverridetable{\\listoverride\\listid1\\listoverridecount0\\ls1}}\n"
            "\\pard\\tx220\\tx720\\tx1133\\pardeftab720\\li720\\fi-720\\pardirnatural\\partightenfactor0\n\\ls1\\ilvl0\\f0\\fs24 {\\listtext\\uc0\\u8259 \\tab}One\\\n"
            "\\pard\\tx940\\tx1440\\li1440\\fi-1440\\ls1\\ilvl1{\\listtext c)\\tab}in\\\n{\\listtext d)\\tab}in too\\\n"
            "\\pard\\tx220\\tx720\\li720\\fi-720\\ls1\\ilvl0{\\listtext\\uc0\\u8259 \\tab}Two\\\n\\pard\\tx940\\tx1440\\li1440\\fi-1440\\ls1\\ilvl1{\\listtext c)\\tab}again\\\n\\pard\\ql plain}";
        QTextDocument doc;
        const Rtf::Read r = Rtf::read(cocoa, &doc, 1);
        QVERIFY(r.ok);
        QVERIFY2(r.lost.isEmpty(), qPrintable(r.lost.join(u',')));
        QCOMPARE(Rtf::plainText(&doc).split(QChar(0x2029)), QStringList({u"\u2043 One"_s, u"\tc) in"_s, u"\td) in too"_s, u"\u2043 Two"_s, u"\tc) again"_s, u"plain"_s}));
        QCOMPARE(doc.firstBlock().text(), u"One"_s);
        QVERIFY(doc.firstBlock().textList() == doc.findBlockByNumber(3).textList());
        const QByteArray out = Rtf::write(&doc, 1);
        QVERIFY2(out.contains("\\tx220\\tx720\\tx1133") && out.contains("\\li720\\fi-720") && out.contains("\\u8259") && out.contains("\\levelstartat3"), out.constData());
        QTextDocument again;
        const Rtf::Read r2 = Rtf::read(out, &again, 1);
        QVERIFY(r2.ok && r2.lost.isEmpty());
        QCOMPARE(Rtf::outline(&again), Rtf::outline(&doc));
        QCOMPARE(Rtf::write(&again, 1), out);
    }
    void listsFromWord()
    {
        const auto word = [](const QByteArray &level, const QByteArray &over = "\\listoverridecount0") {
            return QByteArray("{\\rtf1\\ansi{\\fonttbl{\\f0 Calibri;}{\\f3\\fcharset2 Symbol;}}{\\*\\listtable{\\list\\listtemplateid5\\listhybrid{\\listlevel\\levelnfc" + level + "\\f3\\fbias0\\hres0\\chhres0 \\fi-360\\li720\\lin720 }{\\listname ;}\\listid77}}"
                "{\\*\\listoverridetable{\\listoverride\\listid77" + over + "\\ls1}}{\\listtext\\pard\\plain\\ltrpar \\f3 \\loch\\af3\\dbch\\af0 \\'b7\\tab}\\pard\\plain\\fi-360\\li720\\lin720\\ls1 item\\par\\pard end}");
        };
        QTextDocument doc;
        Rtf::Read r = Rtf::read(word("23\\levelnfcn23\\levelstartat1{\\leveltext\\'01\\u-3913 ?;}{\\levelnumbers;}"), &doc, 1);
        QVERIFY2(r.ok && r.lost.isEmpty(), qPrintable(r.lost.join(u',')));
        QCOMPARE(Rtf::plainText(&doc), u"\u2022 item\u2029end"_s);
        QVERIFY(Rtf::write(&doc, 1).contains("\\li720\\fi-360"));
        // what can't be kept is said, and no word of it goes
        for (const QByteArray &odd : QByteArrayList{word("23{\\leveltext\\'01\\u-3900 ?;}{\\levelnumbers;}"), word("22{\\leveltext\\'02\\'00.;}{\\levelnumbers\\'01;}"), word("0\\cf2{\\leveltext\\'02\\'00.;}{\\levelnumbers\\'01;}"),
                                      word("0{\\leveltext\\'02\\'00.;}{\\levelnumbers\\'01;}", "\\listoverridecount1{\\lfolevel\\listoverridestartat\\levelstartat4}"), QByteArray("{\\rtf1\\ansi {\\listtext *\\tab}\\ls9 item\\par}")}) {
            r = Rtf::read(odd, &doc, 1);
            QVERIFY(r.ok);
            QCOMPARE(r.lost, QStringList{u"lists"_s});
            QVERIFY(doc.toPlainText().contains(u"item"_s));
        }
    }
    void tabStopsAndFaces()
    {
        QTextDocument doc;
        const Rtf::Read r = Rtf::read("{\\rtf1\\ansi{\\fonttbl{\\f0 Helvetica-Light;}{\\f1 Somewhere-Else;}{\\f2 Arial-BoldMT;}}\\pard\\li400\\tx1000\\tqr\\tx3000\\tqc\\tx4000\\tqdec\\tx5000 \\f0 a\\tab\\i b\\i0\\f1 c\\f2\\b d}", &doc, 1);
        QVERIFY2(r.ok && r.lost.isEmpty(), qPrintable(r.lost.join(u',')));
        const QList<QTextOption::Tab> tabs = doc.firstBlock().blockFormat().tabPositions();
        QCOMPARE(tabs.size(), 4);
        QCOMPARE(tabs.at(0).position, 30.0);   // from the indent at 20
        QCOMPARE(tabs.at(1).type, QTextOption::RightTab);
        QCOMPARE(doc.firstBlock().begin().fragment().charFormat().fontWeight(), 300);
        const QByteArray out = Rtf::write(&doc, 1);
        QVERIFY2(out.contains("\\tx1000\\tqr\\tx3000\\tqc\\tx4000\\tqdec\\tx5000") && out.contains("Helvetica-Light;") && out.contains("Somewhere-Else;") && out.contains("Arial-BoldMT;"), out.constData());
        QTextDocument again;
        QVERIFY(Rtf::read(out, &again, 1).ok);
        QCOMPARE(Rtf::write(&again, 1), out);
        // a face chosen here
        QTextCursor c(&doc);
        c.select(QTextCursor::Document);
        QTextCharFormat f;
        f.setFontFamilies({u"Inter"_s});
        f.setFontWeight(500);
        f.setFontItalic(true);
        c.mergeCharFormat(f);
        QVERIFY(Rtf::write(&doc, 1).contains("Inter-MediumItalic;"));
        QCOMPARE(Rtf::face(u"Inter-MediumItalic"_s).weight, 500);
        QCOMPARE(Rtf::face(u"Coca-Cola"_s).family, u"Coca-Cola"_s);
    }
    void rtfNeverLosesPicturesSilently()
    {
        const QByteArray bytes = "{\\rtf1\\ansi before {\\pict\\pngblip 89504e47} after\\par\\trowd\\cell\\row}";
        const QString p = file(bytes, u"with.rtf"_s);
        Document d(Document::Kind::Rich);
        QString error;
        QVERIFY(d.open(p, &error));
        QCOMPARE(d.lost(), QStringList{u"tables"_s});   // the picture stays, even one that can't be drawn
        QVERIFY(!d.savesInPlace());
        type(d, u"x"_s);
        d.autosave();
        QCOMPARE(d.save(), Saved::WouldLose);
        QCOMPARE(get(p), bytes);
        QCOMPARE(Document::recoverable().size(), 1);
        const QString copy = p + u".copy.rtf"_s;
        QCOMPARE(d.saveAs(copy, {}), Saved::Ok);
        QCOMPARE(get(p), bytes);
        QVERIFY(d.savesInPlace());
    }
    void rtfDamaged_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("cut off") << QByteArray("{\\rtf1 {\\b text");
        QTest::newRow("too deep") << QByteArray("{\\rtf1 " + QByteArray(100000, '{'));
        QTest::newRow("lone brace") << QByteArray("{\\rtf1 {\\u-}\\'");
        QTest::newRow("bin") << QByteArray("{\\rtf1 \\bin2000000000 x}");
    }
    void rtfDamaged()
    {
        QFETCH(QByteArray, bytes);
        const QString p = file(bytes, u"bad.rtf"_s);
        Document d(Document::Kind::Rich);
        QString error;
        QVERIFY(!d.open(p, &error));
        QCOMPARE(get(p), bytes);
    }

    // ---- pictures in rich text: whatever the file has comes back byte for byte
    void picturesSurvive_data()
    {
        QTest::addColumn<QByteArray>("group");
        QTest::addColumn<int>("count");
        QByteArray png;
        QBuffer b(&png);
        QImage img(20, 10, QImage::Format_ARGB32);
        img.fill(QColor(200, 30, 30, 128));
        QVERIFY(img.save(&b, "PNG"));
        const QByteArray hex = png.toHex();
        QTest::newRow("png") << "{\\pict\\pngblip\\picw20\\pich10\\picwgoal400\\pichgoal200\n" + hex + "}" << 1;
        QTest::newRow("cropped, scaled, with properties") << "{\\pict{\\*\\picprop{\\sp{\\sn wzDescription}{\\sv A \\} red box}}}\\picscalex50\\picscaley50\\piccropl20\\pngblip\\picwgoal400\\pichgoal200 " + hex + "}" << 1;
        QTest::newRow("word: with the old programs' copy") << "{\\*\\shppict{\\pict\\pngblip\\picwgoal400\\pichgoal200 " + hex + "}}{\\nonshppict{\\pict\\wmetafile8\\picw10\\pich10 0100}}" << 1;
        QTest::newRow("binary, braces in it") << "{\\pict\\pngblip\\picwgoal400\\pichgoal200\\bin" + QByteArray::number(png.size() + 3) + ' ' + png + "}{\\}" << 1;
        QTest::newRow("a kind that can't be shown") << QByteArray("{\\pict\\wmetafile8\\picwgoal400\\pichgoal200 010009000003}") << 1;
        QTest::newRow("two, one after the other") << "{\\pict\\pngblip " + hex + "}{\\pict\\pngblip " + hex + "}" << 2;
    }
    void picturesSurvive()
    {
        QFETCH(QByteArray, group);
        QFETCH(int, count);
        QTextDocument doc;
        const Rtf::Read r = Rtf::read("{\\rtf1\\ansi Before " + group + " after}", &doc, 1);
        QVERIFY(r.ok);
        QVERIFY2(r.lost.isEmpty(), qPrintable(r.lost.join(u',')));
        QCOMPARE(Rtf::pictures(&doc).size(), count);
        QString text = doc.toPlainText();
        QVERIFY2(text.startsWith(u"Before"_s) && text.endsWith(u"after"_s), qPrintable(text));
        const QImage shown = doc.resource(QTextDocument::ImageResource, QUrl(Rtf::pictures(&doc).first())).value<QImage>();
        QVERIFY(!shown.isNull());
        const QByteArray out = Rtf::write(&doc, 1);
        QVERIFY(out.contains(group));
        QTextDocument again;
        QVERIFY(Rtf::read(out, &again, 1).ok);
        QCOMPARE(Rtf::pictures(&again), Rtf::pictures(&doc));
        QCOMPARE(Rtf::write(&again, 1), out);
        // copied and pasted, as the editor does it
        QTextDocument pasted;
        QTextCursor all(&doc);
        all.select(QTextCursor::Document);
        QTextCursor(&pasted).insertFragment(all.selection());
        QCOMPARE(Rtf::pictures(&pasted), Rtf::pictures(&doc));
    }
    void brokenPictures()
    {
        for (const QByteArray &rtf : {QByteArray("{\\rtf1 a{\\pict\\pngblip 8950"), QByteArray("{\\rtf1 a{\\pict\\pngblip\\bin99999999 x}}"), QByteArray("{\\rtf1 a{\\pict}b}"), QByteArray("{\\rtf1 a{\\pict\\pngblip zz\\picwgoal-5}b}")}) {
            QTextDocument doc;
            if (Rtf::read(rtf, &doc, 1).ok) QVERIFY(!Rtf::write(&doc, 1).isEmpty());
        }
        // a count below zero once sent the reader back over the same bytes for ever
        for (const QByteArray &n : {QByteArray("-4"), QByteArray("-9"), QByteArray("-2147483648"), QByteArray("0")}) {
            QTextDocument doc;
            QElapsedTimer t;
            t.start();
            (void)Rtf::read("{\\rtf1 a{\\pict\\pngblip\\bin" + n + " 8950}b}", &doc, 1);
            QVERIFY(t.elapsed() < 1000);
        }
        // what calls itself PNG and is a drawing that takes for ever isn't drawn
        QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' width='9' height='9'><defs><path id='a0' d='M0 0h9v9z'/>";
        for (int i = 1; i < 30; ++i) {
            const QByteArray use = "<use xlink:href='#a" + QByteArray::number(i - 1) + "'/>";
            svg += "<g id='a" + QByteArray::number(i) + "'>" + use + use + "</g>";
        }
        svg += "</defs><use xlink:href='#a29'/></svg>";
        QTextDocument doc;
        QElapsedTimer t;
        t.start();
        QVERIFY(Rtf::read("{\\rtf1 a{\\pict\\pngblip " + svg.toHex() + "}b}", &doc, 1).ok);
        QCOMPARE(Rtf::pictures(&doc).size(), 1);
        QVERIFY(!doc.resource(QTextDocument::ImageResource, QUrl(Rtf::pictures(&doc).first())).value<QImage>().isNull());   // the crossed box
        QVERIFY(Rtf::picture(svg, 400).name().isEmpty());
        QVERIFY(t.elapsed() < 2000);
        QVERIFY(Rtf::picture(QByteArray("not a picture"), 400).name().isEmpty());
    }

    // ---- renaming and moving from the title
    void moveKeepsTheFileAndTheEdits()
    {
        const QString p = file("one");
        ::setxattr(QFile::encodeName(p).constData(), "user.xdg.tags", "Red", 3, 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        const SafeSave::Stamp before = SafeSave::stamp(p);
        type(d, u" two"_s);
        const QString q = QFileInfo(p).path() + u"/other name.txt"_s;
        QCOMPARE(d.moveTo(q), Saved::Ok);
        QCOMPARE(d.path(), q);
        QCOMPARE(names(q), QStringList{u"other name.txt"_s});
        QCOMPARE(SafeSave::stamp(q), before);             // the same file, not a copy
        QVERIFY(d.edited());                               // and nothing was saved by the way
        QCOMPARE(get(q), QByteArray("one"));
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(q), QByteArray("one two"));
        char tag[8] = {};
        QCOMPARE(::getxattr(QFile::encodeName(q).constData(), "user.xdg.tags", tag, sizeof tag), 3);
        QVERIFY(!QFileInfo::exists(p));
        QDir().mkdir(QFileInfo(p).path() + u"/sub"_s);
        const QString r = QFileInfo(p).path() + u"/sub/other name.txt"_s;
        QCOMPARE(d.moveTo(r), Saved::Ok);
        QCOMPARE(get(r), QByteArray("one two"));
        QVERIFY(!QFileInfo::exists(q));
        QCOMPARE(d.moveTo(r), Saved::Ok);                  // where it is already
    }
    void moveNeverReplaces()
    {
        const QString p = file("mine");
        const QString dir = QFileInfo(p).path(), other = dir + u"/other.txt"_s;
        put(other, "theirs");
        QDir().mkdir(dir + u"/folder"_s);
        QVERIFY(QFile::link(u"nowhere"_s, dir + u"/dangling"_s));
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"!"_s);
        for (const QString &to : QStringList{other, dir + u"/folder"_s, dir + u"/dangling"_s, dir + u"/no such folder/x.txt"_s, dir + u'/' + QString(300, u'x')}) {
            QCOMPARE(d.moveTo(to), Saved::Failed);
            QVERIFY(!d.reason().isEmpty());
            QCOMPARE(d.path(), p);
            QVERIFY(d.edited());
        }
        QCOMPARE(get(other), QByteArray("theirs"));
        QCOMPARE(get(p), QByteArray("mine"));
        QCOMPARE(names(p).size(), 3);                      // QDir leaves the dangling link out
        QVERIFY(QFileInfo(dir + u"/dangling"_s).isSymLink());
        ::chmod(QFile::encodeName(dir).constData(), 0500);
        const Saved locked = d.moveTo(dir + u"/new.txt"_s);
        ::chmod(QFile::encodeName(dir).constData(), 0700);
        QCOMPARE(locked, Saved::Failed);
        QCOMPARE(get(p), QByteArray("mine"));
    }
    void moveOfAFileThatHasGoneOrChanged()
    {
        const QString p = file("one"), dir = QFileInfo(p).path();
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"!"_s);
        QVERIFY(QFile::rename(p, dir + u"/elsewhere.txt"_s));
        QCOMPARE(d.moveTo(dir + u"/new.txt"_s), Saved::Conflict);
        QCOMPARE(names(p), QStringList{u"elsewhere.txt"_s});
        QVERIFY(d.edited());
        // another program's version came: it moves, isn't written over, and saving still asks
        put(p, "theirs, longer");
        QCOMPARE(d.moveTo(dir + u"/new.txt"_s), Saved::Ok);
        QCOMPARE(d.save(), Saved::Conflict);
        QCOMPARE(get(dir + u"/new.txt"_s), QByteArray("theirs, longer"));
    }
    void moveOfALink()
    {
        const QString p = file("one"), dir = QFileInfo(p).path();
        QDir().mkdir(dir + u"/sub"_s);
        QVERIFY(::symlink("note.txt", QFile::encodeName(dir + u"/link.txt"_s).constData()) == 0);
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(dir + u"/link.txt"_s, &error));
        QCOMPARE(d.moveTo(dir + u"/sub/link.txt"_s), Saved::Failed);   // there it would lead nowhere
        QCOMPARE(d.moveTo(dir + u"/renamed.txt"_s), Saved::Ok);
        QVERIFY(QFileInfo(dir + u"/renamed.txt"_s).isSymLink());
        type(d, u"!"_s);
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), QByteArray("one!"));
    }
    void moveIsKnownToRecovery()
    {
        Document::setAutosaveInPlace(false);
        const QString p = file("one"), q = QFileInfo(p).path() + u"/new.txt"_s;
        Document d(Document::Kind::Plain);
        QString error;
        QVERIFY(d.open(p, &error));
        type(d, u"!"_s);
        d.autosave();
        QCOMPARE(d.moveTo(q), Saved::Ok);
        Document::setAutosaveInPlace(true);
        bool found = false;
        for (const QString &id : Document::recoverable()) {
            const std::unique_ptr<Document> r(Document::recover(id));
            found |= r && r->path() == q && r->text()->toPlainText() == u"one!";
        }
        QVERIFY(found);
        d.discardRecovery();
    }
};

QTEST_MAIN(TestDocument)
#include "tst_document.moc"
