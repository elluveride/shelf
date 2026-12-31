// Arch's packages in the App Store, against a stand-in for PackageKit on a private bus and a fake pacman. The test refuses to run
// on the real system bus. What the real daemon does with these calls: tools/dev/packagekit/ (docs/packagekit.md).
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include "catalog.h"
#include "fakebackend.h"
#include "fakepackagekit.h"
#include "packagekitbackend.h"
#include "store.h"

using namespace appstore;
using namespace Qt::StringLiterals;

class TestPackageKit : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QProcess m_bus;
    FakeDaemon *m_daemon = nullptr;

    void installed(const QByteArray &list)
    {
        QFile f(m_dir.filePath(u"pacman"_s));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\ncase \"$*\" in\n  -Q) printf '" + list + "' ;;\n  *--print*plan9port) printf 'plan9port\\nplan9-fonts\\n' ;;\n"
                "  -Qeq) printf 'gimp\\nplan9port\\n' ;;\n  -Ss) printf 'extra/plan9port 1-1\\n    Programs from Plan 9\\nextra/htop 3.4-1 (tools)\\n    Process viewer <b>\\n' ;;\n"
                "  *--print*gimp) echo \":: removing gimp breaks dependency 'gimp' required by studio\" >&2; exit 1 ;;\n  *) exit 1 ;;\nesac\n");
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    static QList<CatalogEntry> both()
    {
        return Catalog::parseFile(QStringLiteral(FIXTURE_DIR "/appstream.xml"), u"flathub"_s, {}, u"en_US"_s)
             + Catalog::parseFile(QStringLiteral(ARCH_DIR "/xml/extra.xml.gz"), u"extra"_s, {}, u"en_US"_s);
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString address = u"unix:path="_s + m_dir.filePath(u"bus"_s);
        m_bus.start(u"dbus-daemon"_s, {u"--session"_s, u"--nofork"_s, u"--nopidfile"_s, u"--address="_s + address});
        QTRY_VERIFY(QFile::exists(m_dir.filePath(u"bus"_s)));
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", address.toUtf8());
        auto bus = QDBusConnection::connectToBus(address, u"daemon"_s);
        QVERIFY(bus.isConnected());
        m_daemon = new FakeDaemon(bus);
        QVERIFY(bus.registerObject(u"/org/freedesktop/PackageKit"_s, m_daemon, QDBusConnection::ExportScriptableContents));
        QVERIFY(bus.registerService(u"org.freedesktop.PackageKit"_s));   // fails on the real bus
        QVERIFY(packagekit::present());
        m_daemon->cache = m_dir.path();
        packagekit::Transaction::setCacheDir(m_dir.path());
    }
    void cleanupTestCase()
    {
        delete m_daemon;
        m_bus.terminate();
        m_bus.waitForFinished(3000);
    }
    void init()
    {
        m_daemon->check = {};
        m_daemon->act = {};
        QFile::remove(m_dir.filePath(u"extra.db.timestamp"_s));
        m_daemon->log.clear();
        installed("kwin 6.8.4-1\\nqt6-base 6.12.1-1\\nbash 5.3-1\\n");
    }

    void theSourcesStayApart()
    {
        const auto all = both();
        QVERIFY(std::none_of(all.begin(), all.end(), [](const CatalogEntry &e) { return e.id == u"tool" || e.id == u"addon"; }));   // no console programs, no add-ons
        FakeBackend flatpak;
        flatpak.setInstalled({{u"org.example.Paint"_s, u"r"_s, u"flathub"_s, u"user"_s, u"1"_s, 0, false}});
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        installed("gimp 3-1\\n");
        Store store(&flatpak);
        store.setPackageKit(&pk);
        store.setEntries(all);
        store.refreshInstalled();
        // Flathub's pages have Flathub's apps only
        QTRY_COMPARE(store.state(u"arch:gimp"_s), Store::Open);
        QCOMPARE(store.state(u"org.gimp.GIMP"_s), Store::Get);
        QCOMPARE(store.app(u"org.gimp.GIMP"_s).value(u"source"_s).toString(), u"flathub"_s);
        QCOMPARE(store.app(u"arch:gimp"_s).value(u"source"_s).toString(), u"arch"_s);
        for (const QVariant &v : store.section(u"create"_s))
            QCOMPARE(v.toMap().value(u"source"_s).toString(), u"flathub"_s);
        // a search has both and says which is which; each knows the other
        QStringList labels;
        for (const QVariant &v : store.search(u"gimp"_s))
            if (v.toMap().value(u"id"_s).toString().contains(u"gimp"_s, Qt::CaseInsensitive))
                labels << v.toMap().value(u"sourceLabel"_s).toString();
        QCOMPARE(labels, (QStringList{u"Flathub"_s, u"Arch"_s}));
        QCOMPARE(store.otherSources(u"org.gimp.GIMP"_s).value(0).toMap().value(u"source"_s).toString(), u"arch"_s);
        QCOMPARE(store.otherSources(u"arch:gimp"_s).value(0).toMap().value(u"id"_s).toString(), u"org.gimp.GIMP"_s);
        QCOMPARE(store.state(u"acme"_s), store.state(u"arch:plan9port"_s));         // the old name of the page still works
    }

    // the whole way through the store: Get, the question, Continue
    void install()
    {
        m_daemon->check.updates = QStringList{u"bash;5.3-2;x86_64;core"_s, u"kwin;6.8.4-3;x86_64;extra"_s, u"linux;7.4-1;x86_64;core"_s};
        FakeBackend flatpak;
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        Store store(&flatpak);
        store.setPackageKit(&pk);
        store.setEntries(both());
        QCOMPARE(store.state(u"acme"_s), Store::Get);
        QVERIFY(store.install(u"acme"_s));
        QTRY_VERIFY(!store.question().isEmpty());
        QVERIFY(m_daemon->log.isEmpty());           // nothing happens before the answer
        QVERIFY(store.question().value(u"info"_s).toString().contains(u"3"_s));
        QVERIFY(store.question().value(u"info"_s).toString().contains(u"Restart"_s));
        store.answer(false);
        QTRY_COMPARE(store.state(u"acme"_s), Store::Get);
        QVERIFY(store.message().isEmpty());
        QVERIFY(m_daemon->log.isEmpty());

        QVERIFY(store.install(u"acme"_s));
        QTRY_VERIFY(!store.question().isEmpty());
        installed("plan9port 1-1\\n");
        store.answer(true);
        store.answer(true);                         // a double click
        QTRY_COMPARE(store.state(u"acme"_s), Store::Open);
        QCOMPARE(m_daemon->log, QStringList{u"update 2 plan9port;0;any;extra"_s});   // 2 = signed packages only
        QVERIFY(flatpak.calls.isEmpty());
        QTRY_COMPARE(store.app(u"arch:plan9port"_s).value(u"installedVersion"_s).toString(), u"1-1"_s);
    }
    // a command line tool has no AppStream data and no window
    void toolsWithoutAnEntry()
    {
        FakeBackend flatpak;
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        Store store(&flatpak);
        store.setPackageKit(&pk);
        store.setEntries(both());
        store.refreshInstalled();
        QTRY_COMPARE(store.archCount(), 2);
        const QVariantList hits = store.archSearch(u"process"_s);
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits[0].toMap().value(u"id"_s).toString(), u"arch:htop"_s);
        QCOMPARE(store.archSearch(u"plan9port"_s).size(), 1);                  // its app, not the package once more
        QCOMPARE(store.state(u"arch:htop"_s), Store::Get);
        QCOMPARE(store.state(u"arch:nosuch"_s), Store::Unavailable);
        QVERIFY(store.install(u"arch:htop"_s));
        installed("htop 3.4-1\\n");
        QTRY_COMPARE(store.state(u"arch:htop"_s), Store::Installed);
        QCOMPARE(m_daemon->log, QStringList{u"update 2 htop;0;any;extra"_s});
    }
    void upToDateAsksNothing()
    {
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        QSignalSpy asked(&pk, &PackageBackend::question), done(&pk, &PackageBackend::finished);
        pk.start(PackageBackend::Operation::Install, u"acme"_s, u"plan9port"_s, u"extra"_s);
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(asked.size(), 0);
        QVERIFY(done[0][1].toBool());
    }
    void aNewKWinGoesThroughShelfUpdate()
    {
        m_daemon->check.updates = QStringList{u"kwin;6.9.0-1;x86_64;extra"_s};
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        QSignalSpy asked(&pk, &PackageBackend::question), done(&pk, &PackageBackend::finished);
        pk.start(PackageBackend::Operation::Install, u"acme"_s, u"plan9port"_s, u"extra"_s);
        QTRY_COMPARE(done.size(), 1);
        QVERIFY(!done[0][1].toBool());
        QVERIFY(done[0][2].toString().contains(u"shelf-update"_s));
        QCOMPARE(asked.size(), 0);
        QVERIFY(m_daemon->log.isEmpty());
        const QHash<QString, QString> have{{u"kwin"_s, u"6.8.4-1"_s}, {u"qt6-base"_s, u"6.12.1-1"_s}};
        QCOMPARE(packagekit::wouldBreakShelf({{u"kwin"_s, u"6.8.4-3"_s, u"extra"_s}, {u"qt6-base"_s, u"6.12.1-2"_s, u"extra"_s}}, have), QString());
        QCOMPARE(packagekit::wouldBreakShelf({{u"qt6-base"_s, u"6.12.2-1"_s, u"extra"_s}}, have), u"qt6-base"_s);
        // kernels and graphics drivers under any name
        for (const auto &n : {u"linux"_s, u"linux-lts"_s, u"linux-cachyos"_s, u"linux-cachyos-bore-lto"_s, u"linux-cachyos-nvidia-open"_s, u"nvidia-open-dkms"_s, u"nvidia-utils"_s, u"nvidia-580xx-utils"_s, u"mesa-git"_s})
            QVERIFY2(packagekit::needsRestart({{n, u"2-1"_s, u"extra"_s}}), qPrintable(n));
        for (const auto &n : {u"linux-firmware-nvidia"_s, u"linux-headers"_s, u"linux-cachyos-headers"_s, u"linux-api-headers"_s, u"nvidia-settings"_s, u"firefox"_s})
            QVERIFY2(!packagekit::needsRestart({{n, u"2-1"_s, u"extra"_s}}), qPrintable(n));
    }
    void passwordNotGivenAndErrors()
    {
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        QSignalSpy done(&pk, &PackageBackend::finished);
        m_daemon->act.error = 48;
        pk.start(PackageBackend::Operation::Install, u"acme"_s, u"plan9port"_s, u"extra"_s);
        QTRY_COMPARE(done.size(), 1);
        QVERIFY(!done[0][1].toBool());
        QCOMPARE(done[0][2].toString(), QString());     // the user's own doing: no message
        m_daemon->act = {};
        m_daemon->log.clear();
        QFile::remove(m_dir.filePath(u"extra.db.timestamp"_s));
        m_daemon->check.offline = true;                 // "no updates", but it never looked: nothing may be installed on that
        pk.start(PackageBackend::Operation::Install, u"acme"_s, u"plan9port"_s, u"extra"_s);
        QTRY_COMPARE(done.size(), 2);
        QVERIFY(done[1][2].toString().contains(u"internet"_s));
        QVERIFY(m_daemon->log.isEmpty());
    }
    void stop()
    {
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        QSignalSpy done(&pk, &PackageBackend::finished);
        m_daemon->act.hang = true;
        pk.start(PackageBackend::Operation::Install, u"acme"_s, u"plan9port"_s, u"extra"_s);
        pk.start(PackageBackend::Operation::Install, u"b"_s, u"b"_s, u"extra"_s);     // waits its turn
        QTRY_COMPARE(m_daemon->log.size(), 1);
        pk.cancel(u"b"_s);
        QCOMPARE(done.size(), 1);
        pk.cancel(u"acme"_s);
        QTRY_COMPARE(done.size(), 2);
        QCOMPARE(done[1][2].toString(), QString());
        QCOMPARE(m_daemon->log.last(), u"cancel"_s);
    }
    void uninstall()
    {
        installed("plan9port 1-1\\ngimp 3-1\\n");
        FakeBackend flatpak;
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        Store store(&flatpak);
        store.setPackageKit(&pk);
        store.setEntries(both());
        store.refreshInstalled();
        QTRY_COMPARE(store.state(u"acme"_s), Store::Open);
        QCOMPARE(store.app(u"arch:gimp"_s).value(u"package"_s).toString(), u"gimp"_s);
        QVERIFY(store.uninstall(u"acme"_s));
        QTRY_VERIFY(!store.question().isEmpty());
        QVERIFY(store.question().value(u"destructive"_s).toBool());
        QVERIFY(store.question().value(u"info"_s).toString().contains(u"plan9-fonts"_s));
        QVERIFY(m_daemon->log.isEmpty());
        installed("gimp 3-1\\n");
        store.answer(true);
        QTRY_COMPARE(store.state(u"acme"_s), Store::Get);
        QCOMPARE(m_daemon->log, QStringList{u"remove 2 plan9port;0;any;installed 0 1"_s});   // never what depends on it
        QVERIFY(store.uninstall(u"arch:gimp"_s));
        QTRY_VERIFY(store.message().contains(u"studio"_s));
        QCOMPARE(m_daemon->log.size(), 1);
        QVERIFY(!PackageKitBackend::canRemove(u"shelf-shell"_s));
    }
    void theSystem()
    {
        m_daemon->check.updates = QStringList{u"bash;5.3-2;x86_64;core"_s};
        FakeBackend flatpak;
        PackageKitBackend pk;
        pk.setPacman(m_dir.filePath(u"pacman"_s));
        Store store(&flatpak);
        store.setPackageKit(&pk);
        store.setEntries(both());
        QCOMPARE(store.state(PackageKitBackend::kSystem), Store::Unavailable);
        store.checkSystem();
        QTRY_COMPARE(store.state(PackageKitBackend::kSystem), Store::Update);
        QCOMPARE(store.systemUpdate().value(u"count"_s).toInt(), 1);
        store.activate(PackageKitBackend::kSystem);
        QTRY_VERIFY(!store.question().isEmpty());
        m_daemon->check.updates.clear();
        store.answer(true);
        QTRY_COMPARE(store.state(PackageKitBackend::kSystem), Store::Unavailable);
        QCOMPARE(m_daemon->log, QStringList{u"update 2 bash;0;any;core"_s});    // the real one refuses an empty list
        QVERIFY(store.systemUpdate().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPackageKit)
#include "tst_packagekit.moc"
