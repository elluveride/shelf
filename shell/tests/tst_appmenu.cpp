// Unit tests for the DBusMenu client's pure parts: label mnemonics, shortcut glyphs, layout -> QML map.
#include "appmenu.h"
#include "keychord.h"
#include "menukind.h"
#include "musicservice.h"

#include <QFile>
#include <QJSEngine>
#include <QTest>

class TestAppMenu : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void cleanLabel()
    {
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("_File")), QStringLiteral("File"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("Save _As…")), QStringLiteral("Save As…"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("snake__case")), QStringLiteral("snake_case"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("&Edit")), QStringLiteral("Edit"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("Tom && Jerry")), QStringLiteral("Tom & Jerry"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("Emoji _& Symbols")), QStringLiteral("Emoji & Symbols"));   // as Qt sends "&&"
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("Cut & Paste")), QStringLiteral("Cut & Paste"));
    }

    void shortcuts()
    {
        auto sc = [](QList<QStringList> chords) {
            QVariantList v;
            for (const QStringList &c : chords) v << QVariant(c);
            return AppMenu::shortcutText(v);
        };
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("s")}}), QStringLiteral("⌘S"));
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("Shift"), QStringLiteral("S")}}), QStringLiteral("⇧⌘S"));
        QCOMPARE(sc({{QStringLiteral("Alt"), QStringLiteral("Control"), QStringLiteral("Escape")}}), QStringLiteral("⌥⌘⎋"));
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("comma")}}), QStringLiteral("⌘,"));
        QCOMPARE(sc({{QStringLiteral("F11")}}), QStringLiteral("F11"));
        // Terminal takes Cmd as it is (Meta); with Ctrl it is both; Ctrl+Tab stays Ctrl
        QCOMPARE(sc({{QStringLiteral("Super"), QStringLiteral("C")}, {QStringLiteral("Control"), QStringLiteral("Shift"), QStringLiteral("C")}}), QStringLiteral("⌘C"));
        QCOMPARE(sc({{QStringLiteral("Super"), QStringLiteral("Shift"), QStringLiteral("D")}}), QStringLiteral("⇧⌘D"));
        QCOMPARE(sc({{QStringLiteral("Super"), QStringLiteral("Control"), QStringLiteral("space")}}), QStringLiteral("⌃⌘Space"));
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("Shift"), QStringLiteral("Tab")}}), QStringLiteral("⌃⇧⇥"));
        QCOMPARE(sc({}), QString());
    }

    void tidySeparators()
    {
        const QVariantMap sep{{QStringLiteral("separator"), true}};
        const QVariantMap a{{QStringLiteral("text"), QStringLiteral("A")}}, b{{QStringLiteral("text"), QStringLiteral("B")}};
        const QVariantList out = AppMenu::tidySeparators({sep, a, sep, sep, b, sep});
        QCOMPARE(out.size(), 3);
        QCOMPARE(out[0].toMap().value(QStringLiteral("text")).toString(), QStringLiteral("A"));
        QVERIFY(out[1].toMap().value(QStringLiteral("separator")).toBool());
        QCOMPARE(out[2].toMap().value(QStringLiteral("text")).toString(), QStringLiteral("B"));
    }

    void toMap()
    {
        DBusMenuLayoutItem sep{7, {{QStringLiteral("type"), QStringLiteral("separator")}}, {}};
        QCOMPARE(AppMenu::toMap(sep).value(QStringLiteral("separator")).toBool(), true);

        DBusMenuLayoutItem item{3, {{QStringLiteral("label"), QStringLiteral("_Word Wrap")},
                                    {QStringLiteral("enabled"), false},
                                    {QStringLiteral("toggle-type"), QStringLiteral("checkmark")},
                                    {QStringLiteral("toggle-state"), 1}}, {}};
        const QVariantMap m = AppMenu::toMap(item);
        QCOMPARE(m.value(QStringLiteral("text")).toString(), QStringLiteral("Word Wrap"));
        QCOMPARE(m.value(QStringLiteral("disabled")).toBool(), true);
        QCOMPARE(m.value(QStringLiteral("checked")).toBool(), true);
        QCOMPARE(m.value(QStringLiteral("submenu")).toBool(), false);
        QCOMPARE(m.value(QStringLiteral("id")).toInt(), 3);

        DBusMenuLayoutItem sub{4, {{QStringLiteral("label"), QStringLiteral("Recent")},
                                   {QStringLiteral("children-display"), QStringLiteral("submenu")}}, {}};
        QCOMPARE(AppMenu::toMap(sub).value(QStringLiteral("submenu")).toBool(), true);
    }

    void menuKind()
    {
        QCOMPARE(MenuKind::classify(QStringLiteral("app.zen_browser.zen.org.shelf.music"), {}), QStringLiteral("music"));
        QCOMPARE(MenuKind::classify(QStringLiteral("app.zen_browser.zen"), {}), QStringLiteral("firefox"));
        const auto kind = [](const char *id, const QByteArray &cmdline) { return MenuKind::classify(QString::fromLatin1(id), cmdline); };
        QCOMPARE(kind("app.zen_browser.zen", ""), QStringLiteral("firefox"));
        QCOMPARE(kind("zen", ""), QStringLiteral("firefox"));
        QCOMPARE(kind("org.mozilla.firefox", ""), QStringLiteral("firefox"));
        QCOMPARE(kind("google-chrome", ""), QStringLiteral("chromium"));
        QCOMPARE(kind("com.nousresearch.hermes", QByteArray("/usr/lib/electron44/electron\0--ozone-platform=wayland\0/usr/lib/x/app.asar\0", 79)),
                 QStringLiteral("electron"));
        QCOMPARE(kind("org.kde.konsole", QByteArray("/usr/bin/konsole\0", 17)), QString());
        QCOMPARE(kind("zenity", ""), QString());
        QCOMPARE(kind("app.zen_browser.zen.org.shelf.applemusic", ""), QStringLiteral("music"));
        QCOMPARE(kind("com.spotify.Client", ""), QString());     // an app like others, until it is Music
        MusicService::chosen() = QStringLiteral("spotify");
        QCOMPARE(kind("com.spotify.Client", ""), QStringLiteral("music"));
        QCOMPARE(kind("Spotify", ""), QStringLiteral("music"));
        MusicService::chosen() = QStringLiteral("youtube");
    }

    // Slack (app.asar) and VS Code (unpacked) as Flatpaks: "/app/..." is not a path of ours
    void menuKindOfFlatpaks()
    {
        QTemporaryDir t;
        const auto put = [&t](const QString &path, const QByteArray &data = {}) {
            const QString p = t.filePath(path);
            QVERIFY(QDir().mkpath(QFileInfo(p).path()));
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        };
        put(QStringLiteral("proc/11/root/.flatpak-info"));
        put(QStringLiteral("proc/11/root/app/extra/resources/app.asar"));
        put(QStringLiteral("proc/12/cgroup"), "0::/user.slice/app.slice/app-flatpak-com.visualstudio.code-1234.scope\n");   // its root is closed to us
        put(QStringLiteral("sys/app/com.visualstudio.code/current/active/files/extra/vscode/resources/app/package.json"));
        put(QStringLiteral("proc/13/cgroup"), "0::/user.slice/app.slice/app-flatpak-org.gnome.Maps-9.scope\n");
        put(QStringLiteral("proc/14/cgroup"), "0::/user.slice/app.slice/app-shelf-code-1.scope\n");
        const auto kind = [&t](int pid, const QByteArray &exe) {
            return MenuKind::classify(QStringLiteral("some.app"), exe + '\0' + "--x", MenuKind::rootsOf(pid, t.filePath(QStringLiteral("proc")), {t.filePath(QStringLiteral("none")), t.filePath(QStringLiteral("sys"))}));
        };
        QCOMPARE(kind(11, "/app/extra/slack"), QStringLiteral("electron"));
        QCOMPARE(kind(12, "/app/extra/vscode/code"), QStringLiteral("electron"));
        QCOMPARE(kind(13, "/app/bin/gnome-maps"), QString());
        QVERIFY(MenuKind::rootsOf(14, t.filePath(QStringLiteral("proc"))).isEmpty());
        // unpacked and outside a sandbox, through a link as /usr/bin/code is one
        put(QStringLiteral("opt/code/code"));
        put(QStringLiteral("opt/code/resources/app/package.json"));
        QVERIFY(QFile::link(t.filePath(QStringLiteral("opt/code/code")), t.filePath(QStringLiteral("code"))));
        QCOMPARE(kind(14, t.filePath(QStringLiteral("code")).toUtf8()), QStringLiteral("electron"));
    }

    // every fallback menu set: the titles resolve to items and every "key:" chord can be sent
    void fallbackMenus()
    {
        QFile f(QStringLiteral(SHELF_MENUS_JS));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString src = QString::fromUtf8(f.readAll());
        src.remove(QStringLiteral(".pragma library"));
        QJSEngine js;
        const QJSValue r = js.evaluate(src);
        QVERIFY2(!r.isError(), qPrintable(r.toString()));
        int chords = 0;
        for (const QString &kind : {QString(), QStringLiteral("firefox"), QStringLiteral("chromium"), QStringLiteral("electron")}) {
            const QStringList titles = js.globalObject().property(QStringLiteral("titlesFor")).call({QStringLiteral("X"), kind}).toVariant().toStringList();
            QVERIFY(titles.contains(QStringLiteral("File")) && titles.last() == u"Help");
            QCOMPARE(titles.contains(QStringLiteral("History")), kind == u"firefox" || kind == u"chromium");
            for (const QString &t : titles) {
                const QVariantList items = js.globalObject().property(QStringLiteral("items"))
                                               .call({t, QStringLiteral("X"), QString(), QJSValue(), kind}).toVariant().toList();
                QVERIFY2(!items.isEmpty(), qPrintable(kind + u'/' + t));
                for (const QVariant &v : items) {
                    const QString a = v.toMap().value(QStringLiteral("action")).toString();
                    if (!a.startsWith(u"key:"))
                        continue;
                    ++chords;
                    QVERIFY2(!KeyChord::parse(a.mid(4)).isEmpty(), qPrintable(a));
                }
            }
        }
        QVERIFY(chords > 40);
    }
};

QTEST_GUILESS_MAIN(TestAppMenu)
#include "tst_appmenu.moc"
