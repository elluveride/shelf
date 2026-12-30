// Setup Assistant backend: first-login markers + autostart condition, keyd layout switching through pkexec,
// account pictures, and the NetworkManager (nmcli) plumbing behind the Wi-Fi page.
#include "networksetup.h"
#include "setupassistant.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestSetupAssistant : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;

    QString path(const QString &rel) const { return m_tmp.filePath(rel); }
    static void write(const QString &p, const QByteArray &data, bool exec = false)
    {
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(data);
        f.close();
        if (exec)
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
    }
    static QByteArray read(const QString &p)
    {
        QFile f(p);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        qputenv("XDG_DATA_HOME", path(QStringLiteral("data")).toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", path(QStringLiteral("config")).toLocal8Bit());
        qputenv("HOME", path(QStringLiteral("home")).toLocal8Bit());
        QDir().mkpath(path(QStringLiteral("home")));
        qputenv("SHELF_ASSETS", path(QStringLiteral("pack")).toLocal8Bit());
        qputenv("SHELF_OWN_ART", path(QStringLiteral("own")).toLocal8Bit());
        qputenv("SHELF_SYSTEM_AVATARS", path(QStringLiteral("no-system-avatars")).toLocal8Bit());   // isolate from /usr/share
        qputenv("SHELF_KEYD_CONF", path(QStringLiteral("etc/keyd/shelf.conf")).toLocal8Bit());
        qputenv("SHELF_KEYD_SHARE", path(QStringLiteral("share/keyd")).toLocal8Bit());
        qputenv("SHELF_KEYD_HELPER", path(QStringLiteral("lib/shelf-keyd-layout")).toLocal8Bit());
        write(path(QStringLiteral("share/keyd/base.conf")), "[ids]\n*\n# pc\n");
        write(path(QStringLiteral("share/keyd/mac-layout.conf")), "[ids]\n*\n# mac\n");
        write(path(QStringLiteral("lib/shelf-keyd-layout")), "#!/bin/sh\nexit 0\n", true);
        // pkexec stand-in: records its argv, then does what the real helper would do to the test tree
        write(path(QStringLiteral("bin/pkexec")),
              "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/pkexec.args\"\n"
              "[ -n \"$SHELF_KEYD_TEST_FAIL\" ] && { echo 'Not authorized' >&2; exit 127; }\n"
              "case \"$2\" in pc) cp \"$SHELF_KEYD_SHARE/base.conf\" \"$SHELF_KEYD_CONF\" ;;\n"
              "  mac) cp \"$SHELF_KEYD_SHARE/mac-layout.conf\" \"$SHELF_KEYD_CONF\" ;;\n"
              "  off) rm -f \"$SHELF_KEYD_CONF\" ;;\n"
              "  fail) exit 126 ;;\nesac\n",
              true);
        qputenv("SHELF_PKEXEC", path(QStringLiteral("bin/pkexec")).toLocal8Bit());
        QDir().mkpath(path(QStringLiteral("etc/keyd")));
    }

    // ---- first-login markers and the autostart condition
    void autostartCondition()
    {
        const QString dir = path(QStringLiteral("markers"));
        QDir().mkpath(dir);
        QString why;
        QVERIFY(!SetupAssistant::shouldAutostart(dir, true, &why));                 // nothing pending
        QVERIFY(why.contains(QStringLiteral("pending")));
        write(dir + QStringLiteral("/setup-assistant.pending"), "");
        QVERIFY(SetupAssistant::shouldAutostart(dir, true, &why));
        QVERIFY(!SetupAssistant::shouldAutostart(dir, false, &why));                // not a Shelf session
        QVERIFY(why.contains(QStringLiteral("Shelf session")));
        write(dir + QStringLiteral("/setup-assistant.done"), "");
        QVERIFY(!SetupAssistant::shouldAutostart(dir, true, &why));                 // done wins over pending
        QVERIFY(why.contains(QStringLiteral("done")));
    }
    void finishSwapsMarkers()
    {
        const QString dir = path(QStringLiteral("data/shelf"));
        QCOMPARE(SetupAssistant::dataDir(), dir);
        write(dir + QStringLiteral("/setup-assistant.pending"), "");
        SetupAssistant sa;
        QSignalSpy finished(&sa, &SetupAssistant::finished);
        QVERIFY(sa.finish());
        QVERIFY(!QFile::exists(dir + QStringLiteral("/setup-assistant.pending")));
        QVERIFY(QFile::exists(dir + QStringLiteral("/setup-assistant.done")));
        QCOMPARE(finished.count(), 1);
        QVERIFY(!SetupAssistant::shouldAutostart(dir, true));
    }

    // ---- keyboard (keyd) layout
    void layoutValidation()
    {
        for (const char *ok : {"pc", "mac", "off"})
            QVERIFY(SetupAssistant::validLayout(QString::fromLatin1(ok)));
        for (const char *bad : {"", "PC", "pc ", "mac;rm -rf /", "../base", "custom", "--help"})
            QVERIFY2(!SetupAssistant::validLayout(QString::fromLatin1(bad)), bad);
    }
    void detectLayout()
    {
        const QString conf = path(QStringLiteral("etc/keyd/shelf.conf")), share = path(QStringLiteral("share/keyd"));
        QFile::remove(conf);
        QCOMPARE(SetupAssistant::detectLayout(conf, share), QStringLiteral("off"));
        QFile::copy(share + QStringLiteral("/base.conf"), conf);
        QCOMPARE(SetupAssistant::detectLayout(conf, share), QStringLiteral("pc"));
        QFile::remove(conf);
        QFile::copy(share + QStringLiteral("/mac-layout.conf"), conf);
        QCOMPARE(SetupAssistant::detectLayout(conf, share), QStringLiteral("mac"));
        write(conf, "[ids]\n*\n# edited by hand\n");
        QCOMPARE(SetupAssistant::detectLayout(conf, share), QStringLiteral("custom"));
        QFile::remove(conf);
    }
    void setKeyboardRunsHelperThroughPkexec()
    {
        SetupAssistant sa;
        QVERIFY(sa.canChangeKeyboard());
        QCOMPARE(sa.keyboardLayout(), QStringLiteral("off"));
        QCOMPARE(sa.keyboardCommand(QStringLiteral("mac")),
                 QStringLiteral("pkexec %1 mac").arg(path(QStringLiteral("lib/shelf-keyd-layout"))));
        QSignalSpy changed(&sa, &SetupAssistant::keyboardChanged);
        QVERIFY(sa.setKeyboard(QStringLiteral("mac")));
        QVERIFY(sa.keyboardBusy());
        QTRY_VERIFY(!sa.keyboardBusy());
        QCOMPARE(read(path(QStringLiteral("bin/pkexec.args"))),
                 (path(QStringLiteral("lib/shelf-keyd-layout")) + QStringLiteral("\nmac\n")).toLocal8Bit());
        QCOMPARE(sa.keyboardLayout(), QStringLiteral("mac"));
        QCOMPARE(sa.keyboardError(), QString());
        QVERIFY(changed.count() >= 2);
        QVERIFY(sa.setKeyboard(QStringLiteral("off")));
        QTRY_COMPARE(sa.keyboardLayout(), QStringLiteral("off"));
    }
    void setKeyboardRejectsAndReportsFailure()
    {
        SetupAssistant sa;
        QFile::remove(path(QStringLiteral("bin/pkexec.args")));
        QVERIFY(!sa.setKeyboard(QStringLiteral("evil; reboot")));
        QVERIFY(!sa.keyboardBusy());
        QVERIFY(!QFile::exists(path(QStringLiteral("bin/pkexec.args"))));   // never reached pkexec
        // a pkexec failure (dismissed / not authorised) leaves the layout and shows an error
        qputenv("SHELF_KEYD_TEST_FAIL", "1");
        QVERIFY(sa.setKeyboard(QStringLiteral("pc")));
        QTRY_VERIFY(!sa.keyboardBusy());
        qunsetenv("SHELF_KEYD_TEST_FAIL");
        QVERIFY(!sa.keyboardError().isEmpty());
        QCOMPARE(sa.keyboardLayout(), QStringLiteral("off"));
    }
    void noPkexecMeansCommandOnly()
    {
        qputenv("SHELF_PKEXEC", path(QStringLiteral("bin/missing-pkexec")).toLocal8Bit());
        SetupAssistant sa;
        QVERIFY(!sa.canChangeKeyboard());
        QVERIFY(!sa.setKeyboard(QStringLiteral("pc")));
        QVERIFY(sa.keyboardError().contains(sa.keyboardCommand(QStringLiteral("pc"))));
        qputenv("SHELF_PKEXEC", path(QStringLiteral("bin/pkexec")).toLocal8Bit());
    }

    // ---- account picture
    void systemAvatarsOnlyAsFallback()
    {
        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::green);
        QDir().mkpath(path(QStringLiteral("system-avatars")));
        QVERIFY(img.save(path(QStringLiteral("system-avatars/Konqi.png"))));
        qputenv("SHELF_SYSTEM_AVATARS", path(QStringLiteral("system-avatars")).toLocal8Bit());
        SetupAssistant sa;
        QVariantList pics = sa.userPictures();   // no Mac pictures yet: Plasma's
        QCOMPARE(pics.size(), 1);
        QCOMPARE(pics[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Konqi"));
        QDir().mkpath(path(QStringLiteral("home/apple-assets/user-pictures")));
        QVERIFY(img.save(path(QStringLiteral("home/apple-assets/user-pictures/Owl.png"))));
        pics = sa.userPictures();                // Mac pictures present: only those
        QCOMPARE(pics.size(), 1);
        QCOMPARE(pics[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Owl"));
        QVERIFY(QFile::remove(path(QStringLiteral("home/apple-assets/user-pictures/Owl.png"))));
        write(path(QStringLiteral("own/pictures/Kite.svg")), "<svg xmlns='http://www.w3.org/2000/svg' width='9' height='9'/>");
        pics = sa.userPictures();                // packages without Apple's files: Shelf's own, not Plasma's
        QCOMPARE(pics.size(), 1);
        QCOMPARE(pics[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Kite"));
        QVERIFY(QFile::remove(path(QStringLiteral("own/pictures/Kite.svg"))));
        qputenv("SHELF_SYSTEM_AVATARS", path(QStringLiteral("no-system-avatars")).toLocal8Bit());
    }
    void userPicturesFromPack()
    {
        QImage img(300, 200, QImage::Format_RGB32);
        img.fill(Qt::red);
        QDir().mkpath(path(QStringLiteral("pack/user-pictures/set")));
        QVERIFY(img.save(path(QStringLiteral("pack/user-pictures/set/Zebra.png"))));
        img.fill(Qt::blue);
        QVERIFY(img.save(path(QStringLiteral("pack/user-pictures/Apple.png"))));
        write(path(QStringLiteral("pack/user-pictures/SOURCES.md")), "notes");
        SetupAssistant sa;
        const QVariantList pics = sa.userPictures();
        QCOMPARE(pics.size(), 2);
        QCOMPARE(pics[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Apple"));
        QCOMPARE(pics[1].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Zebra"));
    }
    void setUserPictureWritesFaceFiles()
    {
        SetupAssistant sa;
        QSignalSpy changed(&sa, &SetupAssistant::pictureChanged);
        write(path(QStringLiteral("home/.face")), "owner's old picture");
        QVERIFY(sa.setUserPicture(QUrl::fromLocalFile(path(QStringLiteral("pack/user-pictures/set/Zebra.png")))));
        for (const char *f : {"home/.face.icon", "home/.face"}) {
            QImage out(path(QString::fromLatin1(f)));
            QVERIFY2(!out.isNull(), f);
            QCOMPARE(out.width(), out.height());            // square, as SDDM and KDE expect
            QCOMPARE(out.pixelColor(out.width() / 2, out.height() / 2), QColor(Qt::red));
        }
        QCOMPARE(sa.userPicture(), QUrl::fromLocalFile(path(QStringLiteral("home/.face.icon"))));
        QCOMPARE(changed.count(), 1);
        // the file Shelf didn't create was backed up first
        const QStringList backups = QDir(path(QStringLiteral("data/shelf/backup"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        QCOMPARE(backups.size(), 1);
        QCOMPARE(read(path(QStringLiteral("data/shelf/backup/")) + backups[0] + QStringLiteral("/.face")), QByteArray("owner's old picture"));
        QVERIFY(!sa.setUserPicture(QUrl::fromLocalFile(path(QStringLiteral("nope.png")))));
    }

    // ---- NetworkManager
    void terseSplit()
    {
        QCOMPARE(NetworkSetup::splitTerse(QStringLiteral("*:My\\:Net:80:WPA2")),
                 (QStringList{QStringLiteral("*"), QStringLiteral("My:Net"), QStringLiteral("80"), QStringLiteral("WPA2")}));
        QCOMPARE(NetworkSetup::splitTerse(QStringLiteral(" :back\\\\slash::")),
                 (QStringList{QStringLiteral(" "), QStringLiteral("back\\slash"), QString(), QString()}));
    }
    void parseDevices()
    {
        auto d = NetworkSetup::parseDevices(QStringLiteral("enp0s3:ethernet:connected\nwlan0:wifi:disconnected\nlo:loopback:connected (externally)\n"));
        QVERIFY(d.value(QStringLiteral("wired")).toBool());
        QVERIFY(d.value(QStringLiteral("wifi")).toBool());
        d = NetworkSetup::parseDevices(QStringLiteral("enp0s3:ethernet:unavailable\n"));
        QVERIFY(!d.value(QStringLiteral("wired")).toBool());
        QVERIFY(!d.value(QStringLiteral("wifi")).toBool());
    }
    void parseWifiList()
    {
        const QVariantList l = NetworkSetup::parseWifiList(QStringLiteral(
            " :Cafe:40:\n"
            " :Home\\:5G:70:WPA2\n"
            "*:Home\\:5G:60:WPA2\n"     // same SSID from a second AP: one row, active, strongest signal
            " ::90:WPA2\n"              // hidden network: skipped
            " :Office:85:WPA1 WPA2 802.1X\n"));
        QCOMPARE(l.size(), 3);
        const QVariantMap first = l[0].toMap();
        QCOMPARE(first.value(QStringLiteral("ssid")).toString(), QStringLiteral("Home:5G"));
        QVERIFY(first.value(QStringLiteral("active")).toBool());
        QCOMPARE(first.value(QStringLiteral("signal")).toInt(), 70);
        QVERIFY(first.value(QStringLiteral("secure")).toBool());
        QCOMPARE(l[1].toMap().value(QStringLiteral("ssid")).toString(), QStringLiteral("Office"));
        QVERIFY(l[1].toMap().value(QStringLiteral("enterprise")).toBool());
        QCOMPARE(l[2].toMap().value(QStringLiteral("ssid")).toString(), QStringLiteral("Cafe"));
        QVERIFY(!l[2].toMap().value(QStringLiteral("secure")).toBool());
    }
    void nmcliProcess()
    {
        // nmcli stand-in: canned output, logs every call
        write(path(QStringLiteral("bin/nmcli")),
              "#!/bin/sh\necho \"$*\" >> \"$(dirname \"$0\")/nmcli.log\"\n"
              "case \"$*\" in\n"
              "  *'-f DEVICE,TYPE,STATE dev'*) printf 'eth0:ethernet:connected\\nwlan0:wifi:disconnected\\n' ;;\n"
              "  *'dev wifi list'*) printf ' :Home:70:WPA2\\n :Cafe:40:\\n' ;;\n"
              "  *'wifi connect Home password secret'*) echo 'Device successfully activated' ;;\n"
              "  *'wifi connect'*) echo 'Error: Secrets were required, but not provided.' >&2; exit 4 ;;\n"
              "esac\n",
              true);
        qputenv("SHELF_NMCLI", path(QStringLiteral("bin/nmcli")).toLocal8Bit());
        NetworkSetup net;
        QVERIFY(net.available());
        net.refresh();
        QTRY_COMPARE(net.networks().size(), 2);
        QVERIFY(net.wired());
        QVERIFY(net.hasWifi());
        QSignalSpy done(&net, &NetworkSetup::connectFinished);
        net.connectTo(QStringLiteral("Home"), QStringLiteral("secret"));
        QVERIFY(net.busy());
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done[0][0].toBool(), true);
        net.connectTo(QStringLiteral("Cafe"), QString());
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(done[1][0].toBool(), false);
        QVERIFY(net.error().contains(QStringLiteral("Secrets were required")));
        qunsetenv("SHELF_NMCLI");
    }
    void noNetworkManager()
    {
        qputenv("SHELF_NMCLI", path(QStringLiteral("bin/no-nmcli")).toLocal8Bit());
        NetworkSetup net;
        QVERIFY(!net.available());
        net.refresh();
        QVERIFY(net.networks().isEmpty());
        qunsetenv("SHELF_NMCLI");
    }
};

QTEST_GUILESS_MAIN(TestSetupAssistant)
#include "tst_setupassistant.moc"
