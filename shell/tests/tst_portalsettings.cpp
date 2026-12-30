// what the shell answers for GTK 4's window buttons
#include "portalsettings.h"

#include <QDBusPendingReply>
#include <QDBusServer>
#include <QDir>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPortalSettings : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void layout()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"settings.ini"_s), group = u"org.gnome.desktop.wm.preferences"_s;
        const QStringList gtk{u"org.gnome.*"_s, u"org.freedesktop.appearance"_s};   // what GTK 4 asks for
        QVERIFY(PortalSettings::settings(gtk, file).isEmpty());                      // no file: no answer
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Other]\ngtk-decoration-layout=no\n[Settings]\ngtk-font-name=X 11\ngtk-decoration-layout = close,minimize,maximize:\n");
        f.close();
        const PortalSettingsMap want{{group, {{u"button-layout"_s, u"close,minimize,maximize:"_s}}}};
        for (const QStringList &asked : {gtk, QStringList{}, QStringList{QString()}, QStringList{group}})
            QCOMPARE(PortalSettings::settings(asked, file), want);
        for (const QStringList &asked : {QStringList{u"org.freedesktop.appearance"_s}, QStringList{u"org.gnome.desktop.interface"_s}, QStringList{u"org.kde.*"_s}})
            QVERIFY(PortalSettings::settings(asked, file).isEmpty());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Settings]\ngtk-font-name=X 11\n");
        f.close();
        QVERIFY(PortalSettings::settings(gtk, file).isEmpty());
    }

    // Over D-Bus, as xdg-desktop-portal asks: Qt refuses a method when it doesn't know the name of its output type, and says so only
    // in the journal. Two ends of a socket, without a bus.
    void answersOverDBus()
    {
        QTemporaryDir dir;
        const QByteArray before = qgetenv("XDG_CONFIG_HOME");
        const auto restore = qScopeGuard([&] { before.isNull() ? qunsetenv("XDG_CONFIG_HOME") : qputenv("XDG_CONFIG_HOME", before); });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QVERIFY(QDir(dir.path()).mkdir(u"gtk-4.0"_s));
        QFile f(dir.filePath(u"gtk-4.0/settings.ini"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Settings]\ngtk-decoration-layout=close,minimize,maximize:\n");
        f.close();

        QObject root;
        new PortalSettings(&root);
        QDBusServer server(u"unix:dir="_s + dir.path());
        QVERIFY2(server.isConnected(), qPrintable(server.lastError().message()));
        bool there = false;
        connect(&server, &QDBusServer::newConnection, this, [&](QDBusConnection c) { there = c.registerObject(u"/portal"_s, &root, QDBusConnection::ExportAdaptors); });
        QDBusConnection client = QDBusConnection::connectToPeer(server.address(), u"client"_s);
        QTRY_VERIFY(there);

        const QString group = u"org.gnome.desktop.wm.preferences"_s;
        QDBusMessage ask = QDBusMessage::createMethodCall({}, u"/portal"_s, u"org.freedesktop.impl.portal.Settings"_s, u"ReadAll"_s);
        ask << QStringList{u"org.gnome.*"_s};
        QDBusPendingReply<PortalSettingsMap> all = client.asyncCall(ask, 5000);
        QTRY_VERIFY(all.isFinished());
        QVERIFY2(all.isValid(), qPrintable(all.error().message()));
        QCOMPARE(all.reply().signature(), u"a{sa{sv}}"_s);
        QCOMPARE(all.value().value(group).value(u"button-layout"_s).toString(), u"close,minimize,maximize:"_s);

        ask = QDBusMessage::createMethodCall({}, u"/portal"_s, u"org.freedesktop.impl.portal.Settings"_s, u"Read"_s);
        ask << group << u"button-layout"_s;
        QDBusPendingReply<QDBusVariant> one = client.asyncCall(ask, 5000);
        QTRY_VERIFY(one.isFinished());
        QVERIFY2(one.isValid(), qPrintable(one.error().message()));
        QCOMPARE(one.value().variant().toString(), u"close,minimize,maximize:"_s);
        QDBusConnection::disconnectFromPeer(u"client"_s);
    }
};

QTEST_GUILESS_MAIN(TestPortalSettings)
#include "tst_portalsettings.moc"
