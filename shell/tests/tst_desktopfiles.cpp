#include "desktopfiles.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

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

private Q_SLOTS:
    void foldersAndNames()
    {
        QTemporaryDir t;
        DesktopFiles d(t.path(), nullptr);
        const QString a = d.newFolder(), b = d.newFolder();
        QVERIFY(QFileInfo(a).isDir());
        QVERIFY(a != b && QFileInfo(b).isDir());
        QVERIFY(d.rename(a, u"Track"_s));
        QVERIFY(!QFileInfo::exists(a));
        QVERIFY(!d.rename(b, u"Track"_s));   // taken
        QVERIFY(!d.rename(b, u"x/y"_s));
        QVERIFY(!d.rename(b, u" "_s));
        QVERIFY(QFileInfo::exists(b));
    }
    void dropsNeverReplace()
    {
        QTemporaryDir t, src;
        DesktopFiles d(t.path(), nullptr);
        QSignalSpy done(&d, &DesktopFiles::brought);
        const auto url = [&](const char *n) { return QUrl::fromLocalFile(src.filePath(QString::fromLatin1(n))).toString(); };
        touch(src.filePath(u"-odd name.txt"_s));
        touch(src.filePath(u"keep.txt"_s), "new");
        touch(t.filePath(u"keep.txt"_s), "old");
        d.bring({url("-odd name.txt"), url("keep.txt")}, false);
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(QFile::exists(t.filePath(u"-odd name.txt"_s)));
        QVERIFY(!QFile::exists(src.filePath(u"-odd name.txt"_s)));
        QCOMPARE(read(t.filePath(u"keep.txt"_s)), QByteArray("old"));
        QCOMPARE(read(src.filePath(u"keep.txt"_s)), QByteArray("new"));   // nothing lost
        touch(src.filePath(u"copy.txt"_s));
        d.bring({url("copy.txt")}, true);
        QTRY_COMPARE(done.count(), 2);
        QVERIFY(QFile::exists(src.filePath(u"copy.txt"_s)) && QFile::exists(t.filePath(u"copy.txt"_s)));
    }
    void nothingToDo()
    {
        QTemporaryDir t;
        touch(t.filePath(u"a"_s));
        QVERIFY(DesktopFiles::bringCommand({QUrl::fromLocalFile(t.filePath(u"a"_s)).toString()}, false, t.path()).isEmpty());
        QVERIFY(DesktopFiles::bringCommand({QUrl::fromLocalFile(t.path()).toString()}, false, t.path()).isEmpty());
        QVERIFY(DesktopFiles::bringCommand({u"https://example.com/a"_s}, false, t.path()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDesktopFiles)
#include "tst_desktopfiles.moc"
