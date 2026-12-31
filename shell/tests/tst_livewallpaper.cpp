// Wallpaper Engine: the wallpapers in the Steam folders, and the player's life (a script stands in for it).
#include "enginewallpapers.h"
#include "livewallpaper.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
namespace engine = shelf::engine;

class TestLiveWallpaper : public QObject
{
    Q_OBJECT
    QTemporaryDir m_home;
    static void write(const QString &file, const QByteArray &text, bool run = false)
    {
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text);
        if (run)
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    void player(const QByteArray &body) { write(m_home.filePath(u"bin/linux-wallpaperengine"_s), QByteArray("#!/bin/sh\necho \"$@\" >> \"$HOME/calls\"\n" + body), true); }
    int calls()
    {
        QFile f(m_home.filePath(u"calls"_s));
        return f.open(QIODevice::ReadOnly) ? int(f.readAll().count('\n')) : 0;
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString h = m_home.path();
        qputenv("HOME", h.toUtf8());
        qputenv("XDG_CACHE_HOME", (h + u"/cache"_s).toUtf8());
        qputenv("XDG_RUNTIME_DIR", (h + u"/run"_s).toUtf8());
        QDir().mkpath(h + u"/run"_s);
        QFile::setPermissions(h + u"/run"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("PATH", QByteArray(h.toUtf8() + "/bin:" + qgetenv("PATH")));
        qunsetenv("SHELF_SAFE_MODE");
        const QString apps = h + u"/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps"_s, shop = apps + u"/workshop/content/431960/"_s;
        write(apps + u"/libraryfolders.vdf"_s, QByteArray("\"0\" { \"path\" \"" + h.toUtf8() + "/disk two\" }"));
        QDir().mkpath(apps + u"/common/wallpaper_engine/assets"_s);
        write(shop + u"111/project.json"_s, "\xEF\xBB\xBF{\"type\":\"Scene\",\"title\":\"Rain\",\"preview\":\"preview.gif\"}");
        write(shop + u"111/preview.gif"_s, "GIF");
        write(shop + u"222/project.json"_s, "{\"type\":\"application\",\"title\":\"Game\"}");
        write(shop + u"333/project.json"_s, "{\"title\":\"A preset\",\"dependency\":\"111\"}");
        write(shop + u"444/project.json"_s, "{\"type\":\"web\",\"title\":\"Out\",\"preview\":\"../111/preview.gif\"}");
        write(h + u"/disk two/steamapps/workshop/content/431960/555/project.json"_s, "{\"type\":\"video\",\"title\":\"Beach\"}");
        write(apps + u"/common/wallpaper_engine/projects/defaultprojects/deep space/project.json"_s, "{\"type\":\"scene\",\"title\":\"Deep Space\"}");
    }
    void findsWallpapers()
    {
        const engine::Library lib = engine::library();
        QStringList titles;
        for (const auto &w : lib.wallpapers)
            titles << w.title;
        QCOMPARE(titles, (QStringList{u"Beach"_s, u"Deep Space"_s, u"Out"_s, u"Rain"_s}));
        QCOMPARE(lib.windowsOnly, 1);
        QVERIFY(lib.steam && lib.assets.endsWith(u"wallpaper_engine/assets"));
        QVERIFY(engine::find(u"wpe-111"_s).still.toLocalFile().endsWith(u"111/preview.gif"));
        QVERIFY(engine::find(u"wpe-444"_s).still.isEmpty());   // a preview outside its folder
        QCOMPARE(engine::find(u"wpe-deep space"_s).type, u"scene"_s);
        for (const QString &bad : {u"wpe-"_s, u"wpe-.."_s, u"wpe-../111"_s, u"wpe-222"_s, u"golden-gate"_s})
            QVERIFY2(!engine::find(bad).isValid(), qPrintable(bad));
    }
    void argumentsPerDisplay()
    {
        const QStringList a = LiveWallpaper::arguments(u"/w"_s, u"/assets"_s, {u"DP-1"_s, u"HDMI-A-1"_s}, 30, false, false, u"/s.png"_s);
        QCOMPARE(a.count(u"--screen-root"_s), 2);
        QVERIFY(a.contains(u"--silent"_s) && a.contains(u"--no-audio-processing"_s));
        QCOMPARE(a.at(a.indexOf(u"--fps"_s) + 1), u"30"_s);
        QVERIFY(!LiveWallpaper::arguments(u"/w"_s, {}, {u"DP-1"_s}, 30, true, true, u"/s.png"_s).contains(u"--silent"_s));
    }
    void showsOnceItDraws()
    {
        QImage frame(64, 40, QImage::Format_RGB32);
        frame.fill(Qt::red);
        QVERIFY(frame.save(m_home.filePath(u"frame.png"_s)));
        player("sleep 0.4\ncp \"$HOME/frame.png\" \"$XDG_RUNTIME_DIR/shelf-live-wallpaper.png\"\nexec sleep 60\n");
        LiveWallpaper w;
        QSignalSpy still(&w, &LiveWallpaper::stillChanged);
        w.play(u"wpe-111"_s, {u"DP-1"_s}, 30, false, false);
        QTest::qWait(700);
        QVERIFY(!w.showing());   // started, but nothing drawn
        QTRY_VERIFY_WITH_TIMEOUT(w.showing(), 5000);
        QCOMPARE(still.count(), 1);
        QVERIFY(engine::find(u"wpe-111"_s).still.toLocalFile().endsWith(u"wpe-111.jpg"));
        w.play(u"wpe-111"_s, {u"DP-1"_s}, 30, false, false);   // nothing new
        QVERIFY(w.showing());
        w.play(u"golden-gate"_s, {u"DP-1"_s}, 30, false, false);
        QVERIFY(!w.showing());
        QTest::qWait(1000);
        QCOMPARE(calls(), 1);
    }
    void givesUpAndSaysWhy()
    {
        QFile::remove(m_home.filePath(u"calls"_s));
        player("echo no driver\nexit 1\n");
        LiveWallpaper w;
        w.play(u"wpe-555"_s, {u"DP-1"_s}, 30, false, false);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(engine::problemFile(u"wpe-555"_s)), 15000);
        QTest::qWait(300);
        QCOMPARE(calls(), LiveWallpaper::kTries);
        QFile f(engine::problemFile(u"wpe-555"_s));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("no driver"));
        QVERIFY(!w.showing());
    }
    void notInSafeMode()
    {
        QFile::remove(m_home.filePath(u"calls"_s));
        qputenv("SHELF_SAFE_MODE", "1");
        LiveWallpaper w;
        w.play(u"wpe-111"_s, {u"DP-1"_s}, 30, false, false);
        QTest::qWait(900);
        QCOMPARE(calls(), 0);
        qunsetenv("SHELF_SAFE_MODE");
    }
};
QTEST_MAIN(TestLiveWallpaper)
#include "tst_livewallpaper.moc"
