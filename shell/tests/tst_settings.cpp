// Dock pin persistence (IDEA.md 5.2 done-criteria: pins persist).
#include "settings.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestSettings : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void pins()
    {
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("shell.conf"));
        {
            ShellSettings s(f, nullptr);
            QCOMPARE(s.dockPins(), ShellSettings::defaultPins());
            QSignalSpy spy(&s, &ShellSettings::dockPinsChanged);
            s.pin(QStringLiteral("org.kde.kate"));
            QCOMPARE(s.dockPins().last(), QStringLiteral("org.kde.kate"));
            s.pin(QStringLiteral("org.kde.kate"));                     // no duplicates
            QCOMPARE(s.dockPins().count(QStringLiteral("org.kde.kate")), 1);
            s.unpin(QStringLiteral("org.shelf.finder"));               // Finder can't leave the Dock
            QCOMPARE(s.dockPins().first(), QStringLiteral("org.shelf.finder"));
            s.movePin(QStringLiteral("org.kde.kate"), 0);              // and stays first
            QCOMPARE(s.dockPins().at(1), QStringLiteral("org.kde.kate"));
            s.unpin(QStringLiteral("apps"));
            QVERIFY(!s.isPinned(QStringLiteral("apps")));
            QVERIFY(spy.count() >= 3);
        }
        ShellSettings again(f, nullptr);                                // persisted across instances
        QCOMPARE(again.dockPins().at(1), QStringLiteral("org.kde.kate"));
        QCOMPARE(again.appearance(), QStringLiteral("dark"));          // Shelf's default appearance
        QCOMPARE(again.iconStyle(), QStringLiteral("default"));        // macOS default: icons unchanged in Dark Mode
        again.setIconStyle(QStringLiteral("dark-auto"));
        QCOMPARE(ShellSettings(f, nullptr).iconStyle(), QStringLiteral("dark-auto"));
        again.setIconStyle(QStringLiteral("bogus"));
        QCOMPARE(again.iconStyle(), QStringLiteral("default"));
        QVERIFY(!again.isPinned(QStringLiteral("apps")));
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
