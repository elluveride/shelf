// "About <app>": the parsers behind the panel's version, developer and licence, and which facts belong to which app.
#include "appinfo.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestAppInfo : public QObject
{
    Q_OBJECT
    static void write(const QString &path, const QByteArray &body)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(body);
    }
private Q_SLOTS:
    void versions()
    {
        QCOMPARE(AppInfo::displayVersion(u"1:2.52-1"_s), u"2.52"_s);
        QCOMPARE(AppInfo::displayVersion(u"44.11.2-1.1"_s), u"44.11.2"_s);
        QCOMPARE(AppInfo::displayVersion(u"0.1.0.r915.4059de2-1"_s), u"0.1.0 (r915.4059de2)"_s);
        QCOMPARE(AppInfo::displayVersion(u"0.8.39.5d8e7a4-1"_s), u"0.8.39 (5d8e7a4)"_s);
        QCOMPARE(AppInfo::displayVersion(u"1.0.0.1234567-1"_s), u"1.0.0 (1234567)"_s);
        QCOMPARE(AppInfo::displayVersion(u"26.12.0.1-1"_s), u"26.12.0.1"_s);   // another app's fourth number
        QCOMPARE(AppInfo::displayVersion({}), QString());
    }
    void pacman()
    {
        const auto f = AppInfo::parsePacman(u"Name            : kate\nVersion         : 26.12.0-1\nLicenses        : GPL-2.0-or-later  LGPL-2.0-only\n"
                                            "Depends On      : foo  bar: baz\n"_s);
        QCOMPARE(f.version, u"26.12.0"_s);
        QCOMPARE(f.license, u"GPL-2.0-or-later LGPL-2.0-only"_s);
        QVERIFY(AppInfo::parsePacman(u"Version : 1-1\nLicenses : custom:private\n"_s).license.isEmpty());
    }
    void flatpak()
    {
        const auto f = AppInfo::parseFlatpak(u"\nZen - Stay focused\n\n            ID: app.zen_browser.zen\n       Version: 1.25.1b\n"
                                             "       License: MPL-2.0\n       Runtime: org.freedesktop.Platform/x86_64/25.08\n"_s);
        QCOMPARE(f.version, u"1.25.1b"_s);
        QCOMPARE(f.license, u"MPL-2.0"_s);
    }
    void metainfo()
    {
        const auto f = AppInfo::parseMetainfo("<?xml version='1.0'?><component><id>x</id><developer id='org.x'><name>X Team</name>"
                                              "<name xml:lang='de'>X-Mannschaft</name></developer><project_license>MIT</project_license>"
                                              "<releases><release version='9.9'/></releases></component>");
        QCOMPARE(f.developer, u"X Team"_s);
        QCOMPARE(f.license, u"MIT"_s);
        QVERIFY(f.version.isEmpty());   // the newest release upstream isn't what is installed
        QCOMPARE(AppInfo::parseMetainfo("<component><developer_name>Old Style</developer_name></component>").developer, u"Old Style"_s);
        QCOMPARE(AppInfo::parseMetainfo("not xml"), AppInfo::Facts{});
    }
    void flatpakMetainfoPath()
    {
        QTemporaryDir d;
        const QString base = QDir(d.path()).canonicalPath() + u"/app/x/active"_s;
        write(base + u"/export/share/applications/org.x.X.desktop"_s, "[Desktop Entry]\nName=X\n");
        QVERIFY(AppInfo::metainfoCandidates(base + u"/export/share/applications/org.x.X.desktop"_s)
                    .contains(base + u"/files/share/metainfo/org.x.X.metainfo.xml"_s));
        QVERIFY(AppInfo::metainfoCandidates({}).isEmpty());
    }
    void showShelfApp()
    {
        AppInfo a;
        QSignalSpy shown(&a, &AppInfo::shown);
        a.show(u"org.shelf.calculator"_s, {}, u"Calculator"_s, u"calculator"_s);
        QVERIFY(a.isOpen());
        QCOMPARE(shown.size(), 1);
        QCOMPARE(a.name(), u"Calculator"_s);
        QCOMPARE(a.version(), QStringLiteral(SHELF_VERSION));
        QVERIFY(a.copyright().contains(u"\u00a9"_s));
        // an unknown app right after it inherits nothing
        a.show(u"com.example.nothing"_s, {}, u"Nothing"_s, u"x"_s);
        QVERIFY(a.version().isEmpty() && a.copyright().isEmpty() && a.developer().isEmpty());
        a.close();
        QVERIFY(!a.isOpen());
    }
    void showAppImage()
    {
        QTemporaryDir d;
        const QString file = d.filePath(u"share/applications/tool.desktop"_s);
        write(file, "[Desktop Entry]\nName=Tool\nExec=/nonexistent/tool\nX-AppImage-Version=3.2.1\n[Desktop Action a]\nX-AppImage-Version=9\n");
        write(d.filePath(u"share/metainfo/tool.metainfo.xml"_s), "<component><developer><name>Tool Co</name></developer></component>");
        AppInfo a;
        a.show(u"tool"_s, file, u"Tool"_s, u"tool"_s);
        QCOMPARE(a.version(), u"3.2.1"_s);
        QCOMPARE(a.developer(), u"Tool Co"_s);
        QVERIFY(a.copyright().isEmpty());
    }
};

QTEST_MAIN(TestAppInfo)
#include "tst_appinfo.moc"
