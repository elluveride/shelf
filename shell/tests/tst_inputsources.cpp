// Input sources: names, which can type a password, the menu's switch and the lock screen, against a stand-in for KWin's /Layouts
#include "inputsources.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

struct Names { QString code, own, name; };
Q_DECLARE_METATYPE(Names)
Q_DECLARE_METATYPE(QList<Names>)
QDBusArgument &operator<<(QDBusArgument &a, const Names &n) { a.beginStructure(); a << n.code << n.own << n.name; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, Names &n) { a.beginStructure(); a >> n.code >> n.own >> n.name; a.endStructure(); return a; }

class FakeKWin : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KeyboardLayouts")
public:
    QList<Names> list;
    uint now = 0;
public Q_SLOTS:
    QList<Names> getLayoutsList() { return list; }
    uint getLayout() { return now; }
    bool setLayout(uint i) { if (i >= uint(list.size())) return false; now = i; Q_EMIT layoutChanged(i); return true; }
Q_SIGNALS:
    void layoutChanged(uint index);
    void layoutListChanged();
};

class TestInputSources : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void layouts()
    {
        QCOMPARE(KeyLayouts::parse(u"us, de,ru"_s, u",nodeadkeys"_s), (QList<KeyLayout>{{u"us"_s, {}}, {u"de"_s, u"nodeadkeys"_s}, {u"ru"_s, {}}}));
        QCOMPARE(KeyLayout::fromId(u"de(nodeadkeys)"_s).id(), u"de(nodeadkeys)"_s);
        QVERIFY(KeyLayouts::parse({}, {}).isEmpty());
        for (const char *l : {"us", "de", "fr", "gb", "es", "se", "pl"})
            QVERIFY2(KeyLayouts::typesLatin({QString::fromLatin1(l), {}}), l);
        QVERIFY(KeyLayouts::typesLatin({u"us"_s, u"dvorak"_s}));
        for (const char *l : {"ru", "gr", "ara", "il"})
            QVERIFY2(!KeyLayouts::typesLatin({QString::fromLatin1(l), {}}), l);
        QVERIFY(!KeyLayouts::typesLatin({u"nonsense"_s, {}}));
    }
    void switching()
    {
        if (qgetenv("SHELF_PRIVATE_BUS") != "1")
            QSKIP("no private bus");
        qDBusRegisterMetaType<Names>();
        qDBusRegisterMetaType<QList<Names>>();
        auto bus = QDBusConnection::sessionBus();
        QTemporaryDir t;
        const QString rc = t.filePath(u"kxkbrc"_s);
        QFile f(rc);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Layout]\nLayoutList=us,ru\nVariantList=,phonetic\nUse=true\n");
        f.close();
        FakeKWin kwin;
        kwin.list = {{u"us"_s, {}, u"English (US)"_s}};
        InputSources s(bus, rc, nullptr);   // before KWin is there
        QVERIFY(!s.available());
        QVERIFY(bus.registerObject(u"/Layouts"_s, &kwin, QDBusConnection::ExportAllContents));
        QVERIFY(bus.registerService(u"org.kde.keyboard"_s));
        QTRY_COMPARE(s.name(), u"U.S."_s);
        QVERIFY(!s.available());   // one: no menu
        kwin.list << Names{u"ru"_s, {}, u"Russian"_s};
        Q_EMIT kwin.layoutListChanged();
        QTRY_VERIFY(s.available());
        QCOMPARE(s.sources().at(1).toMap().value(u"name"_s).toString(), u"Russian"_s);
        s.select(1);
        QTRY_COMPARE(s.badge(), u"RU"_s);
        s.setLocked(true);   // the password can't be typed in Russian
        QTRY_COMPARE(kwin.now, 0u);
        QTRY_COMPARE(s.current(), 0);
        s.setLocked(false);
        QTRY_COMPARE(kwin.now, 1u);
        QTRY_COMPARE(s.current(), 1);
        s.previous();
        QTRY_COMPARE(s.current(), 0);
        s.previous();
        QTRY_COMPARE(s.current(), 1);
        s.step(1);
        QTRY_COMPARE(s.current(), 0);
        s.setLocked(true);   // U.S. stays, and stays afterwards
        s.setLocked(false);
        QTest::qWait(50);
        QCOMPARE(kwin.now, 0u);
        kwin.list.removeLast();
        Q_EMIT kwin.layoutListChanged();
        QTRY_VERIFY(!s.available());
    }
};

QTEST_GUILESS_MAIN(TestInputSources)
#include "tst_inputsources.moc"
