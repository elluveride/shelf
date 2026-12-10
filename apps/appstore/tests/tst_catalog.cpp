// App Store catalog: AppStream parsing (fixture collection), locale choice, sections, search, source discovery.
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "catalog.h"

using namespace appstore;
using namespace Qt::StringLiterals;

class TestCatalog : public QObject
{
    Q_OBJECT

    static QString fixture() { return QStringLiteral(FIXTURE_DIR "/appstream.xml"); }
    static QString icons() { return QStringLiteral(FIXTURE_DIR "/icons"); }
    static const CatalogEntry *byId(const QList<CatalogEntry> &l, const QString &id)
    {
        for (const auto &e : l)
            if (e.id == id)
                return &e;
        return nullptr;
    }

private Q_SLOTS:
    void keepsInstallableAppsOnly()
    {
        const auto entries = Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"en_US"_s);
        QStringList ids;
        for (const auto &e : entries)
            ids << e.id;
        ids.sort();
        // runtime, addon and the component without a flatpak bundle are dropped; ".desktop" ids use the ref's name
        QCOMPARE(ids, (QStringList{u"org.example.Game"_s, u"org.example.Office"_s, u"org.example.Paint"_s,
                                   u"org.example.Tool"_s, u"org.gimp.GIMP"_s}));
    }

    void parsesFields()
    {
        const auto entries = Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"en_US"_s);
        const CatalogEntry *e = byId(entries, u"org.example.Paint"_s);
        QVERIFY(e);
        QCOMPARE(e->name, u"Paint"_s);
        QCOMPARE(e->summary, u"Draw & paint pictures"_s);
        QCOMPARE(e->ref, u"app/org.example.Paint/x86_64/stable"_s);
        QCOMPARE(e->remote, u"flathub"_s);
        QCOMPARE(e->developer, u"Example Developers"_s);
        QCOMPARE(e->license, u"GPL-3.0+"_s);
        QCOMPARE(e->homepage, u"https://paint.example.org/"_s);
        QCOMPARE(e->categories, (QStringList{u"Graphics"_s, u"2DGraphics"_s}));
        QCOMPARE(e->keywords, (QStringList{u"drawing"_s, u"sketch"_s}));
        QCOMPARE(e->version, u"2.1"_s);
        QCOMPARE(e->released.toSecsSinceEpoch(), 1767225600);
        QCOMPARE(e->releaseNotes, u"<p>Faster brushes.</p>"_s);
        QCOMPARE(e->brandLight, u"#f4e4cb"_s);
        QCOMPARE(e->brandDark, u"#293a56"_s);
        QVERIFY(e->verified);
        QVERIFY(!e->console);
        // the cached 128 px icon exists in the fixture, the 64 px one doesn't
        QCOMPARE(e->icon, icons() + u"/128x128/org.example.Paint.png"_s);
        QCOMPARE(e->iconRemote, u"https://example.invalid/icons/256/org.example.Paint.png"_s);
        QCOMPARE(e->description,
                 u"<p>Paint is a simple drawing program.</p><p>Features:</p><ul><li>Brushes &amp; layers</li>"
                 "<li>Export to <i>PNG</i></li></ul>"_s);
    }

    void screenshots()
    {
        const auto entries = Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"en_US"_s);
        const CatalogEntry *e = byId(entries, u"org.example.Paint"_s);
        QVERIFY(e);
        QCOMPARE(e->screenshots.size(), 2);
        QCOMPARE(e->screenshots[0].thumbnail, u"https://example.invalid/shots/1_752.png"_s);
        QCOMPARE(e->screenshots[0].full, u"https://example.invalid/shots/1_orig.png"_s);
        QCOMPARE(e->screenshots[0].caption, u"The main window"_s);
        // no thumbnails: the source image stands in
        QCOMPARE(e->screenshots[1].thumbnail, u"https://example.invalid/shots/2_orig.png"_s);
    }

    void otherVariants()
    {
        const auto entries = Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"en_US"_s);
        const CatalogEntry *gimp = byId(entries, u"org.gimp.GIMP"_s);
        QVERIFY(gimp);
        QCOMPARE(gimp->developer, u"The GIMP team"_s);   // legacy <developer_name>
        QCOMPARE(gimp->version, u"3.0.4"_s);
        QCOMPARE(gimp->released.date(), QDate(2025, 5, 17));   // date= instead of timestamp=
        const CatalogEntry *tool = byId(entries, u"org.example.Tool"_s);
        QVERIFY(tool && tool->console);
        const CatalogEntry *game = byId(entries, u"org.example.Game"_s);
        QVERIFY(game);
        QCOMPARE(game->icon, icons() + u"/128x128/org.example.Game.png"_s);
        QVERIFY(game->description.isEmpty());
    }

    void picksLocale()
    {
        const auto de = Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"de_DE"_s);
        const CatalogEntry *e = byId(de, u"org.example.Paint"_s);
        QVERIFY(e);
        QCOMPARE(e->name, u"Malen"_s);
        QCOMPARE(e->summary, u"Bilder zeichnen"_s);
        QCOMPARE(e->description, u"<p>Malen ist ein Zeichenprogramm.</p>"_s);
        QCOMPARE(e->screenshots[0].caption, u"Das Hauptfenster"_s);
        QVERIFY(e->keywords.contains(u"zeichnen"_s));
        // a language without translations falls back to the untranslated strings
        const auto fr = Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"fr_FR"_s);
        QCOMPARE(byId(fr, u"org.example.Paint"_s)->name, u"Paint"_s);
    }

    void descriptionMarkup()
    {
        QCOMPARE(Catalog::descriptionToRichText(u"<p>a  &lt;b&gt;\n  c</p><ol><li>x</li></ol>"_s),
                 u"<p>a &lt;b&gt; c</p><ol><li>x</li></ol>"_s);
    }

    void sectionsAndSearch()
    {
        Catalog c;
        c.setEntries(Catalog::parseFile(fixture(), u"flathub"_s, icons(), u"en_US"_s));
        QCOMPARE(c.count(), 5);
        const CatalogEntry *paint = c.find(u"org.example.Paint"_s);
        QVERIFY(paint);
        QVERIFY(Catalog::inSection(*paint, u"create"_s));
        QVERIFY(!Catalog::inSection(*paint, u"play"_s));
        QVERIFY(Catalog::inSection(*c.find(u"org.example.Game"_s), u"play"_s));
        QVERIFY(Catalog::inSection(*c.find(u"org.example.Office"_s), u"work"_s));
        QVERIFY(Catalog::inSection(*c.find(u"org.example.Tool"_s), u"develop"_s));
        QVERIFY(Catalog::inSection(*paint, u"Graphics"_s));   // plain freedesktop categories work too

        // listings: verified apps with screenshots and icons first, then by name
        const auto create = c.inCategory(u"create"_s);
        QCOMPARE(create.size(), 2);
        QCOMPARE(create[0]->id, u"org.gimp.GIMP"_s);   // "GNU Image..." < "Paint", both verified with shots
        QCOMPARE(create[1]->id, u"org.example.Paint"_s);
        QCOMPARE(c.entries().constLast().id, u"org.example.Office"_s);   // no icon, no shots, not verified: "Writer"

        // name prefix beats name substring beats keyword beats summary
        auto hits = c.search(u"paint"_s);
        QCOMPARE(hits.size(), 2);
        QCOMPARE(hits[0]->id, u"org.example.Paint"_s);   // "Paint..." prefix
        QCOMPARE(hits[1]->id, u"org.example.Tool"_s);    // "Paint Tool CLI" also a prefix, sorted after (quality)
        hits = c.search(u"sketch"_s);
        QCOMPARE(hits.size(), 1);
        hits = c.search(u"stars"_s);
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits[0]->id, u"org.example.Game"_s);
        QVERIFY(c.search(u"   "_s).isEmpty());
        QCOMPARE(c.search(u"e"_s, 2).size(), 2);
    }

    void findsNewestSourcePerRemote()
    {
        QTemporaryDir tmp;
        const QString arch = Catalog::flatpakArch();
        auto make = [&](const QString &root, const QString &remote, const QDateTime &when) {
            const QString active = root + u"/appstream/"_s + remote + u'/' + arch + u"/active"_s;
            QVERIFY(QDir().mkpath(active + u"/icons"_s));
            QFile f(active + u"/appstream.xml"_s);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<components/>");
            f.close();
            QFile stamp(root + u"/appstream/"_s + remote + u'/' + arch + u"/.timestamp"_s);
            QVERIFY(stamp.open(QIODevice::WriteOnly));
            stamp.close();
            QVERIFY(stamp.open(QIODevice::ReadWrite));
            QVERIFY(stamp.setFileTime(when, QFileDevice::FileModificationTime));
        };
        const QString sys = tmp.filePath(u"system"_s), mirror = tmp.filePath(u"mirror"_s);
        make(sys, u"flathub"_s, QDateTime::currentDateTime().addDays(-10));
        make(mirror, u"flathub"_s, QDateTime::currentDateTime().addSecs(-60));
        make(sys, u"other"_s, QDateTime::currentDateTime().addDays(-1));
        const auto sources = Catalog::findSources({sys, tmp.filePath(u"missing"_s), mirror}, arch);
        QCOMPARE(sources.size(), 2);
        QCOMPARE(sources[0].remote, u"flathub"_s);
        QVERIFY(sources[0].xml.startsWith(mirror));
        QCOMPARE(sources[0].iconDir, mirror + u"/appstream/flathub/"_s + arch + u"/active/icons"_s);
        QCOMPARE(sources[1].remote, u"other"_s);
    }
};

QTEST_GUILESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
