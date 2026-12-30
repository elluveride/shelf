// what the shell answers for GTK 4's window buttons
#include "portalsettings.h"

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
};

QTEST_GUILESS_MAIN(TestPortalSettings)
#include "tst_portalsettings.moc"
