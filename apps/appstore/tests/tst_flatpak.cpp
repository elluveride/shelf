// Real libflatpak transactions through FlatpakBackend + Store, against a throwaway local repo (a 100-byte runtime and
// app built with `flatpak build-export`) in a temporary user installation. FLATPAK_USER_DIR and FLATPAK_SYSTEM_DIR
// point into the test's temp dir before libflatpak is first used, and the test refuses to run otherwise: the
// machine's own installations are never read or written.
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include "catalog.h"
#include "flatpakbackend.h"
#include "store.h"

using namespace appstore;
using namespace Qt::StringLiterals;

class TestFlatpak : public QObject
{
    Q_OBJECT

    QTemporaryDir m_tmp;
    QString m_repo;
    QString m_arch;

    bool run(const QStringList &args, QString *out = nullptr)
    {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QStringLiteral(FLATPAK_EXECUTABLE), args);
        if (!p.waitForFinished(60000)) {
            qWarning() << "flatpak timed out:" << args;
            return false;
        }
        const QString o = QString::fromUtf8(p.readAll());
        if (out)
            *out = o;
        if (p.exitCode() != 0)
            qWarning().noquote() << "flatpak" << args.join(u' ') << "failed:" << o;
        return p.exitCode() == 0;
    }

    static bool writeFile(const QString &path, const QByteArray &data, bool exec = false)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write(data);
        f.close();
        if (exec)
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
        return true;
    }

    bool exportApp(const QByteArray &version)
    {
        const QString app = m_tmp.filePath(u"build/app"_s);
        return writeFile(app + u"/metadata"_s,
                         "[Application]\nname=org.shelf.TestApp\nruntime=org.shelf.TestPlatform/" + m_arch.toUtf8()
                             + "/1\nsdk=org.shelf.TestPlatform/" + m_arch.toUtf8() + "/1\ncommand=hello\n")
               && writeFile(app + u"/files/bin/hello"_s, "#!/bin/sh\necho hello\n", true)
               && writeFile(app + u"/files/version"_s, version) && QDir().mkpath(app + u"/export"_s)
               && run({u"build-export"_s, m_repo, app, u"stable"_s});
    }

    CatalogEntry entry() const
    {
        CatalogEntry e;
        e.id = u"org.shelf.TestApp"_s;
        e.name = u"Test App"_s;
        e.ref = u"app/org.shelf.TestApp/"_s + m_arch + u"/stable"_s;
        e.remote = u"shelftest"_s;
        return e;
    }

    QString installedCommit()
    {
        QString out;
        run({u"info"_s, u"--user"_s, u"--show-commit"_s, u"org.shelf.TestApp"_s}, &out);
        return out.trimmed();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        // isolate libflatpak before anything touches it (it caches these paths for the process lifetime)
        qputenv("FLATPAK_USER_DIR", m_tmp.filePath(u"user"_s).toUtf8());
        qputenv("FLATPAK_SYSTEM_DIR", m_tmp.filePath(u"system"_s).toUtf8());
        qputenv("FLATPAK_CONFIG_DIR", m_tmp.filePath(u"etc"_s).toUtf8());   // no extra installations.d entries
        qputenv("FLATPAK_SYSTEM_CACHE_DIR", m_tmp.filePath(u"system-cache"_s).toUtf8());
        qputenv("XDG_DATA_HOME", m_tmp.filePath(u"data"_s).toUtf8());
        qputenv("XDG_CACHE_HOME", m_tmp.filePath(u"cache"_s).toUtf8());
        qputenv("XDG_CONFIG_HOME", m_tmp.filePath(u"config"_s).toUtf8());
        QVERIFY(qEnvironmentVariable("FLATPAK_USER_DIR").startsWith(m_tmp.path()));

        m_arch = Catalog::flatpakArch();
        m_repo = m_tmp.filePath(u"repo"_s);
        const QString rt = m_tmp.filePath(u"build/runtime"_s);
        QVERIFY(writeFile(rt + u"/metadata"_s,
                          "[Runtime]\nname=org.shelf.TestPlatform\nruntime=org.shelf.TestPlatform/" + m_arch.toUtf8()
                              + "/1\nsdk=org.shelf.TestPlatform/" + m_arch.toUtf8() + "/1\n"));
        QVERIFY(QDir().mkpath(rt + u"/files"_s));
        QVERIFY(QDir().mkpath(rt + u"/usr"_s));
        QVERIFY(run({u"build-export"_s, u"--runtime"_s, m_repo, rt, u"1"_s}));
        QVERIFY(exportApp("1"));
        QVERIFY(run({u"remote-add"_s, u"--user"_s, u"--no-gpg-verify"_s, u"shelftest"_s,
                     QUrl::fromLocalFile(m_repo).toString()}));
    }

    void backendUsesTheTemporaryInstallation()
    {
        FlatpakBackend backend(nullptr, m_tmp.filePath(u"metadata"_s));
        const QStringList roots = backend.appstreamRoots();
        QVERIFY(!roots.isEmpty());
        for (const QString &r : roots)
            QVERIFY2(r.startsWith(m_tmp.path()), qPrintable(r));
        QSignalSpy listed(&backend, &PackageBackend::installedListed);
        backend.listInstalled();
        QVERIFY(listed.wait(30000));
        QVERIFY(listed.at(0).at(0).value<QList<InstalledApp>>().isEmpty());
    }

    void getUpdateRemove()
    {
        FlatpakBackend backend(nullptr, m_tmp.filePath(u"metadata"_s));
        Store store(&backend);
        store.setEntries({entry()});
        const QString id = u"org.shelf.TestApp"_s;
        store.refreshInstalled();
        QTRY_VERIFY_WITH_TIMEOUT(store.installedKnown(), 30000);
        QCOMPARE(store.state(id), Store::Get);

        // Get -> Installing -> Open (the runtime comes along as a dependency)
        QSignalSpy finished(&backend, &PackageBackend::finished);
        QSignalSpy progress(&backend, &PackageBackend::progress);
        store.activate(id);
        QVERIFY(store.state(id) == Store::Queued || store.state(id) == Store::Installing);
        QVERIFY(finished.wait(60000));
        QVERIFY2(finished.at(0).at(1).toBool(), qPrintable(finished.at(0).at(2).toString()));
        QVERIFY(!progress.isEmpty());
        QCOMPARE(store.state(id), Store::Open);
        const QString v1 = installedCommit();
        QVERIFY(!v1.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(store.installedIds().contains(id), 30000);

        // a new commit in the remote shows up as Update
        QVERIFY(exportApp("2"));
        store.refreshInstalled();
        QTRY_COMPARE_WITH_TIMEOUT(store.state(id), Store::Update, 30000);
        QCOMPARE(store.updateIds(), QStringList{id});

        // Update All -> Updating -> Open with the new commit
        finished.clear();
        QCOMPARE(store.updateAll(), 1);
        QCOMPARE(store.state(id), Store::Updating);
        QVERIFY(finished.wait(60000));
        QVERIFY2(finished.at(0).at(1).toBool(), qPrintable(finished.at(0).at(2).toString()));
        QCOMPARE(store.state(id), Store::Open);
        QTRY_VERIFY_WITH_TIMEOUT(store.updateIds().isEmpty(), 30000);
        QVERIFY(installedCommit() != v1);

        // Uninstall -> Get
        finished.clear();
        QVERIFY(store.uninstall(id));
        QVERIFY(finished.wait(60000));
        QVERIFY2(finished.at(0).at(1).toBool(), qPrintable(finished.at(0).at(2).toString()));
        QCOMPARE(store.state(id), Store::Get);
    }

    void installFromUnknownRemoteFails()
    {
        FlatpakBackend backend(nullptr, m_tmp.filePath(u"metadata"_s));
        Store store(&backend);
        CatalogEntry e = entry();
        e.remote = u"nosuchremote"_s;
        store.setEntries({e});
        store.refreshInstalled();
        QTRY_VERIFY_WITH_TIMEOUT(store.installedKnown(), 30000);
        QSignalSpy finished(&backend, &PackageBackend::finished);
        QVERIFY(store.install(e.id));
        QVERIFY(finished.wait(30000));
        QVERIFY(!finished.at(0).at(1).toBool());
        QCOMPARE(store.state(e.id), Store::Get);
        QVERIFY(store.message().contains(u"nosuchremote"_s));
    }
};

QTEST_GUILESS_MAIN(TestFlatpak)
#include "tst_flatpak.moc"
