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
#include "packagekitbackend.h"
#include "store.h"

using namespace appstore;
using namespace Qt::StringLiterals;

struct Script {
    QStringList updates;        // package ids
    uint error = 0;
    QString details;
    bool hang = false;          // until Cancel
    bool offline = false;       // like the real one: GetUpdates succeeds and says nothing
    QString cache;
};

class FakeTransaction : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit.Transaction")
public:
    FakeTransaction(const Script &s, QStringList *log, QObject *parent) : QObject(parent), s(s), log(log) { }
    Script s;
    QStringList *log;
public Q_SLOTS:
    Q_SCRIPTABLE void SetHints(const QStringList &) { }
    Q_SCRIPTABLE void GetUpdates(qulonglong)
    {
        QTimer::singleShot(0, this, [this] {
            if (s.offline)
                return void(Q_EMIT Finished(1, 1));
            QFile f(s.cache + u"/extra.db.timestamp"_s);
            f.remove();
            f.open(QIODevice::WriteOnly);
            f.close();
            for (const QString &u : s.updates)
                Q_EMIT Package(5, u, u""_s);
            Q_EMIT Finished(1, 1);
        });
    }
    Q_SCRIPTABLE void UpdatePackages(qulonglong flags, const QStringList &ids) { *log << u"update %1 %2"_s.arg(flags).arg(ids.join(u',')); later(); }
    Q_SCRIPTABLE void RemovePackages(qulonglong flags, const QStringList &ids, bool deps, bool autoremove)
    {
        *log << u"remove %1 %2 %3 %4"_s.arg(flags).arg(ids.join(u',')).arg(deps).arg(autoremove);
        later();
    }
    Q_SCRIPTABLE void Cancel() { *log << u"cancel"_s; Q_EMIT ErrorCode(17, u"cancelled"_s); Q_EMIT Finished(3, 1); }
Q_SIGNALS:
    Q_SCRIPTABLE void Package(uint info, const QString &id, const QString &summary);
    Q_SCRIPTABLE void ErrorCode(uint code, const QString &details);
    Q_SCRIPTABLE void Finished(uint exit, uint runtime);

private:
    void later() { if (!s.hang) QTimer::singleShot(0, this, &FakeTransaction::end); }
    void end()
    {
        if (s.error)
            Q_EMIT ErrorCode(s.error, s.details);
        Q_EMIT Finished(s.error ? 2 : 1, 1);
    }
};

class FakeDaemon : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit")
public:
    explicit FakeDaemon(QDBusConnection b) : bus(b) { }
    QDBusConnection bus;
    Script act;
    struct { QStringList updates; bool offline = false; } check;
    QString cache;
    QStringList log;
    int n = 0;
public Q_SLOTS:
    Q_SCRIPTABLE QDBusObjectPath CreateTransaction()
    {
        const QString path = u"/t%1"_s.arg(++n);
        Script s = act;
        s.updates = check.updates;
        s.offline = check.offline;
        s.cache = cache;
        auto *t = new FakeTransaction(s, &log, this);
        bus.registerObject(path, t, QDBusConnection::ExportScriptableContents);
        return QDBusObjectPath(path);
    }
};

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

    void oneEntryPerApp()
    {
        const auto all = both();
        const auto of = [](const QList<CatalogEntry> &l, const QString &id) {
            QStringList out;
            for (const auto &e : l)
                if (e.id == id)
                    out << (e.package.isEmpty() ? e.remote : e.package);
            return out;
        };
        QCOMPARE(of(all, u"tool"_s).size(), 0);     // no console programs, no add-ons
        QCOMPARE(of(all, u"addon"_s).size(), 0);
        auto l = Catalog::choose(all, {}, {});
        QCOMPARE(of(l, u"org.gimp.GIMP"_s), QStringList{u"flathub"_s});
        QCOMPARE(of(l, u"paint"_s).size(), 0);      // org.example.Paint
        QCOMPARE(of(l, u"acme"_s), QStringList{u"plan9port"_s});
        l = Catalog::choose(all, {}, {u"gimp"_s});  // installed from Arch: that one is the app
        QCOMPARE(of(l, u"org.gimp.GIMP"_s), QStringList{u"gimp"_s});
        l = Catalog::choose(all, {u"org.gimp.GIMP"_s}, {u"gimp"_s});
        QCOMPARE(of(l, u"org.gimp.GIMP"_s), QStringList{u"flathub"_s});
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
        QTRY_COMPARE(store.app(u"acme"_s).value(u"installedVersion"_s).toString(), u"1-1"_s);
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
        QCOMPARE(store.app(u"org.gimp.GIMP"_s).value(u"package"_s).toString(), u"gimp"_s);
        QVERIFY(store.uninstall(u"acme"_s));
        QTRY_VERIFY(!store.question().isEmpty());
        QVERIFY(store.question().value(u"destructive"_s).toBool());
        QVERIFY(store.question().value(u"info"_s).toString().contains(u"plan9-fonts"_s));
        QVERIFY(m_daemon->log.isEmpty());
        installed("gimp 3-1\\n");
        store.answer(true);
        QTRY_COMPARE(store.state(u"acme"_s), Store::Get);
        QCOMPARE(m_daemon->log, QStringList{u"remove 2 plan9port;0;any;installed 0 1"_s});   // never what depends on it
        QVERIFY(store.uninstall(u"org.gimp.GIMP"_s));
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
