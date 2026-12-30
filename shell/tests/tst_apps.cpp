// Unit tests for the Spotlight/Dock application model: .desktop parsing, Exec splitting, search ranking.
#include "apps.h"
#include "musicservice.h"

#include <QTemporaryDir>
#include <QTest>

class TestApps : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void execArgs_data()
    {
        QTest::addColumn<QString>("exec");
        QTest::addColumn<QStringList>("args");
        QTest::newRow("plain") << QStringLiteral("firefox %u") << QStringList{QStringLiteral("firefox")};
        QTest::newRow("flags") << QStringLiteral("code --new-window %F") << QStringList{QStringLiteral("code"), QStringLiteral("--new-window")};
        QTest::newRow("quoted") << QStringLiteral(R"("/opt/My App/run" --x "a \"b\"")")
                                << QStringList{QStringLiteral("/opt/My App/run"), QStringLiteral("--x"), QStringLiteral(R"(a "b")")};
        QTest::newRow("percent") << QStringLiteral("printf 100%%") << QStringList{QStringLiteral("printf"), QStringLiteral("100%")};
        QTest::newRow("empty-arg") << QStringLiteral(R"(app "" x)") << QStringList{QStringLiteral("app"), QString(), QStringLiteral("x")};
    }
    void execArgs()
    {
        QFETCH(QString, exec);
        QFETCH(QStringList, args);
        QCOMPARE(AppsModel::execArgs(exec), args);
    }

    void filesOnADockTile()
    {
        using L = QList<QStringList>;
        const QStringList two{QStringLiteral("file:///tmp/a%20b.txt"), QStringLiteral("file:///tmp/c.txt")};
        const auto q = [](std::initializer_list<const char *> l) { QStringList o; for (auto *c : l) o << QString::fromLatin1(c); return o; };
        QCOMPARE(AppsModel::execWithFiles(QStringLiteral("gimp %F"), two), (L{q({"gimp", "/tmp/a b.txt", "/tmp/c.txt"})}));
        QCOMPARE(AppsModel::execWithFiles(QStringLiteral("ff %U --x"), two), (L{q({"ff", "file:///tmp/a%20b.txt", "file:///tmp/c.txt", "--x"})}));
        QCOMPARE(AppsModel::execWithFiles(QStringLiteral("view --file=%f"), two), (L{q({"view", "--file=/tmp/a b.txt"}), q({"view", "--file=/tmp/c.txt"})}));
        QCOMPARE(AppsModel::execWithFiles(QStringLiteral("plain %i"), {two[1]}), (L{q({"plain", "/tmp/c.txt"})}));
        QVERIFY(AppsModel::execWithFiles(QStringLiteral("x %f"), {}).isEmpty());
    }
    // One Music, whatever plays behind it; with YouTube Music nothing about the lists changes
    void musicService()
    {
        const auto app = [](const char *id, const char *name, const char *exec, const char *wm = "") {
            AppEntry e;
            e.id = QString::fromLatin1(id);
            e.name = QString::fromLatin1(name);
            e.exec = QString::fromLatin1(exec);
            e.wmClass = QString::fromLatin1(wm);
            e.comment = QStringLiteral("Listen to YouTube Music, with lyrics");
            e.keywords = {QStringLiteral("music"), QStringLiteral("youtube")};
            return e;
        };
        const QList<AppEntry> all{app("org.shelf.music", "Music", "shelf-music", "app.zen_browser.zen.org.shelf.music"), app("com.spotify.Client", "Spotify", "flatpak run com.spotify.Client", "spotify"),
                                  app("kate", "Kate", "kate")};
        const auto names = [](const QList<AppEntry> &l) { QStringList o; for (const AppEntry &e : l) o << e.name; return o; };
        const QStringList both{QStringLiteral("Music"), QStringLiteral("Spotify"), QStringLiteral("Kate")}, one{QStringLiteral("Music"), QStringLiteral("Kate")};
        QList<AppEntry> apps = all, hidden;
        AppsModel::applyMusicService(apps, hidden, QStringLiteral("youtube"));
        QCOMPARE(names(apps), both);
        QCOMPARE(apps[0].comment, all[0].comment);
        QCOMPARE(apps[0].keywords, all[0].keywords);

        AppsModel::applyMusicService(apps, hidden, QStringLiteral("spotify"));
        QCOMPARE(names(apps), one);
        QVERIFY(AppsModel::score(apps[0], QStringLiteral("spot")) > 0 && AppsModel::score(apps[0], QStringLiteral("youtube")) == 0);

        apps = all;
        AppsModel::applyMusicService(apps, hidden, QStringLiteral("apple"));
        QCOMPARE(names(apps), both);       // Spotify is an app like others then
        QCOMPARE(AppsModel::matchAppId(apps, QStringLiteral("app.zen_browser.zen.org.shelf.applemusic"))->id, QStringLiteral("org.shelf.music"));
        QVERIFY(!AppsModel::matchAppId(apps, QStringLiteral("app.zen_browser.zen.org.shelf.music")));

        apps = all;
        QVERIFY(hidden.isEmpty());
        AppsModel::applyMusicService(apps, hidden, QStringLiteral("none"));
        QCOMPARE(names(apps), (QStringList{QStringLiteral("Spotify"), QStringLiteral("Kate")}));
        QCOMPARE(names(hidden), QStringList{QStringLiteral("Music")});   // a window that is still open keeps its name

        // windows
        const auto of = [](const char *id) { return MusicService::ofWindow(QString::fromLatin1(id)); };
        QCOMPARE(of("app.zen_browser.zen.org.shelf.music"), QStringLiteral("youtube"));
        QCOMPARE(of("org.shelf.music"), QStringLiteral("youtube"));
        QCOMPARE(of("app.zen_browser.zen.org.shelf.applemusic"), QStringLiteral("apple"));
        for (const char *id : {"spotify", "Spotify", "com.spotify.Client", "com.spotify.Client.spotify", "spotify-launcher"})
            QCOMPARE(of(id), QStringLiteral("spotify"));
        for (const char *id : {"", "music", "xorg.shelf.music", "app.zen_browser.zen", "spotify-qt", "com.spotify.ClientX"})
            QCOMPARE(of(id), QString());
    }
    // Konsole and the like: installed by Shelf's installer, named in its command like everything else
    void programsThatCameWithShelf()
    {
        QTemporaryDir t;
        const auto put = [&t](const QString &path, const QByteArray &data) {
            const QString p = t.filePath(path);
            QVERIFY(QDir().mkpath(QFileInfo(p).path()));
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        };
        const QString db = t.filePath(QStringLiteral("db")), log = t.filePath(QStringLiteral("pacman.log"));
        put(QStringLiteral("db/shelf-desktop-0.1.r5-1/desc"), "%NAME%\nshelf-desktop\n\n%DEPENDS%\nkwin>=6\nkparts\nkonsole\nkio\nsddm\nfish\n\n%OPTDEPENDS%\nkvantum: look of Qt apps\nbaloo: search\n\n%CONFLICTS%\nplasma\n");
        put(QStringLiteral("db/shelf-desktop-0.1.r5-1/files"), "%FILES%\nusr/share/applications/org.shelf.finder.desktop\n");
        for (const char *p : {"konsole-26.08.3-1", "kvantum-1.1-1", "qt6-tools-6.12-1", "gimp-3-1", "hwloc-2-1"}) {
            const QByteArray name = QByteArray(p).left(QByteArray(p).lastIndexOf('-', QByteArray(p).lastIndexOf('-') - 1));
            put(QStringLiteral("db/%1/files").arg(QLatin1String(p)), "%FILES%\nusr/bin/x\nusr/share/applications/\nusr/share/applications/" + name + ".desktop\n");
        }
        const QByteArray install = "[d] [PACMAN] Running 'pacman -S --needed --noconfirm kwin kparts konsole kio sddm fish kvantum baloo qt6-tools'\n";
        const auto installed = [](std::initializer_list<const char *> names) -> QByteArray {
            QByteArray out = "[d] [ALPM] transaction started\n";
            for (const char *n : names)
                out += QByteArray("[d] [ALPM] installed ") + n + " (1-1)\n";
            return out + "[d] [ALPM] transaction completed\n";
        };
        const auto found = [&](const QByteArray &text) {
            put(QStringLiteral("pacman.log"), text);
            QStringList l = AppsModel::cameWithShelf(log, db).values();
            l.sort();
            return l.join(u' ');
        };
        const QByteArray fresh = install + installed({"konsole", "kvantum", "qt6-tools", "hwloc"});
        QCOMPARE(found(fresh), QStringLiteral("hwloc konsole kvantum qt6-tools"));
        // his own, before or after Shelf, by name or as part of a group
        QCOMPARE(found("[d] [PACMAN] Running 'pacman -S plasma-meta kde-applications'\n" + installed({"konsole"}) + install + installed({"kvantum"})), QStringLiteral("kvantum"));
        QCOMPARE(found(fresh + "[d] [PACMAN] Running 'pacman -S --needed extra/konsole'\n"), QStringLiteral("hwloc kvantum qt6-tools"));
        QCOMPARE(found(fresh + "[d] [PACMAN] Running 'pacman -S gimp'\n" + installed({"gimp"})), QStringLiteral("hwloc konsole kvantum qt6-tools"));
        QCOMPARE(found(fresh + "[d] [PACMAN] Running 'pacman -U /x/konsole-26.08.3-1-x86_64.pkg.tar.zst'\n"), QStringLiteral("hwloc kvantum qt6-tools"));
        // the App Store (PackageKit) runs no pacman; a removal and somebody's dependency are no wish
        QCOMPARE(found(install + installed({"kvantum"}) + installed({"konsole"})), QStringLiteral("kvantum"));
        QCOMPARE(found(fresh + "[d] [PACMAN] Running 'pacman -Rns gimp konsole'\n[d] [PACMAN] Running 'pacman -S --asdeps konsole'\n"), QStringLiteral("hwloc konsole kvantum qt6-tools"));
        QCOMPARE(found("[d] [PACMAN] Running 'pacman -U shelf-desktop-0.1.r5-1-x86_64.pkg.tar.zst'\n" + installed({"shelf-desktop", "kvantum"})), QStringLiteral("kvantum"));
        QCOMPARE(found({}), QString());
        QVERIFY(AppsModel::cameWithShelf(t.filePath(QStringLiteral("none")), db).isEmpty());
    }
    void usageNeverBeatsABetterMatch()
    {
        QCOMPARE(AppsModel::usageBoost(-1), 0);
        QVERIFY(AppsModel::usageBoost(0) > AppsModel::usageBoost(5));
        QVERIFY(AppsModel::usageBoost(19) > 0);
        QVERIFY(AppsModel::usageBoost(0) < 100);   // the match bands are 100+ apart
    }

    void parseDesktop()
    {
        QTemporaryDir dir;
        auto write = [&](const char *name, const char *body) {
            QFile f(dir.filePath(QString::fromLatin1(name)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(body);
        };
        write("ok.desktop", "[Desktop Entry]\nType=Application\nName=Firefox\nName[de]=Feuerfuchs\nGenericName=Web Browser\n"
                            "Exec=firefox %u\nIcon=firefox\nKeywords=internet;www;\n\n[Desktop Action new]\nName=New Window\nExec=firefox -n\n");
        write("hidden.desktop", "[Desktop Entry]\nType=Application\nName=X\nExec=x\nNoDisplay=true\n");
        write("gnome.desktop", "[Desktop Entry]\nType=Application\nName=G\nExec=g\nOnlyShowIn=GNOME;\n");
        write("link.desktop", "[Desktop Entry]\nType=Link\nName=L\nURL=https://example.com\n");
        const auto e = AppsModel::parseDesktopFile(dir.filePath(QStringLiteral("ok.desktop")), QStringLiteral("firefox"));
        QVERIFY(e.has_value());
        QCOMPARE(e->name, QStringLiteral("Firefox"));       // C locale in tests
        QCOMPARE(e->exec, QStringLiteral("firefox %u"));    // actions section must not override the main group
        QCOMPARE(e->keywords, (QStringList{QStringLiteral("internet"), QStringLiteral("www")}));
        QVERIFY(!AppsModel::parseDesktopFile(dir.filePath(QStringLiteral("hidden.desktop")), QStringLiteral("h")));
        QVERIFY(!AppsModel::parseDesktopFile(dir.filePath(QStringLiteral("gnome.desktop")), QStringLiteral("g")));
        QVERIFY(!AppsModel::parseDesktopFile(dir.filePath(QStringLiteral("link.desktop")), QStringLiteral("l")));
    }

    void matchAppId()
    {
        AppEntry hermes; hermes.id = QStringLiteral("hermes-desktop"); hermes.name = QStringLiteral("Hermes");
        hermes.exec = QStringLiteral("/usr/bin/hermes-desktop %U"); hermes.wmClass = QStringLiteral("Hermes");
        AppEntry ff; ff.id = QStringLiteral("org.mozilla.firefox"); ff.exec = QStringLiteral("firefox %u");
        const QList<AppEntry> apps{hermes, ff};
        // a reverse-DNS Wayland app id whose last part is the WM class
        QCOMPARE(AppsModel::matchAppId(apps, QStringLiteral("com.nousresearch.hermes")), &apps[0]);
        QCOMPARE(AppsModel::matchAppId(apps, QStringLiteral("firefox")), &apps[1]);
        QCOMPARE(AppsModel::matchAppId(apps, QStringLiteral("org.qt-project.qml")), nullptr);
    }

    void categories()
    {
        auto cat = [](std::initializer_list<const char *> c) {
            QStringList l;
            for (const char *s : c) l << QString::fromLatin1(s);
            return AppsModel::categoryFor(l);
        };
        QCOMPARE(cat({"Qt", "KDE", "Utility", "TextEditor"}), QStringLiteral("Developer Tools"));  // editor beats utility
        QCOMPARE(cat({"Network", "WebBrowser"}), QStringLiteral("Information & Reading"));
        QCOMPARE(cat({"Game", "ArcadeGame"}), QStringLiteral("Games"));
        QCOMPARE(cat({"AudioVideo", "Player"}), QStringLiteral("Entertainment"));
        QCOMPARE(cat({"Network", "Chat", "InstantMessaging"}), QStringLiteral("Social"));
        QCOMPARE(cat({"System", "TerminalEmulator"}), QStringLiteral("Utilities"));
        QCOMPARE(cat({}), QStringLiteral("Other"));
    }

    void ranking()
    {
        AppEntry am{QStringLiteral("am"), QStringLiteral("Activity Monitor"), {}, {}, {}, {}, {}, {QStringLiteral("process")}, false};
        AppEntry ff{QStringLiteral("ff"), QStringLiteral("Firefox"), QStringLiteral("Web Browser"), {}, {}, {}, {}, {}, false};
        AppEntry fi{QStringLiteral("fi"), QStringLiteral("Finder"), {}, {}, {}, {}, {}, {}, false};
        QVERIFY(AppsModel::score(fi, QStringLiteral("finder")) > AppsModel::score(fi, QStringLiteral("fin")));  // exact > prefix
        QVERIFY(AppsModel::score(fi, QStringLiteral("fi")) > AppsModel::score(am, QStringLiteral("mon")));     // prefix > word prefix
        QVERIFY(AppsModel::score(am, QStringLiteral("mon")) > AppsModel::score(am, QStringLiteral("am")));     // word prefix > initials
        QVERIFY(AppsModel::score(am, QStringLiteral("am")) > 0);
        QVERIFY(AppsModel::score(am, QStringLiteral("proc")) > 0);   // keyword
        QVERIFY(AppsModel::score(ff, QStringLiteral("browser")) > 0); // generic name
        QCOMPARE(AppsModel::score(ff, QStringLiteral("zzz")), 0);
        QVERIFY(AppsModel::score(fi, QStringLiteral("fi")) > AppsModel::score(ff, QStringLiteral("fi"))); // shorter name wins ties
    }

    void openAtLogin()
    {
        QTemporaryDir apps, autostart;
        const QString desktop = apps.filePath(u"org.example.App.desktop"_qs);
        QFile f(desktop);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Desktop Entry]\nType=Application\nName=App\nExec=app\n\n[Desktop Action new]\nName=New\nExec=app --new\n");
        f.close();
        const QString dir = autostart.filePath(u"autostart"_qs);   // created on first use, like ~/.config/autostart
        QVERIFY(!AppsModel::autostartEnabled(dir, u"org.example.App"_qs));
        QVERIFY(AppsModel::writeAutostart(dir, u"org.example.App"_qs, desktop, true));
        QVERIFY(AppsModel::autostartEnabled(dir, u"org.example.App"_qs));
        QFile out(dir + u"/org.example.App.desktop"_qs);
        QVERIFY(out.open(QIODevice::ReadOnly));
        const QByteArray data = out.readAll();
        out.close();
        // the mark sits in [Desktop Entry], not in the action group
        QVERIFY(data.indexOf("X-Shelf-OpenAtLogin=true") < data.indexOf("[Desktop Action new]"));
        QVERIFY(data.contains("Exec=app\n"));
        QVERIFY(AppsModel::writeAutostart(dir, u"org.example.App"_qs, desktop, false));
        QVERIFY(!QFile::exists(dir + u"/org.example.App.desktop"_qs));
        // someone else's login item is never removed by turning ours off
        QFile other(dir + u"/org.other.desktop"_qs);
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write("[Desktop Entry]\nType=Application\nExec=other\n");
        other.close();
        QVERIFY(AppsModel::autostartEnabled(dir, u"org.other"_qs));
        QVERIFY(!AppsModel::writeAutostart(dir, u"org.other"_qs, QString(), false));
        QVERIFY(QFile::exists(dir + u"/org.other.desktop"_qs));
        // a disabled copy (Hidden=true) counts as off
        QVERIFY(other.open(QIODevice::Append));
        other.write("Hidden=true\n");
        other.close();
        QVERIFY(!AppsModel::autostartEnabled(dir, u"org.other"_qs));
    }
    void hiddenEntries()
    {
        QTemporaryDir d;
        QFile f(d.filePath(QStringLiteral("x.desktop")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Desktop Entry]\nType=Application\nName=KFontView\nIcon=kfontview\nExec=kfontview %U\nNoDisplay=true\n");
        f.close();
        QVERIFY(!AppsModel::parseDesktopFile(f.fileName(), QStringLiteral("org.kde.kfontview")));
        const auto e = AppsModel::parseDesktopFile(f.fileName(), QStringLiteral("org.kde.kfontview"), true);
        QVERIFY(e);
        QCOMPARE(e->name, QStringLiteral("KFontView"));
    }
    void scopedCommand()
    {
        const QStringList c = AppsModel::scopedCommand(QStringLiteral("/opt/My App/run-it"), {QStringLiteral("--x"), QStringLiteral("a b")}, QStringLiteral("9-1"));
        QCOMPARE(c.first(), QStringLiteral("systemd-run"));
        QVERIFY(c.contains(QStringLiteral("--unit=app-shelf-run_it-9-1.scope")));
        QCOMPARE(c.mid(c.indexOf(QStringLiteral("--")) + 1), (QStringList{QStringLiteral("/opt/My App/run-it"), QStringLiteral("--x"), QStringLiteral("a b")}));
    }
    // systemd-run fills in $NAME and $$ in the command line by itself: "Budget $$5.txt" opened "Budget $5.txt"
    void scopedCommandKeepsDollars()
    {
        const QStringList c = AppsModel::scopedCommand(QStringLiteral("printf"), {QStringLiteral("$HOME")}, QStringLiteral("9-1"));
        const qsizetype end = c.indexOf(QStringLiteral("--"));
        QVERIFY(c.mid(0, end).contains(QStringLiteral("--expand-environment=no")));
    }
    void launchEnvironment()
    {
        QProcessEnvironment base;
        base.insert(QStringLiteral("HOME"), QStringLiteral("/home/u"));
        base.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), QStringLiteral("stale"));   // the shell's own
        base.insert(QStringLiteral("DESKTOP_STARTUP_ID"), QStringLiteral("stale"));
        const QProcessEnvironment with = AppsModel::launchEnvironment(base, QStringLiteral("kwin-7"));
        QCOMPARE(with.value(QStringLiteral("XDG_ACTIVATION_TOKEN")), QStringLiteral("kwin-7"));
        QCOMPARE(with.value(QStringLiteral("HOME")), QStringLiteral("/home/u"));
        QVERIFY(!with.contains(QStringLiteral("DESKTOP_STARTUP_ID")));
        const QProcessEnvironment without = AppsModel::launchEnvironment(base, {});
        QVERIFY(!without.contains(QStringLiteral("XDG_ACTIVATION_TOKEN")));
    }
};

QTEST_GUILESS_MAIN(TestApps)
#include "tst_apps.moc"
