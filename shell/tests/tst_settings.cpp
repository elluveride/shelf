// Dock pin persistence (IDEA.md 5.2 done-criteria: pins persist).
#include "settings.h"

#include <QFile>
#include <QSettings>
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

    void appearanceAndNewKeys()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QSignalSpy spy(&s, &ShellSettings::changed);
        s.setAppearance(QStringLiteral("auto"));
        QCOMPARE(s.appearance(), QStringLiteral("auto"));
        s.setAppearance(QStringLiteral("auto"));                        // no change, no signal
        QCOMPARE(spy.count(), 1);
        s.setAppearance(QStringLiteral("sepia"));
        QCOMPARE(s.appearance(), QStringLiteral("dark"));
        QVERIFY(ShellSettings::darkAt(QStringLiteral("dark"), QTime(12, 0)));
        QVERIFY(!ShellSettings::darkAt(QStringLiteral("light"), QTime(23, 0)));
        QVERIFY(!ShellSettings::darkAt(QStringLiteral("auto"), QTime(12, 0)));
        QVERIFY(!ShellSettings::darkAt(QStringLiteral("auto"), QTime(7, 0)));
        QVERIFY(ShellSettings::darkAt(QStringLiteral("auto"), QTime(19, 0)));
        QVERIFY(ShellSettings::darkAt(QStringLiteral("auto"), QTime(3, 30)));

        QCOMPARE(s.accentColor(), QStringLiteral("multicolor"));        // macOS default
        s.setAccentColor(QStringLiteral("graphite"));
        QCOMPARE(s.accentColor(), QStringLiteral("graphite"));
        s.setAccentColor(QStringLiteral("chartreuse"));
        QCOMPARE(s.accentColor(), QStringLiteral("multicolor"));
        QCOMPARE(s.glassOpacity(), -1.0);                                 // unset: Tokens keeps its default
        s.setGlassOpacity(1.7);
        QCOMPARE(s.glassOpacity(), 1.0);
        s.setGlassOpacity(0.333333);
        QCOMPARE(s.glassOpacity(), 0.33);
        QCOMPARE(s.dockSize(), 0);
        s.setDockSize(64);
        s.setDockMagnifiedSize(-3);
        QCOMPARE(s.dockSize(), 64);
        QCOMPARE(s.dockMagnifiedSize(), 0);
        QCOMPARE(s.wallpaper(), QStringLiteral("golden-gate"));
        s.setWallpaper(QStringLiteral("../../etc"));                      // names only, never paths
        QCOMPARE(s.wallpaper(), QStringLiteral("golden-gate"));
        s.setWallpaper(QStringLiteral("golden-gate-bridge-night"));
        QCOMPARE(s.wallpaper(), QStringLiteral("golden-gate-bridge-night"));
        QCOMPARE(s.wallpaperVariant(), QStringLiteral("auto"));
        s.setWallpaperVariant(QStringLiteral("light"));
        QCOMPARE(s.wallpaperVariant(), QStringLiteral("light"));
    }

    void lockScreenPreferences()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QCOMPARE(s.property("lockScreenClockVisible").toBool(), true);
        QCOMPARE(s.property("lockScreenClockWeight").toString(), QStringLiteral("light"));
        QCOMPARE(s.property("lockScreenMessageEnabled").toBool(), false);
        QCOMPARE(s.property("lockScreenMessage").toString(), QString());
        QVERIFY(s.setProperty("lockScreenClockVisible", false));
        QVERIFY(s.setProperty("lockScreenClockWeight", QStringLiteral("bold")));
        QVERIFY(s.setProperty("lockScreenMessageEnabled", true));
        QVERIFY(s.setProperty("lockScreenMessage", QStringLiteral("Please call Tanner")));
        QCOMPARE(s.property("lockScreenClockVisible").toBool(), false);
        QCOMPARE(s.property("lockScreenClockWeight").toString(), QStringLiteral("bold"));
        QCOMPARE(s.property("lockScreenMessageEnabled").toBool(), true);
        QCOMPARE(s.property("lockScreenMessage").toString(), QStringLiteral("Please call Tanner"));

        ShellSettings reloaded(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QCOMPARE(reloaded.property("lockScreenClockVisible").toBool(), false);
        QCOMPARE(reloaded.property("lockScreenClockWeight").toString(), QStringLiteral("bold"));
        QCOMPARE(reloaded.property("lockScreenMessageEnabled").toBool(), true);
        QCOMPARE(reloaded.property("lockScreenMessage").toString(), QStringLiteral("Please call Tanner"));
        s.setProperty("lockScreenMessage", QString(140, QLatin1Char('x')));
        QCOMPARE(s.property("lockScreenMessage").toString().size(), 120);
    }

    void accessibilityAndFocus()
    {
        // Settings > Accessibility / Focus / Menu Bar / Spotlight keys: defaults, persistence, live DND schedule
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("shell.conf"));
        ShellSettings s(f, nullptr);
        QVERIFY(!s.reduceMotion() && !s.reduceTransparency() && !s.increaseContrast());
        QVERIFY(!s.doNotDisturb() && !s.focusScheduleEnabled() && !s.doNotDisturbActive());
        QCOMPARE(s.focusScheduleFrom(), QStringLiteral("22:00"));
        QCOMPARE(s.focusScheduleTo(), QStringLiteral("07:00"));
        QVERIFY(s.menuBarHidden().isEmpty() && s.spotlightDisabled().isEmpty());
        QVERIFY(s.controlGallerySuggestions());
        QSignalSpy spy(&s, &ShellSettings::changed);
        s.setReduceMotion(true);
        s.setIncreaseContrast(true);
        s.setDoNotDisturb(true);
        QVERIFY(s.doNotDisturbActive());
        s.setMenuBarShown(QStringLiteral("wifi"), false);
        s.setMenuBarShown(QStringLiteral("wifi"), false);   // no duplicates
        QVERIFY(s.menuBarOrder().isEmpty());
        s.setMenuBarOrder({QStringLiteral("wifi"), QStringLiteral("tray:a, b"), QStringLiteral("battery")});
        s.setSpotlightResultsShown(QStringLiteral("calculator"), false);
        s.setFocusScheduleFrom(QStringLiteral("bogus"));      // rejected
        s.setFocusScheduleFrom(QStringLiteral("21:30"));
        QVERIFY(spy.count() >= 5);
        ShellSettings again(f, nullptr);
        QVERIFY(again.reduceMotion() && again.increaseContrast() && !again.reduceTransparency());
        QVERIFY(again.doNotDisturb());
        QCOMPARE(again.menuBarHidden(), QStringList{QStringLiteral("wifi")});
        QCOMPARE(again.menuBarOrder(), (QStringList{QStringLiteral("wifi"), QStringLiteral("tray:a, b"), QStringLiteral("battery")}));
        QVERIFY(!again.menuBarShows(QStringLiteral("wifi")) && again.menuBarShows(QStringLiteral("battery")));
        QCOMPARE(again.spotlightDisabled(), QStringList{QStringLiteral("calculator")});
        QCOMPARE(again.focusScheduleFrom(), QStringLiteral("21:30"));
        again.setMenuBarShown(QStringLiteral("wifi"), true);
        QVERIFY(again.menuBarHidden().isEmpty());

        // schedules wrap midnight; an empty window (from == to) never matches
        QVERIFY(ShellSettings::inSchedule(QStringLiteral("22:00"), QStringLiteral("07:00"), QTime(23, 0)));
        QVERIFY(ShellSettings::inSchedule(QStringLiteral("22:00"), QStringLiteral("07:00"), QTime(6, 59)));
        QVERIFY(!ShellSettings::inSchedule(QStringLiteral("22:00"), QStringLiteral("07:00"), QTime(7, 0)));
        QVERIFY(!ShellSettings::inSchedule(QStringLiteral("22:00"), QStringLiteral("07:00"), QTime(12, 0)));
        QVERIFY(ShellSettings::inSchedule(QStringLiteral("09:00"), QStringLiteral("17:00"), QTime(9, 0)));
        QVERIFY(!ShellSettings::inSchedule(QStringLiteral("09:00"), QStringLiteral("17:00"), QTime(17, 0)));
        QVERIFY(!ShellSettings::inSchedule(QStringLiteral("09:00"), QStringLiteral("09:00"), QTime(9, 0)));
        QVERIFY(!ShellSettings::inSchedule(QStringLiteral("x"), QStringLiteral("09:00"), QTime(8, 0)));
    }

    void recentItemsCount()
    {
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("shell.conf"));
        {
            ShellSettings s(f, nullptr);
            QCOMPARE(s.recentItemsCount(), 10);   // macOS default
            s.setRecentItemsCount(0);              // None
            QCOMPARE(s.recentItemsCount(), 0);
            s.setRecentItemsCount(30);
            s.setRecentItemsCount(500);            // clamped to the largest choice
            QCOMPARE(s.recentItemsCount(), 50);
            s.setRecentItemsCount(30);
        }
        ShellSettings again(f, nullptr);
        QCOMPARE(again.recentItemsCount(), 30);
    }

    void accentThisMac()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        s.setAccentColor(QStringLiteral("thisMac"));   // the tenth colour (wallpaper-derived)
        QCOMPARE(s.accentColor(), QStringLiteral("thisMac"));
        s.setAccentColor(QStringLiteral("teal"));
        QCOMPARE(s.accentColor(), QStringLiteral("multicolor"));
    }

    void soundEffects()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        // defaults: Shelf's notification sound, full alert volume, default device, UI sounds + volume tick on, no chime
        QCOMPARE(s.alertSound(), QString());
        QCOMPARE(s.alertVolume(), 1.0);
        QVERIFY(s.uiSounds() && s.volumeFeedback() && !s.startupSound());
        QCOMPARE(s.soundPlan(QStringLiteral("notification")).value(QStringLiteral("id")).toString(), QStringLiteral("notification"));
        QVERIFY(!s.soundPlan(QStringLiteral("login")).value(QStringLiteral("play")).toBool());
        QVERIFY(s.soundPlan(QStringLiteral("screenshot")).value(QStringLiteral("play")).toBool());

        s.setAlertSound(QStringLiteral("tink"));
        s.setAlertVolume(0.456);
        s.setSoundEffectsDevice(QStringLiteral("alsa_output.pci-0000_01_00.1.hdmi-stereo"));
        QVariantMap p = s.soundPlan(QStringLiteral("notification"));
        QCOMPARE(p.value(QStringLiteral("id")).toString(), QStringLiteral("tink"));
        QCOMPARE(p.value(QStringLiteral("volume")).toReal(), 0.46);
        QCOMPARE(p.value(QStringLiteral("device")).toString(), QStringLiteral("alsa_output.pci-0000_01_00.1.hdmi-stereo"));
        QCOMPARE(s.soundPlan(QStringLiteral("alert")).value(QStringLiteral("id")).toString(), QStringLiteral("tink"));
        // an app's own sound file keeps its file but follows volume/device
        QCOMPARE(s.soundPlan(QStringLiteral("/tmp/x.oga")).value(QStringLiteral("id")).toString(), QStringLiteral("/tmp/x.oga"));
        s.setAlertSound(QStringLiteral("../../etc/passwd"));   // only known ids
        QCOMPARE(s.alertSound(), QString());
        s.setSoundEffectsDevice(QStringLiteral("--help"));
        QCOMPARE(s.soundEffectsDevice(), QString());

        s.setUiSounds(false);
        QVERIFY(!s.soundPlan(QStringLiteral("trash")).value(QStringLiteral("play")).toBool());
        QVERIFY(s.soundPlan(QStringLiteral("notification")).value(QStringLiteral("play")).toBool());   // alerts aren't UI sounds
        s.setVolumeFeedback(false);
        QVERIFY(!s.soundPlan(QStringLiteral("volume-tick")).value(QStringLiteral("play")).toBool());
        s.setStartupSound(true);
        QVERIFY(s.soundPlan(QStringLiteral("login")).value(QStringLiteral("play")).toBool());
        s.setAlertVolume(0);
        QVERIFY(!s.soundPlan(QStringLiteral("notification")).value(QStringLiteral("play")).toBool());

        QCOMPARE(ShellSettings::playerArguments(QStringLiteral("pw-play"), QStringLiteral("/a.oga"), 0.5, QString()),
                 (QStringList{QStringLiteral("--volume=0.50"), QStringLiteral("/a.oga")}));
        QCOMPARE(ShellSettings::playerArguments(QStringLiteral("pw-play"), QStringLiteral("/a.oga"), 1, QStringLiteral("sink1")),
                 (QStringList{QStringLiteral("--volume=1.00"), QStringLiteral("--target=sink1"), QStringLiteral("/a.oga")}));
        QCOMPARE(ShellSettings::playerArguments(QStringLiteral("paplay"), QStringLiteral("/a.oga"), 0.5, QStringLiteral("sink1")),
                 (QStringList{QStringLiteral("--volume=32768"), QStringLiteral("--device=sink1"), QStringLiteral("/a.oga")}));
        QCOMPARE(ShellSettings::alertSounds().size(), 14);
    }

    void dockOptions()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QVERIFY(s.dockIndicators() && s.dockLaunchAnimation());
        s.setDockIndicators(false);
        s.setDockLaunchAnimation(false);
        ShellSettings again(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QVERIFY(!again.dockIndicators() && !again.dockLaunchAnimation());
    }

    void hotCorners()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QCOMPARE(s.hotCorners().value(QStringLiteral("topLeft")).toString(), QString());   // macOS: none set
        s.setHotCorner(QStringLiteral("topLeft"), QStringLiteral("mission-control"));
        s.setHotCorner(QStringLiteral("bottomRight"), QStringLiteral("bogus"));
        s.setHotCorner(QStringLiteral("middle"), QStringLiteral("lock"));
        const QVariantMap m = ShellSettings(d.filePath(QStringLiteral("shell.conf")), nullptr).hotCorners();
        QCOMPARE(m.value(QStringLiteral("topLeft")).toString(), QStringLiteral("mission-control"));
        QCOMPARE(m.value(QStringLiteral("bottomRight")).toString(), QString());
        QCOMPARE(m.size(), 4);
        // the key shelf-glass reads
        QSettings raw(d.filePath(QStringLiteral("shell.conf")), QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("HotCorners/topLeft")).toString(), QStringLiteral("mission-control"));
    }

    void clickWallpaperReveal()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QCOMPARE(s.clickWallpaperReveal(), QStringLiteral("stage"));   // macOS default: Only in Stage Manager
        s.setClickWallpaperReveal(QStringLiteral("always"));
        QCOMPARE(ShellSettings(d.filePath(QStringLiteral("shell.conf")), nullptr).clickWallpaperReveal(),
                 QStringLiteral("always"));
        s.setClickWallpaperReveal(QStringLiteral("bogus"));
        QCOMPARE(ShellSettings(d.filePath(QStringLiteral("shell.conf")), nullptr).clickWallpaperReveal(),
                 QStringLiteral("stage"));
    }

    void dockModes()
    {
        QTemporaryDir d;
        ShellSettings s(d.filePath(QStringLiteral("shell.conf")), nullptr);
        // macOS defaults: bottom, always shown, own tiles for minimized windows, recent apps on
        QCOMPARE(s.dockPosition(), QStringLiteral("bottom"));
        QVERIFY(!s.dockAutohide() && !s.dockMinimizeToApp() && s.dockShowRecents());
        QVERIFY(s.dockRecents().isEmpty());
        QSignalSpy spy(&s, &ShellSettings::changed);
        s.setDockPosition(QStringLiteral("left"));
        s.setDockPosition(QStringLiteral("top"));           // not a Dock edge: ignored
        QCOMPARE(s.dockPosition(), QStringLiteral("left"));
        s.setDockAutohide(true);
        s.setDockMinimizeToApp(true);
        s.setDockShowRecents(false);
        s.setDockRecents({QStringLiteral("org.kde.kate"), QStringLiteral("org.kde.okular")});
        const int writes = spy.count();
        s.setDockRecents({QStringLiteral("org.kde.kate"), QStringLiteral("org.kde.okular")});   // same: no write
        QCOMPARE(spy.count(), writes);
        ShellSettings again(d.filePath(QStringLiteral("shell.conf")), nullptr);
        QCOMPARE(again.dockPosition(), QStringLiteral("left"));
        QVERIFY(again.dockAutohide() && again.dockMinimizeToApp() && !again.dockShowRecents());
        QCOMPARE(again.dockRecents(), (QStringList{QStringLiteral("org.kde.kate"), QStringLiteral("org.kde.okular")}));
        again.setDockRecents({});
        QVERIFY(again.dockRecents().isEmpty());
    }

    void notificationApps()
    {
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("shell.conf"));
        ShellSettings s(f, nullptr);
        QCOMPARE(s.notificationPreviews(), QStringLiteral("unlocked"));
        s.setNotificationPreviews(QStringLiteral("never"));
        QCOMPARE(s.notificationPreviews(), QStringLiteral("never"));
        s.setNotificationPreviews(QStringLiteral("bogus"));
        QCOMPARE(s.notificationPreviews(), QStringLiteral("unlocked"));

        QSignalSpy spy(&s, &ShellSettings::notificationAppsChanged);
        QVERIFY(s.noteNotificationApp(QStringLiteral("org.kde.dolphin.desktop"), QStringLiteral("Dolphin"), QStringLiteral("system-file-manager")));
        QVERIFY(!s.noteNotificationApp(QStringLiteral("org.kde.dolphin"), QStringLiteral("Dolphin"), QString()));   // known: no write
        QVERIFY(s.noteNotificationApp(QStringLiteral("Some App/2"), QStringLiteral("Some App"), QString()));
        QCOMPARE(spy.count(), 2);
        const QVariantList apps = s.notificationApps();
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Dolphin"));
        QCOMPARE(apps[0].toMap().value(QStringLiteral("key")).toString(), QStringLiteral("org.kde.dolphin"));
        QCOMPARE(apps[0].toMap().value(QStringLiteral("icon")).toString(), QStringLiteral("system-file-manager"));
        QCOMPARE(apps[1].toMap().value(QStringLiteral("key")).toString(), QStringLiteral("Some_App_2"));
        QVERIFY(apps[0].toMap().value(QStringLiteral("allow")).toBool());
        QCOMPARE(apps[0].toMap().value(QStringLiteral("style")).toString(), QStringLiteral("banners"));

        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("allow"), false);
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("style"), QStringLiteral("alerts"));
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("sound"), false);
        s.setNotificationAppOption(QStringLiteral("org.kde.dolphin"), QStringLiteral("bogus"), false);   // ignored
        ShellSettings other(f, nullptr);   // another process (the shell) sees the same policy
        QVariantMap p = other.notificationPolicy(QStringLiteral("org.kde.dolphin.desktop"));
        QVERIFY(!p.value(QStringLiteral("allow")).toBool());
        QCOMPARE(p.value(QStringLiteral("style")).toString(), QStringLiteral("alerts"));
        QVERIFY(!p.value(QStringLiteral("sound")).toBool());
        QVERIFY(p.value(QStringLiteral("center")).toBool());
        QVERIFY(other.notificationPolicy(QStringLiteral("never.seen")).value(QStringLiteral("allow")).toBool());
        s.forgetNotificationApp(QStringLiteral("Some App/2"));
        QCOMPARE(s.notificationApps().size(), 1);
    }

    void picksUpWritesFromOtherProcesses()
    {
        // System Settings and the shell are separate processes sharing shell.conf: the shell must see a write
        // live. Simulate the other process with a raw file write (QSettings instances in one process share a cache).
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("shell.conf"));
        ShellSettings s(f, nullptr);
        s.setIconStyle(QStringLiteral("default"));                       // file exists, is watched
        QVERIFY(s.darkNow());
        QSignalSpy spy(&s, &ShellSettings::changed);
        QSignalSpy pins(&s, &ShellSettings::dockPinsChanged);
        QTest::qWait(1100);                                               // new mtime for QSettings' change check
        {
            QFile out(f);
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write("[Appearance]\nmode=light\niconStyle=default\n[Dock]\npins=org.shelf.finder, org.kde.kate\n");
        }
        QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);
        QCOMPARE(s.appearance(), QStringLiteral("light"));
        QVERIFY(!s.darkNow());
        QCOMPARE(pins.count(), 1);
        QCOMPARE(s.dockPins().at(1), QStringLiteral("org.kde.kate"));
        const int before = spy.count();
        s.setAppearance(QStringLiteral("light"));                         // same value: no write, no signal
        QTest::qWait(300);
        QCOMPARE(spy.count(), before);
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
