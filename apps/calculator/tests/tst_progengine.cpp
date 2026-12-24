// Programmer calculator (see progengine.h for the rules).
#include <QTest>

#include "oracle.inc"
#include "progengine.h"

using namespace Qt::StringLiterals;

class TestProgEngine : public QObject
{
    Q_OBJECT

    static QString run(const QString &keys, int base)
    {
        ProgEngine e;
        e.setBase(base);
        e.input(keys);
        return e.display();
    }

private Q_SLOTS:
    void againstPython_data()
    {
        QTest::addColumn<int>("row");
        for (int i = 0; i < int(std::size(programmerRows)); ++i)
            QTest::addRow("%s (%d)", programmerRows[i].keys, programmerRows[i].base) << i;
    }
    void againstPython()
    {
        QFETCH(int, row);
        const ProgRow &r = programmerRows[row];
        QCOMPARE(run(QString::fromUtf8(r.keys), r.base), QString::fromUtf8(r.display));
    }

    void keys_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<int>("base");
        QTest::addColumn<QString>("display");
        const auto row = [](const char *keys, int base, const char *display) { QTest::addRow("%s (%d)", keys, base) << QString::fromUtf8(keys) << base << QString::fromUtf8(display); };
        row("5-7=", 10, "-2"); row("5-7=", 16, "0xFFFFFFFFFFFFFFFE"); row("0[ones]", 10, "-1"); row("9", 8, "0"); row("18", 8, "1"); row("1G", 16, "0x1"); row("A", 10, "0");
        row("9223372036854775807+1=", 10, "-9,223,372,036,854,775,808"); row("9223372036854775808", 10, "922,337,203,685,477,580"); row("FFFFFFFFFFFFFFFFF", 16, "0xFFFFFFFFFFFFFFFF");
        row("[FF][FF]", 16, "0xFFFF"); row("1[00]", 16, "0x100"); row("1[00]", 10, "100"); row("[FF]", 10, "0");
        row("2+3*4=", 10, "14"); row("1|2&3=", 10, "3"); row("6&3+1=", 10, "4"); row("1<2+1=", 10, "8"); row("5^1|8=", 10, "12"); row("2+3==", 10, "8"); row("2+*3=", 10, "6"); row("7=", 10, "7");
        row("7/2=", 10, "3"); row("0-7/2=", 10, "-3"); row("5/0=", 10, "Error"); row("5/0=3", 10, "3"); row("1<64=", 10, "0"); row("1<63=", 10, "-9,223,372,036,854,775,808"); row("1<63=/1[twos]=", 10, "-9,223,372,036,854,775,808");
        row("1234[byteflip]", 16, "0x3412"); row("12345678[wordflip]", 16, "0x56781234"); row("1[ror]", 16, "0x8000000000000000"); row("8000000000000000[rol]", 16, "0x1"); row("12b", 16, "0x1"); row("5+3c2=", 10, "7"); row("5+3a2=", 10, "2");
    }
    void keys()
    {
        QFETCH(QString, keys);
        QFETCH(int, base);
        QFETCH(QString, display);
        QCOMPARE(run(keys, base), display);
    }

    void bases()
    {
        ProgEngine e;
        e.input(u"255"_s);
        e.setBase(16);
        QCOMPARE(e.display(), u"0xFF"_s);
        e.setBase(8);
        QCOMPARE(e.display(), u"377"_s);
        e.setBase(7);                          // no such key
        QCOMPARE(e.base(), 8);
        QVERIFY(!e.digitWorks(u"8"_s));
        QVERIFY(!e.digitWorks(u"FF"_s));
        QVERIFY(e.digitWorks(u"00"_s));
    }

    void bitsAndCharacters()
    {
        ProgEngine e;
        QCOMPARE(e.bits(), QString(64, u'0'));
        e.toggleBit(0);
        e.toggleBit(63);
        QCOMPARE(e.bits(), u"1"_s + QString(62, u'0') + u"1"_s);
        e.toggleBit(63);
        QCOMPARE(e.display(), u"1"_s);
        e.toggleBit(64);
        QCOMPARE(e.display(), u"1"_s);
        e.setBase(16);
        e.input(u"a5368656C66"_s);
        QCOMPARE(e.character(), u"Shelf"_s);
        e.setUnicode(true);
        QCOMPARE(e.character(), QString());    // beyond Unicode
        e.input(u"a1F600"_s);
        QCOMPARE(e.character(), u"\U0001F600"_s);
        e.input(u"aD800"_s);
        QCOMPARE(e.character(), QString());    // half a character
        e.input(u"a"_s);
        QCOMPARE(e.character(), QString());
    }

    void history()
    {
        ProgEngine e;
        e.setBase(16);
        e.input(u"F0|F="_s);
        QCOMPARE(e.history().value(0).toMap().value(u"expression"_s).toString(), u"0xF0 OR 0xF"_s);
        QCOMPARE(e.history().value(0).toMap().value(u"result"_s).toString(), u"0xFF"_s);
        e.input(u"1<4="_s);
        QCOMPARE(e.history().value(0).toMap().value(u"expression"_s).toString(), u"0x1 << 0x4"_s);
        e.useResult(1);
        QCOMPARE(e.display(), u"0xFF"_s);
        e.clearHistory();
        QVERIFY(e.history().isEmpty());
        e.useResult(0);
        QCOMPARE(e.display(), u"0xFF"_s);
    }

    void copyAndPaste()
    {
        ProgEngine e;
        QVERIFY(e.paste(u"1,234,567"_s));
        QCOMPARE(e.copyText(), u"1234567"_s);
        QVERIFY(e.paste(u"-5"_s));
        QCOMPARE(e.display(), u"-5"_s);
        QVERIFY(e.paste(u"0xff"_s));           // says itself what it is
        QCOMPARE(e.display(), u"255"_s);
        QVERIFY(e.paste(u"0b1010"_s));
        QCOMPARE(e.display(), u"10"_s);
        QVERIFY(!e.paste(u"12.5"_s));
        QVERIFY(!e.paste(u"hello"_s));
        QVERIFY(!e.paste(u"99999999999999999999999"_s));
        QCOMPARE(e.display(), u"10"_s);
        e.setBase(16);
        QVERIFY(e.paste(u"dead beef"_s));
        QCOMPARE(e.copyText(), u"0xDEADBEEF"_s);
        e.setBase(8);
        QVERIFY(!e.paste(u"9"_s));
    }

    void switchingModes()
    {
        ProgEngine e;
        e.takeValue(u"-12"_s);
        QCOMPARE(e.display(), u"-12"_s);
        QCOMPARE(e.wholeValue(), u"-12"_s);
        e.takeValue(QString());
        QCOMPARE(e.display(), u"0"_s);
        e.takeValue(u"99999999999999999999"_s);
        QCOMPARE(e.display(), u"0"_s);
    }
};

QTEST_GUILESS_MAIN(TestProgEngine)
#include "tst_progengine.moc"
