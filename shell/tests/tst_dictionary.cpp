// Spotlight's dictionary: the built english.dict, how words are looked up, and damaged files
#include "dictionary.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestDictionary : public QObject
{
    Q_OBJECT
    Dictionary d{QStringLiteral(SHELF_DICT)};
    static QStringList words(const QVariantList &entries)
    {
        QStringList out;
        for (const QVariant &e : entries)
            out << e.toMap()[u"word"_s].toString();
        return out;
    }
    static QString pos(const QVariantList &entries, int e = 0) { return entries.value(e).toMap()[u"parts"_s].toList().value(0).toMap()[u"pos"_s].toString(); }
    static QString definition(const QVariantList &entries)
    {
        return entries.value(0).toMap()[u"parts"_s].toList().value(0).toMap()[u"senses"_s].toList().value(0).toMap()[u"definition"_s].toString();
    }

private Q_SLOTS:
    void words_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("first");
        QTest::addColumn<QString>("part");
        QTest::newRow("plain") << u"computer"_s << u"computer"_s << u"noun"_s;
        QTest::newRow("case and spaces") << u"  COMPUTER "_s << u"computer"_s << u"noun"_s;
        QTest::newRow("mostly a verb") << u"run"_s << u"run"_s << u"verb"_s;
        QTest::newRow("adverb") << u"happily"_s << u"happily"_s << u"adverb"_s;
        QTest::newRow("two words") << u"ice cream"_s << u"ice cream"_s << u"noun"_s;
        QTest::newRow("a name") << u"new york"_s << u"New York"_s << u"noun"_s;
        QTest::newRow("accent") << u"caf\u00e9"_s << u"cafe"_s << u"noun"_s;
        QTest::newRow("plural") << u"computers"_s << u"computer"_s << u"noun"_s;
        QTest::newRow("irregular plural") << u"mice"_s << u"mouse"_s << u"noun"_s;
        QTest::newRow("-ies") << u"batteries"_s << u"battery"_s << u"noun"_s;
        QTest::newRow("-ches") << u"churches"_s << u"church"_s << u"noun"_s;
        QTest::newRow("irregular verb") << u"went"_s << u"go"_s << u"verb"_s;
        QTest::newRow("is") << u"is"_s << u"be"_s << u"verb"_s;
        QTest::newRow("doubled") << u"swimming"_s << u"swimming"_s << u"noun"_s;
        QTest::newRow("doubled, by rule") << u"unplugged"_s << u"unplug"_s << u"verb"_s;
        QTest::newRow("-ing, silent e") << u"computing"_s << u"computing"_s << u"noun"_s;
        QTest::newRow("-ed") << u"computed"_s << u"compute"_s << u"verb"_s;
        QTest::newRow("comparative") << u"happier"_s << u"happy"_s << u"adjective"_s;
        QTest::newRow("possessive") << u"dog\u2019s"_s << u"dog"_s << u"noun"_s;
        for (const char *none : {"", " ", "xqzzy", "comput", "the", "asdf.txt", "12*3", "\u0301"})
            QTest::newRow(none) << QString::fromUtf8(none) << QString() << QString();
    }
    void words()
    {
        QFETCH(QString, typed);
        QFETCH(QString, first);
        QFETCH(QString, part);
        const QVariantList found = d.entries(typed);
        QCOMPARE(words(found).value(0), first);
        QCOMPARE(pos(found), part);
        if (!first.isEmpty())
            QVERIFY(!definition(found).isEmpty());
    }
    void severalWords()
    {
        QCOMPARE(words(d.entries(u"left"_s)).first(), u"left"_s);   // itself, then what it is a form of
        QVERIFY(words(d.entries(u"left"_s)).contains(u"leave"_s));
        QCOMPARE(words(d.entries(u"polish"_s)), QStringList({u"polish"_s, u"Polish"_s}));
        QCOMPARE(words(d.entries(u"Polish"_s)), QStringList({u"Polish"_s, u"polish"_s}));
        const QVariantMap lead = d.entries(u"lead"_s).first().toMap();   // said in two ways
        QVERIFY(!lead[u"pronunciation"_s].toString().isEmpty());
        QStringList others;
        for (const QVariant &p : lead[u"parts"_s].toList())
            others << p.toMap()[u"pronunciation"_s].toString();
        others.removeAll(QString());
        QCOMPARE(others.size(), 1);
        QVERIFY(others.first() != lead[u"pronunciation"_s].toString());
    }
    void asked_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QString>("word");
        QTest::newRow("define") << u"define run"_s << u"run"_s;
        QTest::newRow("Define:") << u"Define: Run"_s << u"Run"_s;
        QTest::newRow("definition of") << u"definition of ice cream"_s << u"ice cream"_s;
        QTest::newRow("meaning") << u"run meaning"_s << u"run"_s;
        QTest::newRow("what does") << u"what does serendipity mean?"_s << u"serendipity"_s;
        QTest::newRow("only the word") << u"define"_s << u""_s;
        QTest::newRow("plain") << u"run"_s << u""_s;
    }
    void asked()
    {
        QFETCH(QString, query);
        QFETCH(QString, word);
        QCOMPARE(Dictionary::askedFor(query), word);
        if (!word.isEmpty())
            QCOMPARE(d.search(query)[u"asked"_s].toBool(), true);
    }
    void searching()
    {
        QCOMPARE(d.search(u"computer"_s)[u"asked"_s], QVariant(false));
        QCOMPARE(words(d.search(u"define"_s)[u"entries"_s].toList()), QStringList{u"define"_s});
        QVERIFY(d.search(u"define xqzzy"_s).isEmpty());
        QVERIFY(d.search(QString(5000, u'a')).isEmpty());
        QVERIFY(d.search(u"in"_s).isEmpty());   // so short it is the start of something (and would be indium)
        QCOMPARE(d.search(u"define in"_s)[u"asked"_s], QVariant(true));
    }
    void quick()
    {
        const Dictionary fresh(QStringLiteral(SHELF_DICT));   // with opening the file
        const QStringList typed{u"r"_s, u"ru"_s, u"run"_s, u"runn"_s, u"runni"_s, u"runnin"_s, u"running"_s, u"define running"_s, u"unrelated words here"_s};
        QElapsedTimer t;
        t.start();
        fresh.search(u"computer"_s);
        const qint64 first = t.nsecsElapsed();
        t.restart();
        for (int i = 0; i < 100; ++i)
            for (const QString &q : typed)
                fresh.search(q);
        const double each = t.nsecsElapsed() / 1e6 / (100 * typed.size());
        qInfo("first lookup %.3f ms, then %.4f ms each", first / 1e6, each);
        QVERIFY(each < 1);   // a frame at 200 Hz is 5 ms
    }
    void missingFile()
    {
        QVERIFY(Dictionary(u"/nonexistent/english.dict"_s).search(u"computer"_s).isEmpty());
    }
    void damagedFiles()
    {
        QFile f(QStringLiteral(SHELF_DICT));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray good = f.readAll();
        QTemporaryDir dir;
        QRandomGenerator rnd(7);
        const auto with = [&](const QByteArray &bytes) {
            const QString path = dir.filePath(u"d"_s);
            QFile::remove(path);
            QFile out(path);
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(bytes);
            out.close();
            const Dictionary bad(path);
            for (const QString &q : {u"run"_s, u"computers"_s, u"left"_s, u"zebra"_s, u"define polish"_s})
                bad.search(q);   // must not crash or hang
        };
        for (const qsizetype cut : {0, 7, 19, 20, 5000, 2000000})
            with(good.left(cut));
        for (int round = 0; round < 6; ++round) {
            QByteArray b = good;
            for (int i = 0; i < 400000; ++i)
                b[rnd.bounded(20, int(b.size()))] = char(rnd.generate());
            with(b);
        }
    }
};

QTEST_GUILESS_MAIN(TestDictionary)
#include "tst_dictionary.moc"
