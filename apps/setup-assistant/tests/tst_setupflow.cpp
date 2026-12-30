// Setup Assistant UI flow, offscreen: steps through every page of the real Main.qml with stand-ins for nmcli and
// pkexec, clicks the controls, and checks that each page wrote the same shell.conf keys System Settings uses (in a
// temp XDG_CONFIG_HOME), that the account picture landed in ~/.face.icon, and that Get Started swaps
// setup-assistant.pending for setup-assistant.done and quits.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest/quicktest.h>

#include "providers.h"

Q_IMPORT_QML_PLUGIN(ShelfSetupPlugin)

static QStringList g_qmlProblems;
static void captureMessages(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    if (type != QtDebugMsg && type != QtInfoMsg
        && (msg.contains(QStringLiteral(".qml")) || msg.contains(QStringLiteral("ReferenceError"))
            || msg.contains(QStringLiteral("TypeError")) || msg.contains(QStringLiteral("Unable to assign"))))
        g_qmlProblems << msg;
    fprintf(stderr, "%s\n", qPrintable(msg));
}

class TestSetupFlow : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;
    QQmlApplicationEngine *m_engine = nullptr;
    QQuickWindow *m_win = nullptr;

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
    static void image(const QString &p, QColor c, QSize s = QSize(64, 40))
    {
        QDir().mkpath(QFileInfo(p).absolutePath());
        QImage img(s, QImage::Format_RGB32);
        img.fill(c);
        QVERIFY(img.save(p));
    }
    QVariant conf(const QString &key) const
    {
        QSettings s(path(QStringLiteral("config/shelf/shell.conf")), QSettings::IniFormat);
        return s.value(key);
    }
    static QQuickItem *find(QQuickItem *root, const QString &name)
    {
        if (!root || !root->isVisible())
            return nullptr;
        if (root->objectName() == name)
            return root;
        const auto kids = root->childItems();
        for (QQuickItem *c : kids)
            if (QQuickItem *hit = find(c, name))
                return hit;
        return nullptr;
    }
    QQuickItem *item(const QString &name) const { return find(m_win->contentItem(), name); }
    void click(const QString &name, QPointF at = QPointF(-1, -1))
    {
        QQuickItem *it = nullptr;
        QTRY_VERIFY2((it = item(name)), qPrintable(QStringLiteral("no visible item ") + name));
        // positioners (Column/Row/Flow) lay out at polish time: map to the scene only after it ran
        QVERIFY(QQuickTest::qWaitForPolish(m_win));
        const QPointF local = at.x() < 0 ? QPointF(it->width() / 2, it->height() / 2) : at;
        QTest::mousePress(m_win, Qt::LeftButton, {}, it->mapToScene(local).toPoint(), 20);
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, it->mapToScene(local).toPoint(), 60);
        QCoreApplication::processEvents();
    }
    QString page() const { return m_win->property("pageId").toString(); }
    void next(const QString &expect)
    {
        click(QStringLiteral("continueButton"));
        QTRY_COMPARE(page(), expect);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        qInstallMessageHandler(captureMessages);
        qputenv("XDG_DATA_HOME", path(QStringLiteral("data")).toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", path(QStringLiteral("config")).toLocal8Bit());
        qputenv("HOME", path(QStringLiteral("home")).toLocal8Bit());
        QDir().mkpath(path(QStringLiteral("home")));
        qputenv("SHELF_ASSETS", path(QStringLiteral("pack")).toLocal8Bit());
        qputenv("SHELF_OWN_ART", path(QStringLiteral("own")).toLocal8Bit());
        qputenv("SHELF_SYSTEM_AVATARS", path(QStringLiteral("no-system-avatars")).toLocal8Bit());   // isolate from /usr/share
        qputenv("SHELF_PLACEHOLDERS", path(QStringLiteral("placeholders")).toLocal8Bit());
        write(path(QStringLiteral("pack/manifest.toml")), "");
        image(path(QStringLiteral("pack/wallpapers/golden-gate/golden-gate-1.png")), Qt::yellow);
        image(path(QStringLiteral("pack/wallpapers/golden-gate/golden-gate-2.png")), Qt::darkBlue);
        image(path(QStringLiteral("pack/wallpapers/aurora/aurora.png")), Qt::green);
        image(path(QStringLiteral("pack/user-pictures/Owl.png")), Qt::red, QSize(80, 80));
        image(path(QStringLiteral("pack/user-pictures/Earth.png")), Qt::blue, QSize(80, 80));
        // keyd: shared layouts + the pkexec stand-in that "installs" them
        qputenv("SHELF_KEYD_CONF", path(QStringLiteral("etc/keyd/shelf.conf")).toLocal8Bit());
        qputenv("SHELF_KEYD_SHARE", path(QStringLiteral("share/keyd")).toLocal8Bit());
        qputenv("SHELF_KEYD_HELPER", path(QStringLiteral("lib/shelf-keyd-layout")).toLocal8Bit());
        write(path(QStringLiteral("share/keyd/base.conf")), "# pc\n");
        write(path(QStringLiteral("share/keyd/mac-layout.conf")), "# mac\n");
        write(path(QStringLiteral("etc/keyd/shelf.conf")), "# pc\n");
        write(path(QStringLiteral("lib/shelf-keyd-layout")), "#!/bin/sh\n", true);
        write(path(QStringLiteral("bin/pkexec")),
              "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/pkexec.args\"\n"
              "case \"$2\" in pc) cp \"$SHELF_KEYD_SHARE/base.conf\" \"$SHELF_KEYD_CONF\" ;;\n"
              "  mac) cp \"$SHELF_KEYD_SHARE/mac-layout.conf\" \"$SHELF_KEYD_CONF\" ;;\n"
              "  off) rm -f \"$SHELF_KEYD_CONF\" ;;\nesac\n",
              true);
        qputenv("SHELF_PKEXEC", path(QStringLiteral("bin/pkexec")).toLocal8Bit());
        write(path(QStringLiteral("bin/nmcli")),
              "#!/bin/sh\necho \"$*\" >> \"$(dirname \"$0\")/nmcli.log\"\n"
              "case \"$*\" in\n"
              "  *'-f DEVICE,TYPE,STATE dev'*) printf 'eth0:ethernet:connected\\nwlan0:wifi:disconnected\\n' ;;\n"
              "  *'dev wifi list'*) printf ' :Home:70:WPA2\\n :Cafe:40:\\n' ;;\n"
              "  *'wifi connect'*) echo 'Device successfully activated' ;;\n"
              "esac\n",
              true);
        qputenv("SHELF_NMCLI", path(QStringLiteral("bin/nmcli")).toLocal8Bit());
        write(path(QStringLiteral("data/shelf/setup-assistant.pending")), "");

        m_engine = new QQmlApplicationEngine(this);
        ShelfKit::registerImageProviders(m_engine);
        m_engine->loadFromModule(QStringLiteral("ShelfSetup"), QStringLiteral("Main"));
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
        QVERIFY(m_win);
        QVERIFY(QTest::qWaitForWindowExposed(m_win));
        m_win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_win));
    }

    void walkThroughEveryPage()
    {
        QCOMPARE(page(), QStringLiteral("welcome"));
        QVERIFY(!item(QStringLiteral("backButton")));   // nothing to go back to
        next(QStringLiteral("wifi"));

        // Wi-Fi: wired link reported, networks listed, joining one sends the password to nmcli
        QTRY_VERIFY(item(QStringLiteral("wiredStatus")));
        click(QStringLiteral("network-Home"));
        QQuickItem *field = nullptr;
        QTRY_VERIFY((field = item(QStringLiteral("wifiPassword"))));
        field->forceActiveFocus();
        for (char c : QByteArrayLiteral("secret"))
            QTest::keyClick(m_win, c);
        QCOMPARE(field->property("text").toString(), QStringLiteral("secret"));
        click(QStringLiteral("joinButton"));
        QTRY_VERIFY(QFile(path(QStringLiteral("bin/nmcli.log"))).size() > 0);
        QTRY_VERIFY([this] {
            QFile f(path(QStringLiteral("bin/nmcli.log")));
            return f.open(QIODevice::ReadOnly) && f.readAll().contains("dev wifi connect Home password secret");
        }());
        next(QStringLiteral("appearance"));

        click(QStringLiteral("appearance-light"));
        QTRY_COMPARE(conf(QStringLiteral("Appearance/mode")).toString(), QStringLiteral("light"));
        click(QStringLiteral("appearance-auto"));
        QTRY_COMPARE(conf(QStringLiteral("Appearance/mode")).toString(), QStringLiteral("auto"));
        // Back works and keeps the choice
        click(QStringLiteral("backButton"));
        QTRY_COMPARE(page(), QStringLiteral("wifi"));
        next(QStringLiteral("appearance"));
        click(QStringLiteral("appearance-light"));
        QTRY_COMPARE(conf(QStringLiteral("Appearance/mode")).toString(), QStringLiteral("light"));
        next(QStringLiteral("accent"));

        click(QStringLiteral("accent-purple"));
        QTRY_COMPARE(conf(QStringLiteral("Appearance/accent")).toString(), QStringLiteral("purple"));
        QVERIFY(item(QStringLiteral("highlightRow")));
        QVERIFY(item(QStringLiteral("highlightRow"))->isEnabled());
        next(QStringLiteral("wallpaper"));

        click(QStringLiteral("wallpaper-aurora"));
        QTRY_COMPARE(conf(QStringLiteral("Desktop/wallpaper")).toString(), QStringLiteral("aurora"));
        next(QStringLiteral("dock"));

        QQuickItem *size = nullptr;
        QTRY_VERIFY((size = item(QStringLiteral("dockSizeSlider"))));
        click(QStringLiteral("dockSizeSlider"), QPointF(size->width() - 1, 8));
        QTRY_VERIFY(conf(QStringLiteral("Dock/size")).toInt() > 0);
        QQuickItem *mag = item(QStringLiteral("dockMagnificationSlider"));
        QVERIFY(mag);
        click(QStringLiteral("dockMagnificationSlider"), QPointF(mag->width() - 1, 8));
        QTRY_COMPARE(conf(QStringLiteral("Dock/magnification")).toBool(), true);
        QVERIFY(conf(QStringLiteral("Dock/magnifiedSize")).toInt() > 0);
        next(QStringLiteral("keyboard"));

        QTRY_VERIFY(item(QStringLiteral("keyboard-pc")));
        click(QStringLiteral("keyboard-mac"));
        QTRY_VERIFY(QFile::exists(path(QStringLiteral("bin/pkexec.args"))));
        QFile args(path(QStringLiteral("bin/pkexec.args")));
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(args.readAll(), (path(QStringLiteral("lib/shelf-keyd-layout")) + QStringLiteral("\nmac\n")).toLocal8Bit());
        QTRY_VERIFY(QFile(path(QStringLiteral("etc/keyd/shelf.conf"))).size() == 6);   // "# mac\n"
        next(QStringLiteral("picture"));

        click(QStringLiteral("picture-Owl"));
        QTRY_VERIFY(QFile::exists(path(QStringLiteral("home/.face.icon"))));
        QVERIFY(QFile::exists(path(QStringLiteral("home/.face"))));
        QCOMPARE(QImage(path(QStringLiteral("home/.face.icon"))).pixelColor(10, 10), QColor(Qt::red));
        next(QStringLiteral("done"));

        // Get Started: markers swapped, app quits
        QSignalSpy quit(m_engine, &QQmlEngine::quit);
        QVERIFY(QFile::exists(path(QStringLiteral("data/shelf/setup-assistant.pending"))));
        click(QStringLiteral("continueButton"));
        QTRY_COMPARE(quit.count(), 1);
        QVERIFY(!QFile::exists(path(QStringLiteral("data/shelf/setup-assistant.pending"))));
        QVERIFY(QFile::exists(path(QStringLiteral("data/shelf/setup-assistant.done"))));

        // everything System Settings reads is still the value chosen here
        QCOMPARE(conf(QStringLiteral("Appearance/mode")).toString(), QStringLiteral("light"));
        QCOMPARE(conf(QStringLiteral("Appearance/accent")).toString(), QStringLiteral("purple"));
        QCOMPARE(conf(QStringLiteral("Desktop/wallpaper")).toString(), QStringLiteral("aurora"));
    }

    void noQmlErrors()
    {
        QVERIFY2(g_qmlProblems.isEmpty(), qPrintable(g_qmlProblems.join(QLatin1Char('\n'))));
    }
};

QTEST_MAIN(TestSetupFlow)
#include "tst_setupflow.moc"
