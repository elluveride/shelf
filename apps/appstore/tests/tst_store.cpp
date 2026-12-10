// App Store state machine + queries on the fixture catalog with the scriptable fake backend:
// Get -> Queued -> Installing -> Open, failures, cancel, update detection, Update All, uninstall, featured content.
#include <QSignalSpy>
#include <QTest>

#include "catalog.h"
#include "fakebackend.h"
#include "store.h"

using namespace appstore;
using namespace Qt::StringLiterals;

class TestStore : public QObject
{
    Q_OBJECT

    static QList<CatalogEntry> fixture()
    {
        return Catalog::parseFile(QStringLiteral(FIXTURE_DIR "/appstream.xml"), u"flathub"_s,
                                  QStringLiteral(FIXTURE_DIR "/icons"), u"en_US"_s);
    }
    static InstalledApp installed(const QString &id, bool update)
    {
        return {id, u"app/"_s + id + u"/x86_64/stable"_s, u"flathub"_s, u"system"_s, u"1.0"_s, 1024, update};
    }

private Q_SLOTS:
    void getInstallOpen()
    {
        FakeBackend backend;
        Store store(&backend);
        store.setEntries(fixture());
        const QString id = u"org.example.Paint"_s;
        QCOMPARE(store.state(id), Store::Get);
        QCOMPARE(store.stateName(id), u"get"_s);
        QCOMPARE(store.state(u"org.unknown.App"_s), Store::Unavailable);

        QSignalSpy changed(&store, &Store::appStateChanged);
        store.activate(id);   // the Get button
        QCOMPARE(backend.calls.size(), 1);
        QCOMPARE(backend.calls[0].op, PackageBackend::Operation::Install);
        QCOMPARE(backend.calls[0].ref, u"app/org.example.Paint/x86_64/stable"_s);
        QCOMPARE(backend.calls[0].remote, u"flathub"_s);
        QCOMPARE(store.state(id), Store::Queued);
        QVERIFY(!changed.isEmpty());

        // a second Get while queued doesn't start another transaction
        QVERIFY(!store.install(id));
        QCOMPARE(backend.calls.size(), 1);

        backend.emitProgress(id, 0.4);
        QCOMPARE(store.state(id), Store::Installing);
        QCOMPARE(store.progress(id), 0.4);

        backend.complete(id, true);
        QCOMPARE(store.state(id), Store::Open);
        QCOMPARE(store.progress(id), 0.0);
        QVERIFY(store.installedIds().contains(id));

        store.activate(id);   // Open launches
        QCOMPARE(backend.launchedIds, QStringList{id});
    }

    void failedInstallReturnsToGet()
    {
        FakeBackend backend;
        Store store(&backend);
        store.setEntries(fixture());
        const QString id = u"org.example.Game"_s;
        QVERIFY(store.install(id));
        backend.emitProgress(id, 0.2);
        QSignalSpy msg(&store, &Store::messageChanged);
        backend.complete(id, false, u"Network unreachable"_s);
        QCOMPARE(store.state(id), Store::Get);
        QCOMPARE(msg.size(), 1);
        QVERIFY(store.message().contains(u"Network unreachable"_s));
        QVERIFY(store.message().contains(u"Space Game"_s));
        store.clearMessage();
        QVERIFY(store.message().isEmpty());
    }

    void cancelWhileInstalling()
    {
        FakeBackend backend;
        Store store(&backend);
        store.setEntries(fixture());
        const QString id = u"org.example.Paint"_s;
        store.activate(id);
        backend.emitProgress(id, 0.5);
        store.activate(id);   // pressing the ring cancels
        QCOMPARE(backend.cancelledIds, QStringList{id});
        QTRY_COMPARE(store.state(id), Store::Get);
        QVERIFY(store.message().isEmpty());   // a cancel isn't an error
    }

    void updateDetection()
    {
        FakeBackend backend;
        backend.setInstalled({installed(u"org.gimp.GIMP"_s, true), installed(u"org.example.Paint"_s, false),
                              installed(u"org.notincatalog.App"_s, true)});
        Store store(&backend);
        store.setEntries(fixture());
        QVERIFY(!store.installedKnown());
        store.refreshInstalled();
        QTRY_VERIFY(store.installedKnown());
        QCOMPARE(store.state(u"org.gimp.GIMP"_s), Store::Update);
        QCOMPARE(store.state(u"org.example.Paint"_s), Store::Open);
        QCOMPARE(store.state(u"org.example.Game"_s), Store::Get);
        QCOMPARE(store.updateIds(), (QStringList{u"org.gimp.GIMP"_s, u"org.notincatalog.App"_s}));
        // an app missing from the catalog still shows (named from its id)
        const QVariantList ups = store.updates();
        QCOMPARE(ups.size(), 2);
        QCOMPARE(ups[1].toMap().value(u"name"_s).toString(), u"App"_s);
        QCOMPARE(store.app(u"org.gimp.GIMP"_s).value(u"installedVersion"_s).toString(), u"1.0"_s);
        QCOMPARE(store.app(u"org.gimp.GIMP"_s).value(u"installation"_s).toString(), u"system"_s);
    }

    void updateAllAndUninstall()
    {
        FakeBackend backend;
        backend.setInstalled({installed(u"org.gimp.GIMP"_s, true), installed(u"org.example.Paint"_s, true),
                              installed(u"org.example.Office"_s, false)});
        Store store(&backend);
        store.setEntries(fixture());
        store.refreshInstalled();
        QTRY_VERIFY(store.installedKnown());

        QCOMPARE(store.updateAll(), 2);
        QCOMPARE(backend.calls.size(), 2);
        for (const auto &c : backend.calls)
            QCOMPARE(c.op, PackageBackend::Operation::Update);
        QCOMPARE(store.state(u"org.gimp.GIMP"_s), Store::Updating);
        // still listed under Updates while updating, so the row keeps its progress ring
        QCOMPARE(store.updateIds().size(), 2);
        QCOMPARE(store.updateAll(), 0);   // nothing new to start

        backend.complete(u"org.gimp.GIMP"_s, true);
        QCOMPARE(store.state(u"org.gimp.GIMP"_s), Store::Open);
        backend.complete(u"org.example.Paint"_s, false, u"disk full"_s);
        QCOMPARE(store.state(u"org.example.Paint"_s), Store::Update);   // failure: back to Update
        QTRY_COMPARE(store.updateIds(), QStringList{u"org.example.Paint"_s});

        QVERIFY(store.uninstall(u"org.example.Office"_s));
        QCOMPARE(store.state(u"org.example.Office"_s), Store::Removing);
        backend.complete(u"org.example.Office"_s, true);
        QCOMPARE(store.state(u"org.example.Office"_s), Store::Get);
        QVERIFY(!store.uninstall(u"org.example.Game"_s));   // not installed
    }

    void queries()
    {
        FakeBackend backend;
        Store store(&backend);
        store.setEntries(fixture());
        QVERIFY(store.loadFeatured(QStringLiteral(FEATURED_JSON)));
        // featured.json names Flathub apps; only the ones in this catalog survive (GIMP is in the fixture)
        const QVariantMap f = store.featured();
        const QVariantList heroes = f.value(u"heroes"_s).toList();
        QCOMPARE(heroes.size(), 1);
        QCOMPARE(heroes[0].toMap().value(u"id"_s).toString(), u"org.gimp.GIMP"_s);
        QCOMPARE(heroes[0].toMap().value(u"eyebrow"_s).toString(), u"MAJOR UPDATE"_s);
        QVERIFY(heroes[0].toMap().value(u"icon"_s).toString().startsWith(u"file://"_s));

        // curated picks first, then the rest of the section
        const QVariantList create = store.section(u"create"_s);
        QCOMPARE(create.size(), 2);
        QCOMPARE(create[0].toMap().value(u"id"_s).toString(), u"org.gimp.GIMP"_s);
        QCOMPARE(create[1].toMap().value(u"id"_s).toString(), u"org.example.Paint"_s);
        QCOMPARE(store.section(u"create"_s, 1).size(), 1);
        QCOMPARE(store.sectionInfo(u"create"_s).value(u"title"_s).toString(), u"Create"_s);
        QCOMPARE(store.sectionInfo(u"Game"_s).value(u"kind"_s).toString(), u"category"_s);

        const QVariantList cats = store.categories();
        QVERIFY(!cats.isEmpty());
        for (const auto &c : cats)
            if (c.toMap().value(u"id"_s) == u"Graphics"_s)
                QCOMPARE(c.toMap().value(u"count"_s).toInt(), 2);

        const QVariantMap paint = store.app(u"org.example.Paint"_s);
        QCOMPARE(paint.value(u"name"_s).toString(), u"Paint"_s);
        QCOMPARE(paint.value(u"screenshots"_s).toList().size(), 2);
        QCOMPARE(paint.value(u"category"_s).toString(), u"Graphics & Design"_s);
        QCOMPARE(paint.value(u"version"_s).toString(), u"2.1"_s);
        QVERIFY(store.app(u"org.missing.App"_s).isEmpty());
        QCOMPARE(store.search(u"paint"_s).size(), 2);
    }
};

QTEST_GUILESS_MAIN(TestStore)
#include "tst_store.moc"
