// Convert: every unit into every other of its category against convert_oracle.py (built from the definitions), the two rows,
// and the exchange rates with and without a network (a local file stands in for the bank).
#include "converter.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

static const struct { const char *value, *from, *to, *shown; } kTable[] = {
#include "convert.inc"
};

static const QByteArray kXml =
    "<?xml version=\"1.0\"?><gesmes:Envelope xmlns:gesmes=\"http://www.gesmes.org/xml/2002-08-01\" xmlns=\"http://www.ecb.int/vocabulary/2002-08-01/eurofxref\">"
    "<Cube><Cube time='2026-12-24'><Cube currency='USD' rate='1.1000'/><Cube currency='JPY' rate='176.00'/><Cube currency='IDR' rate='19250.5'/>"
    "<Cube currency='XXX' rate='2'/><Cube currency='GBP' rate='-1'/><Cube currency='CHF' rate='nan'/></Cube></Cube></gesmes:Envelope>";

class TestConverter : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

private Q_SLOTS:
    void initTestCase() { qputenv("SHELF_CALCULATOR_RATES", "file:///nonexistent/rates.xml"); }

    void table()
    {
        CalcEngine e;
        e.setScientific(true);
        Converter c;
        QSet<QString> seen;
        int wrong = 0;
        for (const auto &t : kTable) {
            const QString got = e.format(c.convert(Num::parse(QString::fromLatin1(t.value)), QString::fromLatin1(t.from), QString::fromLatin1(t.to)));
            if (got != QLatin1StringView(t.shown) && ++wrong)
                qWarning("%s %s in %s: %s, expected %s", t.value, t.from, t.to, qPrintable(got), t.shown);
            seen << QString::fromLatin1(t.from);
        }
        QCOMPARE(wrong, 0);
        for (const QVariant &k : c.categories())   // no unit without a test
            if (const QString id = k.toMap().value(u"id"_s).toString(); id != u"currency")
                for (const QVariant &u : c.units(id))
                    QVERIFY2(seen.contains(u.toMap().value(u"id"_s).toString()), qPrintable(u.toMap().value(u"id"_s).toString()));
    }

    void thereAndBack()   // exact: nothing is lost on the way
    {
        Converter c;
        const Num x = Num::parse(u"1234.5678"_s);
        for (const QVariant &k : c.categories()) {
            const QString id = k.toMap().value(u"id"_s).toString();
            if (id == u"currency") continue;
            for (const QVariant &a : c.units(id))
                for (const QVariant &b : c.units(id)) {
                    const QString p = a.toMap().value(u"id"_s).toString(), q = b.toMap().value(u"id"_s).toString();
                    if (p == u"rad" || q == u"rad") continue;
                    QVERIFY2(c.convert(c.convert(x, p, q), q, p) == x, qPrintable(p + u' ' + q));
                }
        }
        QVERIFY(!c.convert(x, u"mi"_s, u"kg"_s).ok());
        QVERIFY(!c.convert(x, u"mi"_s, u"nothing"_s).ok());
        QVERIFY(!c.convert(Num(0), u"mpg"_s, u"L100km"_s).ok());   // no fuel at all: not a number
        QVERIFY(!c.convert(Num::error(), u"mi"_s, u"km"_s).ok());
    }

    void rows()
    {
        CalcEngine e;
        Converter c;
        c.setEngine(&e);
        QCOMPARE(c.from() + u' ' + c.to(), u"mi km"_s);
        e.input(u"26.2"_s);
        QCOMPARE(c.upper(), u"26.2"_s);
        QCOMPARE(c.lower(), u"42.1648128"_s);
        e.input(u"*2="_s);
        QCOMPARE(c.lower(), u"84.3296256"_s);
        c.swap();                                   // the number stays, its unit changes
        QCOMPARE(c.upper(), u"52.4"_s);
        QCOMPARE(c.from() + u' ' + c.to(), u"km mi"_s);
        c.swap();
        c.setRow(1);                                // the lower one is typed now, and nothing jumps
        QCOMPARE(c.upper(), u"52.4"_s);
        QCOMPARE(c.lower(), u"84.3296256"_s);
        e.input(u"c5"_s);
        QCOMPARE(c.lower(), u"5"_s);
        QCOMPARE(c.upper(), u"3.10685596"_s);
        c.setRow(0);
        QCOMPARE(c.lower(), u"5"_s);                // unrounded behind the display
        c.setUnit(0, u"kg"_s);                      // another category takes the other row along
        QCOMPARE(c.category() + c.from() + c.to(), u"weightkglb"_s);
        c.setUnit(1, u"kg"_s);                      // twice the same: they change places
        QCOMPARE(c.from() + u' ' + c.to(), u"lb kg"_s);
        c.setUnit(1, u"oz"_s);
        c.setUnit(1, u"C"_s);
        QCOMPARE(c.from() + u' ' + c.to(), u"F C"_s);
        c.setUnit(0, u"lb"_s);                      // what it was last there
        QCOMPARE(c.to(), u"oz"_s);
        QVERIFY(!c.restore(u"mi"_s, u"kg"_s));
        QVERIFY(!c.restore(u"rubbish"_s, u""_s));
        QCOMPARE(c.from(), u"lb"_s);
        e.input(u"a1/0="_s);
        QCOMPARE(c.lower(), u"Error"_s);
    }

    void currency()
    {
        CalcEngine e;
        Converter c;
        const QString cache = m_dir.filePath(u"sub/rates.xml"_s);
        c.setCacheFile(cache);
        c.setEngine(&e);
        QCOMPARE(c.status(), QString());
        e.input(u"100"_s);
        // no network, nothing kept: it says so and invents nothing
        c.setUnit(0, u"USD"_s);
        QCOMPARE(c.rates(), u"loading"_s);
        QTRY_COMPARE(c.rates(), u"offline"_s);
        QCOMPARE(c.status(), u"Currency needs the internet."_s);
        QCOMPARE(c.lower(), u"\u2014"_s);
        QVERIFY(!QFile::exists(cache));
        // Try Again once there is one
        QFile f(m_dir.filePath(u"bank.xml"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(kXml);
        f.close();
        qputenv("SHELF_CALCULATOR_RATES", QUrl::fromLocalFile(f.fileName()).toEncoded());
        c.refresh();
        QTRY_COMPARE(c.rates(), u"ready"_s);
        QVERIFY2(c.status().startsWith(u"Rates from "), qPrintable(c.status()));
        QCOMPARE(c.from() + u' ' + c.to(), u"USD EUR"_s);
        QCOMPARE(c.lower(), u"90.91"_s);
        c.setUnit(1, u"JPY"_s);
        QCOMPARE(c.lower(), u"16,000"_s);
        c.setUnit(0, u"IDR"_s);
        c.setUnit(1, u"USD"_s);
        QCOMPARE(c.lower(), u"0.01"_s);
        e.input(u"c1"_s);
        QCOMPARE(c.lower(), u"0.00005714"_s);       // not "0"
        // only currencies with a sensible rate are offered
        QStringList codes;
        for (const QVariant &u : c.units(u"currency"_s)) codes << u.toMap().value(u"id"_s).toString();
        QCOMPARE(codes, (QStringList{u"USD"_s, u"EUR"_s, u"IDR"_s, u"JPY"_s}));
        // kept for the next start without a network
        qputenv("SHELF_CALCULATOR_RATES", "file:///nonexistent/rates.xml");
        Converter later;
        later.setCacheFile(cache);
        later.setEngine(&e);
        later.setUnit(0, u"EUR"_s);
        QCOMPARE(later.rates(), u"ready"_s);
        QCOMPARE(later.lower(), u"1.1"_s);
        QTest::qWait(50);
        QCOMPARE(later.rates(), u"ready"_s);
        // rubbish changes nothing
        QVERIFY(!later.readRates("<html>captive portal</html>"));
        QVERIFY(!later.readRates("<a><Cube time='2026-12-24'><Cube currency='USD' rate='1.2'/>"));
        QCOMPARE(later.lower(), u"1.1"_s);
    }
};

QTEST_GUILESS_MAIN(TestConverter)
#include "tst_converter.moc"
