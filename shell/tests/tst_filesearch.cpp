#include "filesearch.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestFileSearch : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void ranksLikeSpotlight()
    {
        const QString home = u"/home/u"_s;
        // what `baloosearch6 --scope filename wallpaper` returned on the owner's box (Baloo's own order)
        const QStringList hits = {
            u"/home/u/yay/src/gopath/pkg/mod/github.com/x/testdata/trisquel-wallpapers"_s,
            u"/home/u/shelf/packaging/arch/shelf/src/build/bin/ShelfSettings/WallpaperPane.qml"_s,
            u"/home/u/shelf/apps/settings/qml/panes/WallpaperPane.qml"_s,
            u"/home/u/Pictures/Wallpapers"_s,
            u"/home/u/.cache/shelf/wallpaper.png"_s,
            u"/home/u/Documents/my wallpaper ideas.txt"_s,
        };
        const QStringList r = FileSearch::rank(hits, u"wallpaper"_s, home, 4);
        QCOMPARE(r.value(0), u"/home/u/Pictures/Wallpapers"_s);               // name starts with it, user folder
        QCOMPARE(r.value(1), u"/home/u/Documents/my wallpaper ideas.txt"_s);  // word match in a user folder
        QCOMPARE(r.value(2), u"/home/u/shelf/apps/settings/qml/panes/WallpaperPane.qml"_s);
        QVERIFY(!r.contains(u"/home/u/.cache/shelf/wallpaper.png"_s));       // hidden trees never show
        QVERIFY(r.indexOf(hits[1]) < 0 || r.indexOf(hits[1]) > 2);            // build output after the source
    }
    void exactNameWins()
    {
        const QString home = u"/home/u"_s;
        QVERIFY(FileSearch::score(u"/home/u/splits.txt"_s, u"splits"_s, home)
                > FileSearch::score(u"/home/u/Documents/splitscreen-notes.txt"_s, u"splits"_s, home));
        QVERIFY(FileSearch::score(u"/etc/passwd"_s, u"passwd"_s, home) < 0);   // outside home: not ours to show
        QVERIFY(FileSearch::score(u"/home/u/a.txt"_s, u""_s, home) < 0);
    }
    // "JPEG image · 3.4 MB · Yesterday, 6:27 PM · Downloads"
    void rowDetail()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath(u"Downloads"_s);
        const QString path = dir.filePath(u"Downloads/notes.txt"_s);
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadWrite) && f.write(QByteArray(3400, 'x')) == 3400 && f.flush());
        const QDateTime when(QDate(2026, 12, 22), QTime(18, 27));
        QVERIFY(f.setFileTime(when, QFileDevice::FileModificationTime));
        f.close();
        const QVariantMap r = FileSearch::row(path, dir.path(), QDateTime(QDate(2026, 12, 23), QTime(9, 0)));
        QVERIFY2(r[u"detail"_s].toString().endsWith(u" \u00b7 3 KB \u00b7 Yesterday, 6:27 PM"_s), qPrintable(r[u"detail"_s].toString()));
        QCOMPARE(r[u"where"_s], u"Downloads"_s);
        QVERIFY(FileSearch::row(path, dir.path(), when.addDays(9))[u"detail"_s].toString().endsWith(u"12/22/26, 6:27 PM"_s));
        const QVariantMap folder = FileSearch::row(dir.filePath(u"Downloads"_s), dir.path(), when);
        QVERIFY(folder[u"detail"_s].toString().startsWith(u"Folder \u00b7 "_s) && folder[u"where"_s] == u"Home"_s);
    }
};

QTEST_GUILESS_MAIN(TestFileSearch)
#include "tst_filesearch.moc"
