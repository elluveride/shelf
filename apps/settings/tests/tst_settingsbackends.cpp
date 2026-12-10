// Settings backends for Accessibility, Spotlight, Privacy & Security, Users & Groups, Mouse/Trackpad: parsers and
// write paths against fakes and a temp XDG_CONFIG_HOME. Nothing here touches the real system: no processes run
// (FakeRunner), no D-Bus calls are made (fake stores/buses), and config writes go to a temp dir with notify off.
#include "accessibility.h"
#include "commandrunner.h"
#include "inputdevices.h"
#include "kdeconfig.h"
#include "privacy.h"
#include "spotlightindex.h"
#include "users.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

struct FakeRunner : CommandRunner {
    QStringList programs;                      // what hasProgram() reports
    QHash<QString, QPair<int, QString>> answers; // "prog arg1 arg2" -> (code, stdout)
    QStringList calls;
    bool hasProgram(const QString &name) const override { return programs.contains(name); }
    void run(const QString &program, const QStringList &args, int timeoutMs, QObject *, Done done) override
    {
        QVERIFY(timeoutMs > 0);   // every system call must be bounded
        const QString key = (QStringList{program} + args).join(u' ');
        calls << key;
        const auto a = answers.value(key, {-1, QString()});
        if (done)
            done(a.first, a.second);
    }
};

struct FakeStore : PermissionStoreClient {
    QHash<QString, Permissions> tables;   // "table/id" -> perms
    bool available() const override { return true; }
    Permissions lookup(const QString &table, const QString &id) override { return tables.value(table + u'/' + id); }
    bool setPermission(const QString &table, const QString &id, const QString &app, const QStringList &perms) override
    {
        tables[table + u'/' + id][app] = perms;
        return true;
    }
};

struct FakeBus : InputBus {
    QMap<QString, QVariantMap> devs;
    QStringList writes;
    QStringList devices() override { return devs.keys(); }
    QVariantMap properties(const QString &s) override { return devs.value(s); }
    bool set(const QString &s, const QString &prop, const QVariant &v) override
    {
        writes << u"%1.%2=%3:%4"_s.arg(s, prop, v.toString(), QString::fromLatin1(v.metaType().name()));
        devs[s][prop] = v;
        return true;
    }
};

QVariantMap mouseProps(const QString &name, bool keyboard = false, bool isVirtual = false)
{
    return {{u"name"_s, name}, {u"pointer"_s, true}, {u"touchpad"_s, false}, {u"keyboard"_s, keyboard},
            {u"isVirtual"_s, isVirtual}, {u"enabled"_s, true},
            {u"supportsPointerAcceleration"_s, true}, {u"pointerAcceleration"_s, 0.0},
            {u"supportsNaturalScroll"_s, true}, {u"naturalScroll"_s, false},
            {u"supportsLeftHanded"_s, true}, {u"leftHanded"_s, false}, {u"scrollFactor"_s, 1.0}};
}

QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace

class TestSettingsBackends : public QObject
{
    Q_OBJECT
    QTemporaryDir m_config;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_config.isValid());
        qputenv("XDG_CONFIG_HOME", m_config.path().toLocal8Bit());
        qputenv("XDG_CONFIG_DIRS", m_config.filePath(u"none"_s).toLocal8Bit());   // no system defaults leak in
    }

    void prettyShortcuts()
    {
        QCOMPARE(KdeConfig::prettyShortcut(u"Meta+Space,Meta+Space,Spotlight (Search or Ask)"_s), u"⌘ Space"_s);
        QCOMPARE(KdeConfig::prettyShortcut(u"Meta++\tMeta+=,Meta++\tMeta+=,Zoom In"_s), u"⌘+"_s);
        QCOMPARE(KdeConfig::prettyShortcut(u"Meta+-,Meta+-,Zoom Out"_s), u"⌘−"_s);
        QCOMPARE(KdeConfig::prettyShortcut(u"Meta+Shift+Ctrl+Alt+K,none,x"_s), u"⌃⌥⇧⌘K"_s);
        QCOMPARE(KdeConfig::prettyShortcut(u"none,Meta+Space,x"_s), QString());
        QCOMPARE(KdeConfig::prettyShortcut(QString()), QString());
    }

    void accessibilityWrites()
    {
        QStringList effectCalls;
        AccessibilityBackend a([&](const QString &m, const QString &e) { effectCalls << m + u' ' + e; return -1; }, false, nullptr);
        QCOMPARE(a.cursorSize(), 24);
        QVERIFY(a.zoomEnabled());   // KWin's default when KWin doesn't answer: zoom is a default-on effect
        QSignalSpy spy(&a, &AccessibilityBackend::changed);
        a.setCursorSize(48);
        QCOMPARE(a.cursorSize(), 48);
        QVERIFY(readAll(m_config.filePath(u"kcminputrc"_s)).contains(u"cursorSize=48"_s));
        a.setZoomEnabled(false);
        QVERIFY(!a.zoomEnabled());
        QCOMPARE(effectCalls.filter(u"unloadEffect zoom"_s).size(), 1);
        a.setZoomEnabled(true);
        QCOMPARE(effectCalls.filter(u"loadEffect zoom"_s).size(), 2);   // "loadEffect" + "unloadEffect" both match
        QVERIFY(spy.count() >= 3);

        // Reduce motion: factor 0, the previous custom factor comes back afterwards
        KdeConfig::write(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, 0.5, false);
        QVERIFY(!a.kdeAnimationsReduced());
        a.setKdeReduceMotion(true);
        QVERIFY(a.kdeAnimationsReduced());
        a.setKdeReduceMotion(false);
        QVERIFY(!a.kdeAnimationsReduced());
        QCOMPARE(KdeConfig::read(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s).toDouble(), 0.5);
        QVERIFY(!KdeConfig::has(u"kdeglobals"_s, u"Shelf"_s, u"SavedAnimationDurationFactor"_s));
        // without a previous value the key goes away again (KDE default)
        KdeConfig::remove(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s, false);
        a.setKdeReduceMotion(true);
        a.setKdeReduceMotion(false);
        QVERIFY(!KdeConfig::has(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s));
        // live answer from KWin wins over the config file
        AccessibilityBackend live([](const QString &m, const QString &) { return m == u"isEffectLoaded" ? 0 : 1; }, false, nullptr);
        QVERIFY(!live.zoomEnabled());
    }

    void balooStatus()
    {
        const QString running = u"Baloo File Indexer is running\nIndexer state: Idle\nTotal files indexed: 10,661\n"
                                u"Files waiting for content indexing: 0\nFiles failed to index: 0\nCurrent size of index is 100.03 MiB\n"_s;
        auto m = SpotlightIndex::parseStatus(running);
        QCOMPARE(m[u"state"_s].toString(), u"running"_s);
        QCOMPARE(m[u"files"_s].toString(), u"10,661"_s);
        QCOMPARE(m[u"size"_s].toString(), u"100.03 MiB"_s);
        QCOMPARE(SpotlightIndex::parseStatus(u"Baloo is currently disabled. To enable, please run balooctl6 enable\n"_s)[u"state"_s].toString(),
                 u"disabled"_s);
        QCOMPARE(SpotlightIndex::parseStatus(u"Baloo File Indexer is not running\n"_s)[u"state"_s].toString(), u"stopped"_s);

        FakeRunner r;
        r.programs = {u"balooctl6"_s};
        r.answers[u"balooctl6 status"_s] = {0, running};
        SpotlightIndex s(&r, nullptr);
        QCOMPARE(s.state(), u"running"_s);
        QCOMPARE(s.summary(), u"10,661 files indexed · 100.03 MiB"_s);
        // the write path only ever reaches the fake runner
        r.answers[u"balooctl6 status"_s] = {0, u"Baloo is currently disabled.\n"_s};
        s.setIndexingEnabled(false);
        QVERIFY(r.calls.contains(u"balooctl6 disable"_s));
        QCOMPARE(s.state(), u"disabled"_s);
        QVERIFY(!s.busy());

        FakeRunner none;
        SpotlightIndex n(&none, nullptr);
        QCOMPARE(n.state(), u"unavailable"_s);
        n.setIndexingEnabled(true);
        QVERIFY(none.calls.isEmpty());

        KdeConfig::write(u"kglobalshortcutsrc"_s, u"shelf-shell"_s, u"spotlight"_s, u"Meta+Alt+Space,Meta+Space,Spotlight"_s, false);
        QCOMPARE(s.shortcut(), u"⌥⌘ Space"_s);
    }

    void privacyParsers()
    {
        const QByteArray luks = R"({"blockdevices":[{"name":"nvme1n1","type":"disk","fstype":null,"mountpoints":[null],"children":[
            {"name":"nvme1n1p1","type":"part","fstype":"vfat","mountpoints":["/boot"]},
            {"name":"nvme1n1p2","type":"part","fstype":"crypto_LUKS","mountpoints":[null],"children":[
              {"name":"root","type":"crypt","fstype":"btrfs","mountpoints":["/home","/"]}]}]}]})";
        bool ok = false;
        QVERIFY(PrivacyBackend::rootIsEncrypted(luks, &ok));
        QVERIFY(ok);
        const QByteArray plain = R"({"blockdevices":[{"name":"sda","type":"disk","children":[
            {"name":"sda2","type":"part","fstype":"ext4","mountpoints":["/"]}]}]})";
        QVERIFY(!PrivacyBackend::rootIsEncrypted(plain, &ok));
        QVERIFY(ok);
        QVERIFY(!PrivacyBackend::rootIsEncrypted("garbage", &ok));
        QVERIFY(!ok);
        QVERIFY(PrivacyBackend::ufwConfEnabled(u"# comment\nENABLED=yes\nLOGLEVEL=low\n"_s));
        QVERIFY(!PrivacyBackend::ufwConfEnabled(u"ENABLED=no\n"_s));
        QVERIFY(PrivacyBackend::allowedValue(u"camera"_s, {u"yes"_s}));
        QVERIFY(!PrivacyBackend::allowedValue(u"camera"_s, {u"no"_s}));
        QVERIFY(!PrivacyBackend::allowedValue(u"camera"_s, {}));
        QVERIFY(PrivacyBackend::allowedValue(u"location"_s, {u"EXACT"_s, u"1700000000"_s}));
        QVERIFY(!PrivacyBackend::allowedValue(u"location"_s, {u"NONE"_s, u"0"_s}));
    }

    void privacyStore()
    {
        auto store = std::make_unique<FakeStore>();
        FakeStore *s = store.get();
        s->tables[u"devices/camera"_s] = {{u"org.example.Cam"_s, {u"yes"_s}}, {u"com.zoom.Zoom"_s, {u"no"_s}}};
        s->tables[u"location/location"_s] = {{u"org.gnome.Maps"_s, {u"EXACT"_s, u"5"_s}}};
        FakeRunner r;
        r.programs = {u"lsblk"_s, u"ufw"_s};
        r.answers[u"lsblk -J -o NAME,TYPE,FSTYPE,MOUNTPOINTS"_s] = {0, uR"({"blockdevices":[{"name":"c","type":"crypt","mountpoints":["/"]}]})"_s};
        r.answers[u"systemctl is-active ufw.service"_s] = {0, u"active\n"_s};
        QTemporaryDir d;
        const QString conf = d.filePath(u"ufw.conf"_s);
        QFile f(conf);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("ENABLED=yes\n");
        f.close();
        PrivacyBackend p(std::move(store), &r, conf, nullptr);
        QCOMPARE(p.encryption(), u"on"_s);
        QCOMPARE(p.firewall(), u"on"_s);
        QCOMPARE(p.firewallTool(), u"ufw"_s);
        const QVariantList cats = p.categories();
        QCOMPARE(cats.size(), 5);
        QCOMPARE(cats[0].toMap()[u"id"_s].toString(), u"location"_s);
        QCOMPARE(cats[0].toMap()[u"count"_s].toInt(), 1);
        QCOMPARE(cats[1].toMap()[u"count"_s].toInt(), 2);
        QVariantList cam = p.apps(u"camera"_s);
        QCOMPARE(cam.size(), 2);
        QSignalSpy spy(&p, &PrivacyBackend::changed);
        QVERIFY(p.setAllowed(u"camera"_s, u"org.example.Cam"_s, false));
        QCOMPARE(s->tables[u"devices/camera"_s][u"org.example.Cam"_s], QStringList{u"no"_s});
        QVERIFY(p.setAllowed(u"location"_s, u"org.gnome.Maps"_s, false));
        QCOMPARE(s->tables[u"location/location"_s][u"org.gnome.Maps"_s], (QStringList{u"NONE"_s, u"0"_s}));
        QVERIFY(!p.setAllowed(u"bogus"_s, u"x"_s, true));
        QCOMPARE(spy.count(), 2);
        QCOMPARE(PrivacyBackend::appName(QString()), u"Apps outside the sandbox"_s);

        FakeRunner bare;   // no ufw/firewalld
        PrivacyBackend none(std::make_unique<FakeStore>(), &bare, conf, nullptr);
        QCOMPARE(none.firewall(), u"none"_s);
        QCOMPARE(none.encryption(), u"unknown"_s);
    }

    void realPermissionStoreOnPrivateBus()
    {
        // The D-Bus marshalling of Lookup/SetPermission against the real xdg-permission-store. Only runs inside the
        // settings-permission-store CTest (a private dbus-run-session bus). The test starts its own store with a
        // throwaway XDG_DATA_HOME and checks that the bus name belongs to THAT process before writing anything, so
        // the developer's own portal permissions are never read or written, whatever bus it ends up on.
        if (qEnvironmentVariable("SHELF_TEST_PRIVATE_BUS") != u"1")
            QSKIP("needs the private bus set up by the settings-permission-store test");
        QTemporaryDir data;
        QProcess daemon;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(u"XDG_DATA_HOME"_s, data.path());
        daemon.setProcessEnvironment(env);
        daemon.setStandardInputFile(QProcess::nullDevice());
        auto bus = QDBusConnection::sessionBus();
        const QString name = u"org.freedesktop.impl.portal.PermissionStore"_s;
        // a fresh private bus has no store yet; anything else means this isn't the private bus: stop before touching it
        QVERIFY2(!bus.interface()->isServiceRegistered(name).value(), "a permission store already runs on this bus");
        daemon.start(u"/usr/lib/xdg-permission-store"_s, {});
        QVERIFY(daemon.waitForStarted(3000));
        QTRY_VERIFY_WITH_TIMEOUT(bus.interface()->isServiceRegistered(name).value(), 5000);
        QCOMPARE(qint64(bus.interface()->servicePid(name).value()), daemon.processId());   // our store, not another

        auto store = PermissionStoreClient::dbus();
        QVERIFY(store->available());
        QVERIFY(store->lookup(u"devices"_s, u"camera"_s).isEmpty());
        QVERIFY(store->setPermission(u"devices"_s, u"camera"_s, u"org.example.Cam"_s, {u"yes"_s}));
        FakeRunner r;
        PrivacyBackend p(std::move(store), &r, QString(), nullptr);
        QCOMPARE(p.apps(u"camera"_s).size(), 1);
        QVERIFY(p.apps(u"camera"_s)[0].toMap()[u"allowed"_s].toBool());
        QVERIFY(p.setAllowed(u"camera"_s, u"org.example.Cam"_s, false));
        QVERIFY(!p.apps(u"camera"_s)[0].toMap()[u"allowed"_s].toBool());
        QVERIFY(p.setAllowed(u"location"_s, u"org.example.Maps"_s, true));
        QCOMPARE(p.categories()[0].toMap()[u"count"_s].toInt(), 1);
        QTRY_VERIFY(QFile::exists(data.filePath(u"flatpak/db/devices"_s)));   // it really wrote the temp dir
        daemon.terminate();
        daemon.waitForFinished(3000);
    }

    void users()
    {
        const QString passwd = u"root:x:0:0::/root:/usr/bin/bash\nelu:x:1000:1000:Tanner,,,:/home/elu:/usr/bin/zsh\n"
                               u"guest:x:1001:1001::/home/guest:/usr/bin/nologin\nsam:x:1002:1002:Sam:/home/sam:/bin/bash\n"
                               u"nobody:x:65534:65534:Kernel Overflow User:/:/usr/bin/nologin\n"_s;
        const QString group = u"wheel:x:998:elu\nusers:x:984:elu,sam\n"_s;
        const QVariantList u = UsersBackend::parsePasswd(passwd, group);
        QCOMPARE(u.size(), 2);
        QCOMPARE(u[0].toMap()[u"login"_s].toString(), u"elu"_s);
        QCOMPARE(u[0].toMap()[u"name"_s].toString(), u"Tanner"_s);
        QVERIFY(u[0].toMap()[u"admin"_s].toBool());
        QVERIFY(!u[1].toMap()[u"admin"_s].toBool());
        QCOMPARE(UsersBackend::parseSddmAutologin({u"[General]\nUser=x\n[Autologin]\nUser=elu\nSession=shelf\n"_s, u"[Theme]\n"_s}), u"elu"_s);
        QCOMPARE(UsersBackend::parseSddmAutologin({u"[Autologin]\nUser=elu\n"_s, u"[Autologin]\nUser=\n"_s}), QString());
        QCOMPARE(UsersBackend::parseSddmAutologin({}), QString());

        // AccountsService answer wins; current user sorts first; empty real name falls back to the login
        UsersBackend b([] { return QVariantList{QVariantMap{{u"login"_s, u"sam"_s}, {u"name"_s, u"Sam"_s}, {u"uid"_s, 1002}},
                                                QVariantMap{{u"login"_s, u"elu"_s}, {u"name"_s, QString()}, {u"uid"_s, 1000}, {u"admin"_s, true}}}; },
                       [] { return QVariantList(); }, {}, 1000, nullptr);
        QCOMPARE(b.source(), u"accountsservice"_s);
        QCOMPARE(b.users()[0].toMap()[u"login"_s].toString(), u"elu"_s);
        QCOMPARE(b.users()[0].toMap()[u"name"_s].toString(), u"elu"_s);
        QVERIFY(b.users()[0].toMap()[u"current"_s].toBool());
        UsersBackend fallback([] { return QVariantList(); }, [&] { return u; }, {}, 1002, nullptr);
        QCOMPARE(fallback.source(), u"passwd"_s);
        QCOMPARE(fallback.users()[0].toMap()[u"login"_s].toString(), u"sam"_s);
    }

    void inputDevices()
    {
        auto bus = std::make_unique<FakeBus>();
        FakeBus *b = bus.get();
        b->devs[u"event9"_s] = mouseProps(u"keyd virtual pointer"_s, false, true);
        b->devs[u"event4"_s] = mouseProps(u"Razer Basilisk"_s);
        b->devs[u"event5"_s] = mouseProps(u"Razer Basilisk Keyboard"_s, true);
        b->devs[u"event5"_s][u"supportsLeftHanded"_s] = false;
        b->devs[u"event1"_s] = {{u"name"_s, u"Power Button"_s}, {u"pointer"_s, false}};
        InputDevices in(std::move(bus), false, nullptr);
        QVERIFY(in.available());
        QVERIFY(in.hasMouse());
        QVERIFY(!in.hasTouchpad());
        QCOMPARE(in.mouse()[u"name"_s].toString(), u"Razer Basilisk"_s);   // the real mouse, not keyd/keyboard
        QCOMPARE(in.mouseNames(), QStringList{u"Razer Basilisk"_s});
        // written to every mouse that supports it, in KWin's D-Bus type (JS 0 -> double)
        QCOMPARE(in.setMouse(u"pointerAcceleration"_s, 0), 3);
        QVERIFY(b->writes.contains(u"event4.pointerAcceleration=0:double"_s));
        QCOMPARE(in.setMouse(u"leftHanded"_s, true), 2);   // event5 doesn't support it
        QVERIFY(in.mouse()[u"leftHanded"_s].toBool());
        QCOMPARE(in.setMouse(u"tapToClick"_s, true), 0);  // mice have no such property here
        QCOMPARE(in.setTouchpad(u"tapToClick"_s, true), 0);

        auto tbus = std::make_unique<FakeBus>();
        tbus->devs[u"event7"_s] = {{u"name"_s, u"SynPS/2 Touchpad"_s}, {u"pointer"_s, true}, {u"touchpad"_s, true},
                                   {u"tapToClick"_s, false}, {u"supportsClickMethodClickfinger"_s, true}, {u"clickMethodClickfinger"_s, false}};
        InputDevices tp(std::move(tbus), false, nullptr);
        QVERIFY(tp.hasTouchpad());
        QVERIFY(!tp.hasMouse());
        QCOMPARE(tp.setTouchpad(u"tapToClick"_s, true), 1);
        QVERIFY(tp.touchpad()[u"tapToClick"_s].toBool());

        QCOMPARE(in.doubleClickInterval(), 400);
        in.setDoubleClickInterval(600);
        QCOMPARE(in.doubleClickInterval(), 600);
        InputDevices empty(std::make_unique<FakeBus>(), false, nullptr);
        QVERIFY(!empty.available() && !empty.hasMouse());
    }
};

QTEST_GUILESS_MAIN(TestSettingsBackends)
#include "tst_settingsbackends.moc"
