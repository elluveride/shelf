// System Settings backend: the parsers behind General > About, and the wallpaper list behind Wallpaper.
#include "assetpaths.h"
#include "systeminfo.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class TestSystemInfo : public QObject
{
    Q_OBJECT
    static void touch(const QString &p)
    {
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
private Q_SLOTS:
    void vendorNames()
    {
        QCOMPARE(SystemInfo::shortVendor(QStringLiteral("Gigabyte Technology Co., Ltd.")), QStringLiteral("Gigabyte"));
        QCOMPARE(SystemInfo::shortVendor(QStringLiteral("ASUSTeK COMPUTER INC.")), QStringLiteral("ASUSTeK"));
        QCOMPARE(SystemInfo::shortVendor(QStringLiteral("Micro-Star International Co., Ltd.")), QStringLiteral("Micro-Star"));
        QCOMPARE(SystemInfo::shortVendor(QStringLiteral("LENOVO")), QStringLiteral("LENOVO"));
        QCOMPARE(SystemInfo::shortVendor(QStringLiteral("Dell Inc.")), QStringLiteral("Dell"));
        QCOMPARE(SystemInfo::shortVendor(QStringLiteral("Limited")), QStringLiteral("Limited"));
    }
    void osRelease()
    {
        const QString arch = QStringLiteral("NAME=\"Arch Linux\"\nPRETTY_NAME=\"Arch Linux\"\nID=arch\nBUILD_ID=rolling\n");
        QCOMPARE(SystemInfo::parseOsRelease(arch, QStringLiteral("NAME")), QStringLiteral("Arch Linux"));
        QCOMPARE(SystemInfo::parseOsRelease(arch, QStringLiteral("BUILD_ID")), QStringLiteral("rolling"));
        QCOMPARE(SystemInfo::parseOsRelease(arch, QStringLiteral("ID")), QStringLiteral("arch"));   // not ID_LIKE etc.
        QCOMPARE(SystemInfo::parseOsRelease(arch, QStringLiteral("VERSION")), QString());
        QCOMPARE(SystemInfo::parseOsRelease(QStringLiteral("VERSION='24.04 LTS'"), QStringLiteral("VERSION")), QStringLiteral("24.04 LTS"));
    }
    void cpu()
    {
        QString info;
        for (int i = 0; i < 12; ++i)
            info += QStringLiteral("processor\t: %1\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 5 5600X 6-Core Processor\n\n").arg(i);
        QCOMPARE(SystemInfo::parseCpuModel(info), QStringLiteral("AMD Ryzen 5 5600X 6-Core Processor (12 threads)"));
        QCOMPARE(SystemInfo::parseCpuModel(QStringLiteral("processor : 0\nmodel name : Intel(R) Core(TM)  i7-9700K CPU @ 3.60GHz\n")),
                 QStringLiteral("Intel Core i7-9700K CPU @ 3.60GHz"));
        QCOMPARE(SystemInfo::parseCpuModel(QString()), QString());
    }
    void memory()
    {
        const qint64 b = SystemInfo::parseMemTotal(QStringLiteral("MemTotal:       32768292 kB\nMemFree:  100 kB\n"));
        QCOMPARE(b, qint64(32768292) * 1024);
        QCOMPARE(SystemInfo::formatMemory(b), QStringLiteral("32 GB"));
        QCOMPARE(SystemInfo::formatMemory(qint64(16302440) * 1024), QStringLiteral("16 GB"));   // firmware-reserved RAM rounds up
        QCOMPARE(SystemInfo::formatMemory(0), QString());
        QCOMPARE(SystemInfo::formatBytes(494380000000), QStringLiteral("494.4 GB"));
        QCOMPARE(SystemInfo::formatBytes(16000000000), QStringLiteral("16 GB"));
        QCOMPARE(SystemInfo::formatBytes(1500000), QStringLiteral("1.5 MB"));
        QCOMPARE(SystemInfo::formatBytes(12), QStringLiteral("12 bytes"));
    }
    void graphics()
    {
        const QString lspci = QStringLiteral(
            "00:00.0 \"Host bridge\" \"Advanced Micro Devices, Inc. [AMD]\" \"Starship/Matisse Root Complex\" \"\" \"\"\n"
            "01:00.0 \"VGA compatible controller\" \"NVIDIA Corporation\" \"GA106 [GeForce RTX 3060 Lite Hash Rate]\" -ra1 \"Gigabyte\" \"Device 4074\"\n");
        QCOMPARE(SystemInfo::parseGraphics(lspci), QStringLiteral("NVIDIA GeForce RTX 3060 Lite Hash Rate"));
        QCOMPARE(SystemInfo::parseGraphics(QStringLiteral("00:02.0 \"3D controller\" \"Microsoft Corporation\" \"Basic Render Driver\"")),
                 QStringLiteral("Microsoft Basic Render Driver"));
        QCOMPARE(SystemInfo::parseGraphics(QStringLiteral("garbage")), QString());
    }
    void timeZone()
    {
        QCOMPARE(SystemInfo::zoneFromLocaltimeLink(QStringLiteral("../usr/share/zoneinfo/America/Denver")), QStringLiteral("America/Denver"));
        QCOMPARE(SystemInfo::zoneFromLocaltimeLink(QString()), QString());
    }
    void titlebarDoubleClick()
    {
        // ShelfKit's WindowDragArea follows kwinrc [Windows] TitlebarDoubleClickCommand: user file first, then defaults
        QTemporaryDir home, sys;
        qputenv("XDG_CONFIG_HOME", home.path().toLocal8Bit());
        qputenv("XDG_CONFIG_DIRS", sys.path().toLocal8Bit());
        const AssetPaths paths;
        QCOMPARE(paths.titlebarDoubleClick(), QStringLiteral("zoom"));   // KWin's default
        auto write = [](const QString &file, const char *text) {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        write(sys.filePath(QStringLiteral("kwinrc")), "[Windows]\nTitlebarDoubleClickCommand=Nothing\n");
        QCOMPARE(paths.titlebarDoubleClick(), QStringLiteral("none"));
        write(home.filePath(QStringLiteral("kwinrc")), "[Plugins]\nx=1\n[Windows]\nTitlebarDoubleClickCommand=Minimize\n");
        QCOMPARE(paths.titlebarDoubleClick(), QStringLiteral("minimize"));
        write(home.filePath(QStringLiteral("kwinrc")), "[Windows]\nTitlebarDoubleClickCommand=Shade\n");
        QCOMPARE(paths.titlebarDoubleClick(), QStringLiteral("zoom"));
    }

    void wallpapers()
    {
        QTemporaryDir pack, ph;
        touch(pack.filePath(QStringLiteral("wallpapers/golden-gate-bridge-night/golden-gate-bridge-night.png")));
        touch(pack.filePath(QStringLiteral("wallpapers/sequoia/sequoia-1.png")));
        touch(pack.filePath(QStringLiteral("wallpapers/sequoia/sequoia-2.png")));
        QDir().mkpath(pack.filePath(QStringLiteral("wallpapers/empty")));
        touch(ph.filePath(QStringLiteral("wallpapers/golden-gate-placeholder-light.png")));
        touch(ph.filePath(QStringLiteral("wallpapers/golden-gate-placeholder-dark.png")));
        qputenv("SHELF_ASSETS", pack.path().toLocal8Bit());
        qputenv("SHELF_PLACEHOLDERS", ph.path().toLocal8Bit());
        qputenv("SHELF_OWN_ART", "/none");
        const AssetPaths paths;
        const QVariantList list = paths.wallpapers();
        QCOMPARE(list.size(), 3);   // placeholder Golden Gate first, then the pack sets by title; empty dirs skipped
        const QVariantMap gg = list[0].toMap(), night = list[1].toMap(), seq = list[2].toMap();
        QCOMPARE(gg.value(QStringLiteral("name")).toString(), QStringLiteral("golden-gate"));
        QVERIFY(gg.value(QStringLiteral("dynamic")).toBool());
        QVERIFY(gg.value(QStringLiteral("dark")).toUrl().toLocalFile().endsWith(u"placeholder-dark.png"));
        QCOMPARE(night.value(QStringLiteral("title")).toString(), QStringLiteral("Golden Gate Bridge Night"));
        QVERIFY(!night.value(QStringLiteral("dynamic")).toBool());
        QVERIFY(seq.value(QStringLiteral("dynamic")).toBool());
        QVERIFY(seq.value(QStringLiteral("light")).toUrl().toLocalFile().endsWith(u"sequoia-1.png"));
        QVERIFY(seq.value(QStringLiteral("dark")).toUrl().toLocalFile().endsWith(u"sequoia-2.png"));
        // the shell resolves the chosen name the same way
        QCOMPARE(paths.wallpaper(QStringLiteral("sequoia"), true), seq.value(QStringLiteral("dark")).toUrl());

        // packages without Apple's files bring their own: before the placeholders, never beside a pack's default
        QTemporaryDir own;
        for (const char *n : {"clay-light", "clay-dark", "tide-light", "tide-dark"})
            touch(own.filePath(QStringLiteral("wallpapers/%1.jpg").arg(QLatin1String(n))));
        touch(own.filePath(QStringLiteral("sounds/chime.wav")));
        qputenv("SHELF_OWN_ART", own.path().toLocal8Bit());
        const QVariantList mine = paths.wallpapers();
        QCOMPARE(mine.size(), 4);
        QCOMPARE(mine[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("golden-gate"));   // the default's name
        QCOMPARE(mine[0].toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Tide"));
        QVERIFY(paths.wallpaper(QStringLiteral("golden-gate"), true).toLocalFile().endsWith(u"tide-dark.jpg"));
        QVERIFY(paths.wallpaper(QStringLiteral("clay"), false).toLocalFile().endsWith(u"clay-light.jpg"));
        QVERIFY(paths.sound(QStringLiteral("chime")).toLocalFile().startsWith(own.path()));
        touch(pack.filePath(QStringLiteral("wallpapers/golden-gate/golden-gate.png")));
        QCOMPARE(paths.wallpapers().size(), 3);
    }
};

QTEST_GUILESS_MAIN(TestSystemInfo)
#include "tst_systeminfo.moc"
