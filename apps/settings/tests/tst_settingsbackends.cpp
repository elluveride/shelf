// Settings backends for Accessibility, Spotlight, Privacy & Security, Users & Groups, Mouse/Trackpad, Sound, Keyboard,
// Night Shift, Lock Screen/Battery and Desktop & Dock (KWin): parsers and
// write paths against fakes and a temp XDG_CONFIG_HOME. Nothing here touches the real system: no processes run
// (FakeRunner), no D-Bus calls are made (fake stores/buses), and config writes go to a temp dir with notify off.
#include "accessibility.h"
#include "audio.h"
#include "commandrunner.h"
#include "keyboard.h"
#include "nightshift.h"
#include "nightuntil.h"
#include "power.h"
#include "settings.h"
#include "windowmanager.h"
#include "inputdevices.h"
#include "kdeconfig.h"
#include "pointertheme.h"
#include "privacy.h"
#include "spotlightindex.h"
#include "systempanes.h"
#include "users.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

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

struct FakeLevel : LevelSource {
    QString source;
    Level level;
    int starts = 0;
    bool on = false;
    void start(const QString &s, Level l) override { source = s; level = std::move(l); ++starts; on = true; }
    void stop() override { on = false; }
    bool running() const override { return on; }
};

const char *kSinks = R"([
 {"index":56,"state":"RUNNING","name":"alsa_output.pci-0000_07_00.6.analog-stereo","description":"Ryzen HD Audio Controller Analog Stereo",
  "mute":false,"volume":{"front-left":{"value":32768,"value_percent":"50%"},"front-right":{"value":32768,"value_percent":"50%"}},
  "monitor_source":"alsa_output.pci-0000_07_00.6.analog-stereo.monitor","properties":{"device.bus":"pci"}},
 {"index":57,"name":"alsa_output.pci-0000_01_00.1.hdmi-stereo","description":"GA106 HDMI","mute":true,
  "volume":{"mono":{"value":65536}},"monitor_source":"alsa_output.pci-0000_01_00.1.hdmi-stereo.monitor","properties":{}}])";
const char *kSources = R"([
 {"name":"alsa_output.pci-0000_07_00.6.analog-stereo.monitor","description":"Monitor of Ryzen","mute":false,
  "volume":{"mono":{"value":65536}},"properties":{"device.class":"monitor"}},
 {"name":"alsa_input.usb-FDUCE.analog-stereo","description":"FDUCE PRO AUDIO Analog Stereo","mute":false,
  "volume":{"front-left":{"value":49152},"front-right":{"value":49152}},"properties":{"device.class":"sound","device.bus":"usb"}}])";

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
        qputenv("SHELF_OWN_ART", "/none");   // its alert sounds have other names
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
        QVERIFY(a.shakeToLocate());
        a.setShakeToLocate(false);
        QVERIFY(!a.shakeToLocate() && readAll(m_config.filePath(u"kwinrc"_s)).contains(u"shakecursorEnabled=false"_s));
        a.setShakeToLocate(true);
        effectCalls.clear();
        a.setZoomEnabled(false);
        QVERIFY(!a.zoomEnabled());
        QCOMPARE(effectCalls.filter(u"unloadEffect zoom"_s).size(), 1);
        a.setZoomEnabled(true);
        QCOMPARE(effectCalls.filter(u"loadEffect zoom"_s).size(), 2);   // "loadEffect" + "unloadEffect" both match
        QVERIFY(spy.count() >= 3);
        // Ctrl + scrolling: off until it is switched on, which loads the effect if need be
        QCOMPARE(a.scrollZoom(), QString());
        a.setZoomEnabled(false);
        a.setScrollZoom(u"ctrl"_s);
        QVERIFY(a.zoomEnabled());
        QCOMPARE(a.scrollZoom(), u"ctrl"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Effect-zoom"_s, u"PointerAxisGestureModifiers"_s), u"Ctrl"_s);
        effectCalls.clear();
        a.setScrollZoom(u"meta"_s);
        QCOMPARE(a.scrollZoom(), u"meta"_s);
        QVERIFY(effectCalls.contains(u"reconfigureEffect zoom"_s));
        a.setScrollZoom({});
        QCOMPARE(a.scrollZoom(), QString());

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

    void pointerColours()
    {
        // one 2 x 2 picture: black, white, shadow, colour
        const auto word = [](quint32 v) { QByteArray b(4, 0); qToLittleEndian(v, b.data()); return b; };
        const auto xcursor = [&](const QList<quint32> &px) {
            QByteArray f = "Xcur" + word(16) + word(0x10000) + word(1) + word(0xfffd0002) + word(2) + word(28)
                + word(36) + word(0xfffd0002) + word(2) + word(1) + word(2) + word(2) + word(0) + word(0) + word(0);
            for (quint32 p : px) f += word(p);
            return f;
        };
        const QByteArray plain = xcursor({0xff000000, 0xffffffff, 0x40000000, 0xff00b050});
        const QColor red(u"#ff0000"_s), blue(u"#0000ff"_s);
        QCOMPARE(PointerTheme::recoloured(plain, red, blue), xcursor({0xffff0000, 0xff0000ff, 0x40000000, 0xff00b050}));
        QCOMPARE(PointerTheme::recoloured(plain, Qt::black, Qt::white), plain);
        QVERIFY(PointerTheme::recoloured("not a cursor", red, blue).isEmpty());
        for (qsizetype n = 0; n < plain.size(); ++n)   // cut off anywhere: refused, not read past the end
            QVERIFY(PointerTheme::recoloured(plain.left(n), red, blue).isEmpty());

        QTemporaryDir d;
        const QString theme = d.filePath(u"Shelf"_s), icons = d.filePath(u"icons"_s);
        QVERIFY(QDir().mkpath(theme + u"/cursors"_s));
        for (const QString &n : {u"default"_s, u"left_ptr"_s}) {
            QFile f(theme + u"/cursors/"_s + n);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(plain) == plain.size());
        }
        QVERIFY(PointerTheme::create(d.filePath(u"none"_s), icons, red, blue).isEmpty());
        const QString first = PointerTheme::create(theme, icons, red, blue);
        QCOMPARE(first, u"ShelfPointer-ff0000-0000ff"_s);
        QCOMPARE(QFileInfo(icons + u'/' + first + u"/cursors/left_ptr"_s).size(), plain.size());
        QVERIFY(QDir(icons).mkpath(u"Other"_s));
        const QString second = PointerTheme::create(theme, icons, blue, red);
        PointerTheme::removeOthers(icons, second);
        QCOMPARE(QDir(icons).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden), (QStringList{u"Other"_s, second}));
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
        const QString passwd = u"root:x:0:0::/root:/usr/bin/bash\nkim:x:1000:1000:Taylor,,,:/home/kim:/usr/bin/zsh\n"
                               u"guest:x:1001:1001::/home/guest:/usr/bin/nologin\nsam:x:1002:1002:Sam:/home/sam:/bin/bash\n"
                               u"nobody:x:65534:65534:Kernel Overflow User:/:/usr/bin/nologin\n"_s;
        const QString group = u"wheel:x:998:kim\nusers:x:984:kim,sam\n"_s;
        const QVariantList u = UsersBackend::parsePasswd(passwd, group);
        QCOMPARE(u.size(), 2);
        QCOMPARE(u[0].toMap()[u"login"_s].toString(), u"kim"_s);
        QCOMPARE(u[0].toMap()[u"name"_s].toString(), u"Taylor"_s);
        QVERIFY(u[0].toMap()[u"admin"_s].toBool());
        QVERIFY(!u[1].toMap()[u"admin"_s].toBool());
        QCOMPARE(UsersBackend::parseSddmAutologin({u"[General]\nUser=x\n[Autologin]\nUser=kim\nSession=shelf\n"_s, u"[Theme]\n"_s}), u"kim"_s);
        QCOMPARE(UsersBackend::parseSddmAutologin({u"[Autologin]\nUser=kim\n"_s, u"[Autologin]\nUser=\n"_s}), QString());
        QCOMPARE(UsersBackend::parseSddmAutologin({}), QString());

        // AccountsService answer wins; current user sorts first; empty real name falls back to the login
        UsersBackend b([] { return QVariantList{QVariantMap{{u"login"_s, u"sam"_s}, {u"name"_s, u"Sam"_s}, {u"uid"_s, 1002}},
                                                QVariantMap{{u"login"_s, u"kim"_s}, {u"name"_s, QString()}, {u"uid"_s, 1000}, {u"admin"_s, true}}}; },
                       [] { return QVariantList(); }, {}, 1000, nullptr);
        QCOMPARE(b.source(), u"accountsservice"_s);
        QCOMPARE(b.users()[0].toMap()[u"login"_s].toString(), u"kim"_s);
        QCOMPARE(b.users()[0].toMap()[u"name"_s].toString(), u"kim"_s);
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

    void audioParsing()
    {
        const QVariantList sinks = AudioBackend::parseDevices(kSinks, u"alsa_output.pci-0000_07_00.6.analog-stereo"_s);
        QCOMPARE(sinks.size(), 2);
        QCOMPARE(sinks[0].toMap()[u"description"_s].toString(), u"Ryzen HD Audio Controller Analog Stereo"_s);
        QCOMPARE(sinks[0].toMap()[u"volume"_s].toReal(), 0.5);
        QVERIFY(sinks[0].toMap()[u"isDefault"_s].toBool());
        QVERIFY(sinks[1].toMap()[u"muted"_s].toBool());
        const QVariantList sources = AudioBackend::parseDevices(kSources, QString());
        QCOMPARE(sources.size(), 1);   // the monitor is not an input
        QCOMPARE(sources[0].toMap()[u"volume"_s].toReal(), 0.75);
        QVERIFY(AudioBackend::parseDevices("garbage", QString()).isEmpty());

        QByteArray pcm;
        for (qint16 v : {qint16(0), qint16(-16384), qint16(8192), qint16(-32768)}) {
            pcm.append(char(v & 0xff));
            pcm.append(char((v >> 8) & 0xff));
        }
        QCOMPARE(AudioBackend::peak(pcm), 1.0);
        QCOMPARE(AudioBackend::peak(pcm.left(6)), 16384 / 32767.0);
        QCOMPARE(AudioBackend::peak(QByteArray()), 0.0);
    }

    void audioBackend()
    {
        FakeRunner r;
        r.programs = {u"pactl"_s, u"pw-play"_s};
        r.answers[u"pactl get-default-sink"_s] = {0, u"alsa_output.pci-0000_07_00.6.analog-stereo\n"_s};
        r.answers[u"pactl get-default-source"_s] = {0, u"alsa_input.usb-FDUCE.analog-stereo\n"_s};
        r.answers[u"pactl -f json list sinks"_s] = {0, QString::fromUtf8(kSinks)};
        r.answers[u"pactl -f json list sources"_s] = {0, QString::fromUtf8(kSources)};
        r.answers[u"pactl set-default-sink alsa_output.pci-0000_01_00.1.hdmi-stereo"_s] = {0, QString()};
        auto level = std::make_unique<FakeLevel>();
        FakeLevel *lv = level.get();
        AudioBackend a(&r, std::move(level), nullptr);
        QVERIFY(a.available());
        QCOMPARE(a.outputs().size(), 2);
        QCOMPARE(a.inputs().size(), 1);
        QCOMPARE(a.outputVolume(), 0.5);
        QVERIFY(!a.outputMuted());
        QCOMPARE(a.inputVolume(), 0.75);

        // switching the output: set-default-sink, then a fresh read
        r.calls.clear();
        r.answers[u"pactl get-default-sink"_s] = {0, u"alsa_output.pci-0000_01_00.1.hdmi-stereo\n"_s};
        a.setDefaultOutput(u"alsa_output.pci-0000_01_00.1.hdmi-stereo"_s);
        QCOMPARE(r.calls.first(), u"pactl set-default-sink alsa_output.pci-0000_01_00.1.hdmi-stereo"_s);
        QCOMPARE(a.defaultOutput(), u"alsa_output.pci-0000_01_00.1.hdmi-stereo"_s);
        QVERIFY(a.outputMuted());
        a.setDefaultOutput(u"--bogus"_s);   // never an option
        QVERIFY(!r.calls.contains(u"pactl set-default-sink --bogus"_s));

        // volume drags settle into one call
        r.calls.clear();
        a.setOutputVolume(0.3);
        a.setOutputVolume(0.42);
        QCOMPARE(a.outputVolume(), 0.42);
        QTRY_COMPARE(r.calls.filter(u"set-sink-volume"_s).size(), 1);
        QCOMPARE(r.calls.filter(u"set-sink-volume"_s).first(), u"pactl set-sink-volume alsa_output.pci-0000_01_00.1.hdmi-stereo 42%"_s);
        a.setOutputMuted(false);
        QVERIFY(r.calls.contains(u"pactl set-sink-mute alsa_output.pci-0000_01_00.1.hdmi-stereo 0"_s));
        a.setInputVolume(0.9);
        QTRY_VERIFY(r.calls.contains(u"pactl set-source-volume alsa_input.usb-FDUCE.analog-stereo 90%"_s));

        // the level meter runs only while metering, on the default input
        QVERIFY(!lv->on);
        QSignalSpy levelSpy(&a, &AudioBackend::levelChanged);
        a.setMetering(true);
        QVERIFY(lv->on);
        QCOMPARE(lv->source, u"alsa_input.usb-FDUCE.analog-stereo"_s);
        lv->level(0.8);
        QCOMPARE(a.inputLevel(), 0.8);
        lv->level(0.0);
        QVERIFY(a.inputLevel() > 0 && a.inputLevel() < 0.8);   // slow release
        a.setMetering(false);
        QVERIFY(!lv->on);
        QCOMPARE(a.inputLevel(), 0.0);
        QVERIFY(levelSpy.count() >= 3);

        // alert preview through the asset pack's file, at the chosen volume/device
        QTemporaryDir data;
        qputenv("XDG_DATA_HOME", data.path().toLocal8Bit());
        QDir().mkpath(data.filePath(u"sounds/shelf/stereo"_s));
        QFile snd(data.filePath(u"sounds/shelf/stereo/shelf-tink.oga"_s));
        QVERIFY(snd.open(QIODevice::WriteOnly));
        snd.close();
        r.calls.clear();
        a.playAlert(u"tink"_s, 0.5, u"sink1"_s);
        QCOMPARE(r.calls.size(), 1);
        QCOMPARE(r.calls.first(), u"pw-play --volume=0.50 --target=sink1 "_s + snd.fileName());
        a.playAlert(u"../../x"_s, 1, QString());
        QCOMPARE(r.calls.size(), 1);

        FakeRunner none;
        AudioBackend off(&none, std::make_unique<FakeLevel>(), nullptr);
        QVERIFY(!off.available());
        off.setOutputVolume(0.5);
        QTest::qWait(100);
        QVERIFY(none.calls.isEmpty());
    }

    void keyboard()
    {
        int reconfigures = 0;
        QTemporaryDir d;
        QFile lst(d.filePath(u"evdev.lst"_s));
        QVERIFY(lst.open(QIODevice::WriteOnly));
        lst.write("! model\n  pc105  Generic 105-key PC\n\n! layout\n  us              English (US)\n  de              German\n  ru              Russian\n  fr              French\n  es              Spanish\n  ch              German (Switzerland, Swiss)\n\n"
                  "! variant\n  nodeadkeys      de: German (no dead keys)\n  intl            us: English (US, intl., with dead keys)\n");
        lst.close();
        KeyboardBackend k([&] { ++reconfigures; }, false, lst.fileName(), nullptr);
        // KWin's defaults: repeat on, 25/s, 600 ms
        QVERIFY(k.repeatEnabled());
        QCOMPARE(k.rateIndex(), 5);
        QCOMPARE(k.delayIndex(), 3);
        k.setRateIndex(6);
        QCOMPARE(KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatRate"_s), u"33"_s);
        QCOMPARE(k.rateIndex(), 6);
        k.setRateIndex(0);   // Off
        QCOMPARE(KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"KeyRepeat"_s), u"nothing"_s);
        QVERIFY(!k.repeatEnabled());
        QCOMPARE(k.rateIndex(), 0);
        k.setRateIndex(2);
        QVERIFY(k.repeatEnabled());
        QCOMPARE(KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatRate"_s), u"6"_s);
        k.setDelayIndex(6);
        QCOMPARE(KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatDelay"_s), u"150"_s);
        QCOMPARE(reconfigures, 4);
        k.setDelayIndex(6);   // unchanged: no write, no reconfigure
        QCOMPARE(reconfigures, 4);
        KdeConfig::write(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatRate"_s, 24.5, false);   // KDE's own odd values snap
        QCOMPARE(k.rateIndex(), 5);

        // input sources from kxkbrc, named by evdev.lst
        QCOMPARE(k.inputSourcesText(), u"U.S."_s);   // no kxkbrc: KWin's us fallback
        KdeConfig::write(u"kxkbrc"_s, u"Layout"_s, u"LayoutList"_s, u"us,de"_s, false);
        KdeConfig::write(u"kxkbrc"_s, u"Layout"_s, u"VariantList"_s, u"intl,nodeadkeys"_s, false);
        QCOMPARE(k.inputSourcesText(), u"English (US, intl., with dead keys), German (no dead keys)"_s);
        KdeConfig::write(u"kxkbrc"_s, u"Layout"_s, u"Use"_s, false, false);
        QCOMPARE(k.inputSourcesText(), u"U.S."_s);
        // the list is edited here
        QVERIFY(k.addSource(u"ru"_s));
        QCOMPARE(KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"LayoutList"_s), u"us,ru"_s);
        QCOMPARE(KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"Use"_s), u"true"_s);
        QVERIFY(!k.addSource(u"ru"_s) && !k.addSource(u"no such"_s));
        QVERIFY(!k.canRemoveSource(0) && !k.removeSource(0));   // Russian alone can't type a password
        QVERIFY(k.canRemoveSource(1));
        QVERIFY(k.addSource(u"de(nodeadkeys)"_s));
        QVERIFY(k.moveSource(2, 0));
        QCOMPARE(KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"LayoutList"_s), u"de,us,ru"_s);
        QCOMPARE(KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"VariantList"_s), u"nodeadkeys,,"_s);
        QVERIFY(k.addSource(u"fr"_s));
        QVERIFY(!k.canAddSource() && !k.addSource(u"es"_s));   // xkb has four groups
        QVERIFY(k.removeSource(3) && k.removeSource(2) && k.removeSource(0));
        QCOMPARE(k.inputSourcesText(), u"U.S."_s);
        const QVariantList swiss = k.otherSources(u"swiss"_s);
        QVERIFY(!swiss.isEmpty());
        QVERIFY(swiss.first().toMap().value(u"name"_s).toString().contains(u"Swiss"_s, Qt::CaseInsensitive));

        const QString rc = u"[kwin]\n_k_friendly_name=KWin\nExpose=Ctrl+F9,Ctrl+F9,Toggle Present Windows (Current desktop)\n"
                           u"view_zoom_in=Meta++\\tMeta+=,Meta++\\tMeta+=,Zoom In\nShow Desktop=none,Meta+D,Peek at Desktop\nMoveZoomDown=Meta+Down,none,MoveZoomDown\n"
            "[kwin][$InverseAction]\nSwitch One Desktop Up=Switch One Desktop Down\nview_zoom_in=view_zoom_out\n"
                           u"[shelf-shell]\nspotlight=Meta+Space,Meta+Space,Spotlight (Search, or Ask)\n"
                           u"[services][org.kde.konsole.desktop]\n_launch=Ctrl+Alt+T\n"_s;
        const QVariantList sc = KeyboardBackend::parseShortcuts(rc);
        QCOMPARE(sc.size(), 4);
        QCOMPARE(sc[0].toMap()[u"componentName"_s].toString(), u"Windows and Spaces"_s);
        QCOMPARE(sc[0].toMap()[u"shortcut"_s].toString(), u"⌃F9"_s);
        QCOMPARE(sc[1].toMap()[u"shortcut"_s].toString(), u"⌘+"_s);
        QCOMPARE(sc[2].toMap()[u"description"_s].toString(), u"Spotlight (Search, or Ask)"_s);
        QCOMPARE(sc[3].toMap()[u"component"_s].toString(), u"org.kde.konsole.desktop"_s);
        QCOMPARE(sc[3].toMap()[u"shortcut"_s].toString(), u"⌃⌥T"_s);
        QCOMPARE(KeyboardBackend::nearestIndex(KeyboardBackend::delayStops(), 660), 3);
    }

    void nightShift()
    {
        QStringList calls;
        QVariantMap live{{u"available"_s, true}, {u"running"_s, false}, {u"currentTemperature"_s, 6500u}};
        NightShiftBackend n([&](const QString &m, const QVariantList &args) -> QVariantMap {
            calls << m + (args.isEmpty() ? QString() : u' ' + args.first().toString());
            return m == u"GetAll" ? live : QVariantMap{{u"ok"_s, true}};
        }, false, nullptr);
        QVERIFY(n.live() && n.available());
        QCOMPARE(n.schedule(), u"off"_s);   // KWin's default
        QCOMPARE(n.temperature(), 4500);
        n.setSchedule(u"sunset"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Active"_s), u"true"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Mode"_s), u"DarkLight"_s);
        QCOMPARE(KdeConfig::read(u"knighttimerc"_s, u"General"_s, u"Source"_s), u"Location"_s);
        QCOMPARE(n.schedule(), u"sunset"_s);
        n.setSchedule(u"custom"_s);
        QCOMPARE(n.schedule(), u"custom"_s);
        QCOMPARE(KdeConfig::read(u"knighttimerc"_s, u"Times"_s, u"SunsetStart"_s), u"22:00:00"_s);
        n.setFrom(u"21:30"_s);
        n.setTo(u"06:45"_s);
        n.setTo(u"25:00"_s);   // ignored
        QCOMPARE(n.from(), u"21:30"_s);
        QCOMPARE(n.to(), u"06:45"_s);
        QCOMPARE(KdeConfig::read(u"knighttimerc"_s, u"Times"_s, u"SunriseStart"_s), u"06:45:00"_s);
        n.setSchedule(u"always"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Mode"_s), u"Constant"_s);
        n.setSchedule(u"off"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Active"_s), u"false"_s);
        n.setTemperature(3333);
        QCOMPARE(n.temperature(), 3300);
        n.setTemperature(100);
        QCOMPARE(n.temperature(), n.warmest());
        n.preview(3000);
        n.stopPreview();
        QVERIFY(calls.contains(u"preview 3000"_s));
        QVERIFY(calls.contains(u"stopPreview"_s));

        NightShiftBackend dead([](const QString &, const QVariantList &) { return QVariantMap(); }, false, nullptr);
        QVERIFY(!dead.live());
        QVERIFY(dead.available());   // config still editable without KWin
        dead.preview(3000);          // no KWin: no call
    }

    void nightShiftUntilTomorrow()
    {
        const QDate d(2026, 12, 29);
        QCOMPARE(NightUntil::next(QTime(7, 0), QDateTime(d, QTime(23, 0))), QDateTime(d.addDays(1), QTime(7, 0)));
        QCOMPARE(NightUntil::next(QTime(7, 0), QDateTime(d, QTime(2, 0))), QDateTime(d, QTime(7, 0)));
        QCOMPARE(NightUntil::next(QTime(7, 0), QDateTime(d, QTime(7, 0))), QDateTime(d.addDays(1), QTime(7, 0)));

        NightShiftBackend n([](const QString &, const QVariantList &) { return QVariantMap{{u"available"_s, true}}; }, false, nullptr);
        const auto kwin = [] { return KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Active"_s) + u' ' + KdeConfig::read(u"kwinrc"_s, u"NightColor"_s, u"Mode"_s); };
        n.setSchedule(u"custom"_s);
        QVERIFY(!n.untilTomorrow());
        n.setUntilTomorrow(true);
        QVERIFY(n.untilTomorrow());
        QCOMPARE(kwin(), u"true Constant"_s);
        QCOMPARE(n.schedule(), u"custom"_s);   // the pane goes on showing the schedule
        QCOMPARE(n.until().time().toString(u"HH:mm"_s), n.to());
        n.setUntilTomorrow(false);
        QCOMPARE(kwin(), u"true DarkLight"_s);
        QCOMPARE(n.schedule(), u"custom"_s);

        // the shell: not yet, then over
        n.setUntilTomorrow(true);
        {
            NightUntil::Watch early;
            QVERIFY(n.untilTomorrow());
        }
        KdeConfig::write(NightUntil::file(), u"Until"_s, u"At"_s, QDateTime::currentDateTime().addSecs(-60).toString(Qt::ISODate), false);
        NightUntil::Watch late;
        QVERIFY(!n.untilTomorrow());
        QCOMPARE(kwin(), u"true DarkLight"_s);

        // another schedule chosen meanwhile counts, and nothing comes back later
        n.setSchedule(u"off"_s);
        n.setUntilTomorrow(true);
        QCOMPARE(n.schedule(), u"off"_s);
        n.setSchedule(u"always"_s);
        QVERIFY(!n.untilTomorrow());
        QCOMPARE(kwin(), u"true Constant"_s);
        late.check();
        QCOMPARE(kwin(), u"true Constant"_s);
        n.setSchedule(u"off"_s);
    }

    void powerAndLock()
    {
        QStringList daemons;
        FakeRunner r;
        r.programs = {u"powerprofilesctl"_s};
        r.answers[u"powerprofilesctl get"_s] = {0, u"balanced\n"_s};
        r.answers[u"powerprofilesctl set power-saver"_s] = {0, QString()};
        QTemporaryDir sys;
        QDir().mkpath(sys.filePath(u"BAT0"_s));
        auto put = [&](const QString &f, const char *v) { QFile x(sys.filePath(f)); QVERIFY(x.open(QIODevice::WriteOnly)); x.write(v); };
        put(u"BAT0/energy_full"_s, "45000000\n");
        put(u"BAT0/energy_full_design"_s, "50000000\n");
        PowerBackend p(&r, [&](const QString &w) { daemons << w; }, false, sys.path(), nullptr);
        QCOMPARE(p.maximumCapacity(), 90);
        QVERIFY(p.hasPowerProfiles());
        QVERIFY(!p.lowPowerMode());
        r.answers[u"powerprofilesctl get"_s] = {0, u"power-saver\n"_s};
        p.setLowPowerMode(true);
        QVERIFY(r.calls.contains(u"powerprofilesctl set power-saver"_s));
        QVERIFY(p.lowPowerMode());

        // KDE defaults when nothing is set: lock after 5 min, display off after 10, password after 5 s
        QCOMPARE(p.screenSaverMinutes(), 5);
        QCOMPARE(p.displayOffMinutes(), 10);
        QCOMPARE(p.passwordGraceSeconds(), 5);
        p.setScreenSaverMinutes(0);
        QCOMPARE(KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"Autolock"_s), u"false"_s);
        QCOMPARE(p.screenSaverMinutes(), 0);
        p.setScreenSaverMinutes(20);
        QCOMPARE(KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"Timeout"_s), u"20"_s);
        QCOMPARE(p.screenSaverMinutes(), 20);
        p.setDisplayOffMinutes(30);
        QCOMPARE(KdeConfig::read(u"powerdevilrc"_s, u"AC/Display"_s, u"TurnOffDisplayIdleTimeoutSec"_s), u"1800"_s);
        QVERIFY(readAll(m_config.filePath(u"powerdevilrc"_s)).contains(u"[AC][Display]"_s));
        p.setDisplayOffMinutes(0);
        QCOMPARE(p.displayOffMinutes(), 0);
        p.setPasswordGraceSeconds(0);
        QCOMPARE(p.passwordGraceSeconds(), 0);
        p.setPasswordGraceSeconds(-1);
        QCOMPARE(KdeConfig::read(u"kscreenlockerrc"_s, u"Daemon"_s, u"RequirePassword"_s), u"false"_s);
        QCOMPARE(p.passwordGraceSeconds(), -1);
        p.setPasswordGraceSeconds(3600);
        QCOMPARE(p.passwordGraceSeconds(), 3600);
        QCOMPARE(daemons, (QStringList{u"screensaver"_s, u"screensaver"_s, u"powerdevil"_s, u"powerdevil"_s,
                                       u"screensaver"_s, u"screensaver"_s, u"screensaver"_s}));

        FakeRunner bare;
        QTemporaryDir empty;
        PowerBackend none(&bare, {}, false, empty.path(), nullptr);
        QVERIFY(!none.hasPowerProfiles());
        QCOMPARE(none.maximumCapacity(), -1);
        none.setLowPowerMode(true);
        QVERIFY(bare.calls.isEmpty());
    }

    void windowManager()
    {
        QStringList calls;
        WindowManagerBackend w([&](const QString &m, const QString &a) { calls << m + u' ' + a; return 1; }, false, nullptr);
        QCOMPARE(w.minimizeEffect(), u"scale"_s);   // KWin default: Squash
        QCOMPARE(w.titlebarDoubleClick(), u"zoom"_s);
        w.setMinimizeEffect(u"genie"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"shelf-genieEnabled"_s), u"true"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Effect-shelf-genie"_s, u"Mode"_s), u"genie"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"magiclampEnabled"_s), u"false"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"squashEnabled"_s), u"false"_s);
        QCOMPARE(calls, (QStringList{u"unloadEffect magiclamp"_s, u"unloadEffect squash"_s, u"loadEffect shelf-genie"_s,
                                     u"reconfigureEffect shelf-genie"_s}));
        QCOMPARE(w.minimizeEffect(), u"genie"_s);
        w.setMinimizeEffect(u"scale"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Effect-shelf-genie"_s, u"Mode"_s), u"scale"_s);
        QCOMPARE(w.minimizeEffect(), u"scale"_s);
        w.setMinimizeEffect(u"none"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"shelf-genieEnabled"_s), u"false"_s);
        QCOMPARE(w.minimizeEffect(), u"none"_s);
        w.setTitlebarDoubleClick(u"minimize"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Windows"_s, u"TitlebarDoubleClickCommand"_s), u"Minimize"_s);
        QVERIFY(calls.contains(u"reconfigure "_s));
        w.setTitlebarDoubleClick(u"none"_s);
        QCOMPARE(w.titlebarDoubleClick(), u"none"_s);
        calls.clear();
        QVERIFY(!w.separateSpaces());   // KWin's own default; Shelf's session turns it on
        w.setSeparateSpaces(true);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Windows"_s, u"PerOutputVirtualDesktops"_s), u"true"_s);
        QCOMPARE(calls, QStringList{u"reconfigure "_s});
        w.setSeparateSpaces(true);      // nothing new: KWin isn't bothered
        QCOMPARE(calls.size(), 1);
        w.setSeparateSpaces(false);
        QVERIFY(!w.separateSpaces());
        calls.clear();
        QCOMPARE(w.glassQuality(), u"auto"_s);
        w.setGlassQuality(u"reduced"_s);
        QCOMPARE(KdeConfig::read(u"kwinrc"_s, u"Effect-shelf-glass"_s, u"Quality"_s), u"reduced"_s);
        QCOMPARE(calls, QStringList{u"reconfigureEffect shelf-glass"_s});
        w.setGlassQuality(u"best"_s);   // not offered
        w.setGlassQuality(u"reduced"_s);
        QCOMPARE(calls.size(), 1);
        w.setGlassQuality(u"auto"_s);
        QCOMPARE(w.glassQuality(), u"auto"_s);
        w.setTitlebarDoubleClick(u"shade"_s);   // not offered
        QCOMPARE(w.titlebarDoubleClick(), u"none"_s);
    }

    void loginItems()
    {
        QTemporaryDir t{QDir::currentPath() + u"/shelf-login-XXXXXX"_s};
        qputenv("XDG_DATA_HOME", t.filePath(u"data"_s).toUtf8());
        const QString dir = t.filePath(u"autostart"_s), apps = t.filePath(u"apps"_s);
        QDir().mkpath(apps);
        QDir().mkpath(t.filePath(u"data"_s));
        const auto put = [](const QString &p, const QByteArray &b) { QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(b); };
        const auto get = [](const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        put(apps + u"/calc.desktop"_s, "[Desktop Entry]\nType=Application\nName=Calc\nExec=true\n[Desktop Action x]\nName=X\nExec=true\n");
        LoginItems l(dir, {apps}, nullptr);
        QVERIFY(l.items().isEmpty());
        QCOMPARE(l.apps().size(), 1);
        QVERIFY(l.add(u"calc"_s));
        QCOMPARE(l.items().size(), 1);
        QVERIFY(l.apps().isEmpty());
        QVERIFY(l.setEnabled(u"calc"_s, false));
        QCOMPARE(l.items().at(0).toMap().value(u"enabled"_s).toBool(), false);
        QCOMPARE(l.items().at(0).toMap().value(u"name"_s).toString(), u"Calc"_s);
        QVERIFY(get(dir + u"/calc.desktop"_s).contains("[Desktop Action x]\nName=X\nExec=true"));   // the rest is untouched
        QVERIFY(l.setEnabled(u"calc"_s, true));
        QVERIFY(!get(dir + u"/calc.desktop"_s).contains("Hidden="));
        QVERIFY(l.remove(u"calc"_s));
        QVERIFY(l.items().isEmpty());
        QVERIFY(QFile::exists(t.filePath(u"data/Trash/files/calc.desktop"_s)));
        QVERIFY(QFile::exists(apps + u"/calc.desktop"_s));
        QVERIFY(!l.remove(u"../apps/calc"_s));
    }
    void backgroundActivity()
    {
        QTemporaryDir t{QDir::currentPath() + u"/shelf-login-XXXXXX"_s};
        const QString user = t.filePath(u"autostart"_s), etc = t.filePath(u"etc"_s), units = t.filePath(u"units"_s);
        const auto put = [](const QString &p, const QByteArray &b) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(b); };
        put(etc + u"/tray.desktop"_s, "[Desktop Entry]\nType=Application\nName=Tray\nExec=true\n");
        put(etc + u"/part.desktop"_s, "[Desktop Entry]\nType=Application\nName=Part\nExec=true\nX-KDE-autostart-phase=1\n");
        put(units + u"/sync.service"_s, "[Unit]\nDescription=Sync\n");
        QDir().mkpath(units + u"/default.target.wants"_s);
        const QString link = units + u"/default.target.wants/sync.service"_s;
        QVERIFY(QFile::link(units + u"/sync.service"_s, link));
        FakeRunner r;
        LoginItems l(BackgroundItems::Dirs{{user, etc}, {units}, {units}}, {}, &r, nullptr);
        QCOMPARE(l.background().size(), 2);   // not a part of the desktop
        const auto row = [&l](int i) { return l.background().at(i).toMap(); };
        QCOMPARE(row(0).value(u"name"_s).toString(), u"Sync"_s);
        QVERIFY(l.setBackground(u"tray"_s, true, false));
        QCOMPARE(row(1).value(u"enabled"_s).toBool(), false);
        QVERIFY(l.items().isEmpty());   // not a second time under Open at Login
        QVERIFY(l.setBackground(u"tray"_s, true, true));
        QCOMPARE(row(1).value(u"enabled"_s).toBool(), true);
        QFile::remove(link);
        QVERIFY(l.setBackground(u"sync.service"_s, false, false));
        QVERIFY(r.calls.contains(u"systemctl --user disable --now -- sync.service"_s));
        QTRY_COMPARE(l.background().size(), 2);   // still there, to turn it on again
        QCOMPARE(row(0).value(u"enabled"_s).toBool(), false);
        QVERIFY(l.setBackground(u"sync.service"_s, false, true));
        QVERIFY(r.calls.contains(u"systemctl --user enable --now -- sync.service"_s));
        QVERIFY(!l.setBackground(u"--root"_s, false, true));
        QVERIFY(!l.setBackground(u"other.service"_s, false, false));
    }
    void softwareUpdate()
    {
        FakeRunner r;
        r.programs = {u"checkupdates"_s, u"pacman"_s, u"flatpak"_s};
        r.answers[u"checkupdates --nocolor"_s] = {0, u"linux 7.3.7-1 -> 7.3.8-1\nqt6-base 6.12.1-1 -> 6.12.2-1\nold 1-1 -> 2-1 [ignored]\n"_s};
        r.answers[u"flatpak remote-ls --updates --columns=name,version"_s] = {0, u"Zen\t1.26\n"_s};
        SoftwareUpdate u(&r, nullptr);
        u.check();
        QVERIFY(u.checked() && !u.checking() && u.problem().isEmpty());
        QCOMPARE(u.packages().size(), 2);
        QCOMPARE(u.rebuildFor(), u"Qt 6.12.2"_s);
        QCOMPARE(SoftwareUpdate::rebuildFor(SoftwareUpdate::parsePackages(u"kwin 6.8.4-1 -> 6.8.5-1\nqt6-base 6.12.1-1 -> 6.13.0-2\nkwin-x11 1-1 -> 2-1\n"_s)),
                 u"KWin 6.8.5 and Qt 6.13.0"_s);
        QVERIFY(SoftwareUpdate::rebuildFor(SoftwareUpdate::parsePackages(u"linux 7.3.7-1 -> 7.3.8-1\nqt6-svg 1-1 -> 2-1\n"_s)).isEmpty());
        QCOMPARE(SoftwareUpdate::installCommand(false).last(), u"-Syu"_s);
        QVERIFY(SoftwareUpdate::installCommand(true).last().startsWith(u"shelf-update;"_s));
        QCOMPARE(u.packages().at(0).toMap().value(u"to"_s).toString(), u"7.3.8-1"_s);
        QCOMPARE(u.flatpaks().at(0).toMap().value(u"name"_s).toString(), u"Zen"_s);
        r.answers[u"checkupdates --nocolor"_s] = {2, {}};   // none
        u.check();
        QVERIFY(u.packages().isEmpty() && u.problem().isEmpty());
        QVERIFY(u.rebuildFor().isEmpty());
        r.answers[u"checkupdates --nocolor"_s] = {1, {}};   // no network
        u.check();
        QVERIFY(!u.problem().isEmpty());
        r.programs = {u"pacman"_s};
        r.answers[u"pacman -Qu"_s] = {1, {}};
        u.check();
        QVERIFY(u.problem().isEmpty());
        for (const QString &c : std::as_const(r.calls))
            QVERIFY(!c.contains(u"-S"_s));   // checking never installs or syncs
    }
    void appTheme()
    {
        FakeRunner r;
        QVERIFY(!AppTheme(&r, nullptr).available());
        r.programs = {u"shelf-app-theme"_s};
        r.answers[u"shelf-app-theme status"_s] = {0, u"{\"enabled\": false, \"backup\": \"\", \"kvantum\": true, \"flatpak\": false}"_s};
        AppTheme t(&r, nullptr);
        QVERIFY(t.available() && !t.enabled() && t.kvantum() && !t.flatpak());
        QCOMPARE(r.calls, QStringList{u"shelf-app-theme status"_s});   // looking changes nothing
        r.answers[u"shelf-app-theme enable"_s] = {1, {}};
        t.setEnabled(true);
        QVERIFY(!t.busy() && !t.enabled() && !t.problem().isEmpty());
        r.answers[u"shelf-app-theme enable"_s] = {0, {}};
        r.answers[u"shelf-app-theme status"_s] = {0, u"{\"enabled\": true, \"backup\": \"/b\"}"_s};
        t.setEnabled(true);
        QVERIFY(t.enabled() && t.problem().isEmpty());
        QCOMPARE(t.backup(), u"/b"_s);
    }
    void printersSharingBoot()
    {
        FakeRunner r;
        r.programs = {u"lpstat"_s, u"systemctl"_s, u"efibootmgr"_s};
        r.answers[u"lpstat -e -d"_s] = {0, u"Office_Laser\nPhoto\nsystem default destination: Photo\n"_s};
        Printers p(&r, nullptr);
        p.refresh();
        QCOMPARE(p.printers().size(), 2);
        QCOMPARE(p.defaultPrinter(), u"Photo"_s);
        QCOMPARE(p.printers().at(0).toMap().value(u"title"_s).toString(), u"Office Laser"_s);
        r.answers[u"lpstat -e -d"_s] = {0, u"no system default destination\n"_s};
        p.setDefault(u"Office_Laser"_s);
        QVERIFY(r.calls.contains(u"lpoptions -d Office_Laser"_s));
        QVERIFY(p.printers().isEmpty() && p.defaultPrinter().isEmpty());

        r.answers[u"systemctl show --property=Id,LoadState,ActiveState smb.service sshd.service"_s] =
            {0, u"Id=smb.service\nLoadState=not-found\nActiveState=inactive\n\nId=sshd.service\nLoadState=loaded\nActiveState=active\n"_s};
        Sharing s(&r, nullptr);
        s.refresh();
        QCOMPARE(s.services().at(0).toMap().value(u"installed"_s).toBool(), false);
        QCOMPARE(s.services().at(1).toMap().value(u"on"_s).toBool(), true);
        r.calls.clear();
        s.setService(u"sshd.service"_s, false);
        QCOMPARE(r.calls.first(), u"systemctl disable --now sshd.service"_s);
        r.calls.clear();
        s.setService(u"dbus.service"_s, false);   // not one of ours
        QVERIFY(r.calls.isEmpty());
        const auto boot = Sharing::parseBoot(u"BootCurrent: 0002\nBootOrder: 0002,0000\nBoot0000* Windows Boot Manager\tHD(3)\nBoot0002* rEFInd\tHD(1)\nBoot0003  Old disk\tBBS\n"_s);
        QCOMPARE(boot.size(), 2);
        QCOMPARE(boot.at(1).toMap().value(u"name"_s).toString(), u"rEFInd"_s);
        QVERIFY(boot.at(1).toMap().value(u"current"_s).toBool() && !boot.at(0).toMap().value(u"current"_s).toBool());
    }

    void usageRecord()
    {
        FakeRunner r;
        UsageRecord u(&r, nullptr);
        QVERIFY(!u.available());
        u.refresh();
        QVERIFY(r.calls.isEmpty());
        r.programs = {u"shelf-record"_s};
        r.answers[u"shelf-record --json"_s] = {0, u"{\"streak\": 3, \"goal\": 14}"_s};
        u.refresh();
        QCOMPARE(u.summary().value(u"streak"_s).toInt(), 3);
        QVERIFY(!u.failed());
        r.answers[u"shelf-record --json"_s] = {1, QString()};
        u.refresh();
        QVERIFY(u.failed());
        QCOMPARE(u.summary().value(u"streak"_s).toInt(), 3);   // the last answer stays
    }

    void lastSleep()
    {
        FakeRunner r;
        SleepRecord s(&r, nullptr);
        s.refresh();
        QVERIFY(!s.available() && r.calls.isEmpty() && s.result().isEmpty());
        r.programs = {u"shelf-sleep-check"_s};
        const auto say = [&](const QString &json, int code = 0) { r.answers[u"shelf-sleep-check --json"_s] = {code, json}; s.refresh(); };
        say(u"{\"last\": null, \"setup\": {\"safe\": true}}"_s);
        QCOMPARE(s.result(), u"Never"_s);
        QVERIFY(s.detail().isEmpty() && s.advice().isEmpty());
        say(u"{\"last\": {\"how\": \"lost\", \"time\": 1796791458, \"why\": \"something asked the computer to wake up\"}, \"setup\": {\"safe\": false}}"_s);
        QCOMPARE(s.result(), u"Didn\u2019t wake up"_s);
        QVERIFY(s.detail().contains(u"wake up"_s) && !s.advice().isEmpty());
        say(u"{\"last\": {\"how\": \"woke\", \"time\": 1796791458, \"after\": [\"crashed: x\"]}, \"setup\": {\"safe\": true}}"_s);
        QCOMPARE(s.result(), u"Woke up"_s);
        QVERIFY(s.detail().contains(u"trouble"_s));
        say(QString(), 1);
        QVERIFY(s.result().contains(u"couldn"_s) && s.advice().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSettingsBackends)
#include "tst_settingsbackends.moc"
