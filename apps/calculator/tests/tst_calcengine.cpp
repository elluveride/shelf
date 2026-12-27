// Calculator engine: macOS 27 Calculator, Basic and Scientific (see calcengine.h for the rules).
#include <QSet>
#include <QSignalSpy>
#include <QRandomGenerator>
#include <QTest>

#include <ctime>

#include "calcengine.h"
#include "oracle.inc"

using namespace Qt::StringLiterals;

class TestCalcEngine : public QObject
{
    Q_OBJECT

    // run a key sequence on a fresh engine and return the display
    static QString run(const QString &keys)
    {
        CalcEngine e;
        e.input(keys);
        return e.display();
    }

private Q_SLOTS:
    void startsAtZero()
    {
        CalcEngine e;
        QCOMPARE(e.display(), u"0"_s);
        QVERIFY(!e.canBackspace());
        QVERIFY(e.activeOperator().isEmpty());
    }

    void typing_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        QTest::newRow("single") << u"7"_s << u"7"_s;
        QTest::newRow("leading zeros") << u"0007"_s << u"7"_s;
        QTest::newRow("zero stays") << u"000"_s << u"0"_s;
        QTest::newRow("grouping 4") << u"1234"_s << u"1,234"_s;
        QTest::newRow("grouping 7") << u"1234567"_s << u"1,234,567"_s;
        QTest::newRow("nine digits max") << u"1234567890123"_s << u"123,456,789"_s;
        QTest::newRow("decimal") << u"3.14"_s << u"3.14"_s;
        QTest::newRow("leading point") << u".5"_s << u"0.5"_s;
        QTest::newRow("trailing point shown") << u"12."_s << u"12."_s;
        QTest::newRow("trailing zeros shown") << u"1.500"_s << u"1.500"_s;
        QTest::newRow("second point ignored") << u"1.2.3"_s << u"1.23"_s;
        QTest::newRow("grouping with decimals") << u"12345.67"_s << u"12,345.67"_s;
        QTest::newRow("decimal digit cap") << u"0.1234567899"_s << u"0.12345678"_s;
        QTest::newRow("point after nine digits") << u"123456789.1"_s << u"123,456,789"_s;
    }
    void typing()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(run(keys), display);
    }

    void arithmetic_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        QTest::newRow("add") << u"2+3="_s << u"5"_s;
        QTest::newRow("sub") << u"2-3="_s << u"-1"_s;
        QTest::newRow("mul") << u"6*7="_s << u"42"_s;
        QTest::newRow("div") << u"1/4="_s << u"0.25"_s;
        QTest::newRow("float noise hidden") << u".1+.2="_s << u"0.3"_s;
        QTest::newRow("thirds") << u"2/3="_s << u"0.66666667"_s;
        QTest::newRow("one third back") << u"1/3*3="_s << u"1"_s;
        QTest::newRow("big grouping") << u"999999*999="_s << u"998,999,001"_s;
        QTest::newRow("negative result grouping") << u"0-1234567="_s << u"-1,234,567"_s;
        QTest::newRow("decimals rounded to nine digits") << u"10/7="_s << u"1.42857143"_s;
        QTest::newRow("large int part fewer decimals") << u"1000000/7="_s << u"142,857.143"_s;
        QTest::newRow("typed trailing point") << u"5.="_s << u"5"_s;
    }
    void arithmetic()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(run(keys), display);
    }

    void precedence_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        QTest::newRow("mul before add") << u"2+3*4="_s << u"14"_s;
        QTest::newRow("div before sub") << u"10-6/2="_s << u"7"_s;
        QTest::newRow("left to right same level") << u"8/4/2="_s << u"1"_s;
        QTest::newRow("sub left assoc") << u"10-4-3="_s << u"3"_s;
        QTest::newRow("mixed") << u"1+2*3-4/2="_s << u"5"_s;
        QTest::newRow("chain of products") << u"2+3*4*5="_s << u"62"_s;
        QTest::newRow("product then sum") << u"2*3+4*5="_s << u"26"_s;
        // the display shows the running value at each operator
        QTest::newRow("pending add shows operand") << u"2+3*"_s << u"3"_s;
        QTest::newRow("reduced product shows") << u"2*3+"_s << u"6"_s;
        QTest::newRow("full reduce at +") << u"2+3*4+"_s << u"14"_s;
        QTest::newRow("operator shows left value") << u"12+"_s << u"12"_s;
    }
    void precedence()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(run(keys), display);
    }

    void operatorReplacement()
    {
        QCOMPARE(run(u"2+*3="_s), u"6"_s);
        QCOMPARE(run(u"2*+3="_s), u"5"_s);
        QCOMPARE(run(u"9-+1="_s), u"10"_s);
        // replacing x by + reduces the pending sum: 2 + 3 x -> 2 + 3 + = 5 +
        CalcEngine e;
        e.input(u"2+3*"_s);
        QCOMPARE(e.activeOperator(), u"*"_s);
        e.op(u"+"_s);
        QCOMPARE(e.display(), u"5"_s);
        QCOMPARE(e.activeOperator(), u"+"_s);
        e.input(u"1="_s);
        QCOMPARE(e.display(), u"6"_s);
    }

    void activeOperator()
    {
        CalcEngine e;
        e.input(u"5*"_s);
        QCOMPARE(e.activeOperator(), u"*"_s);
        e.input(u"3"_s);
        QVERIFY(e.activeOperator().isEmpty());   // highlight ends when the next number starts
        e.op(QString(QChar(0x00F7)));               // the key labels work too
        QCOMPARE(e.activeOperator(), u"/"_s);
        e.op(u"x"_s);
        QCOMPARE(e.activeOperator(), u"*"_s);
        e.op(QString(QChar(0x2212)));
        QCOMPARE(e.activeOperator(), u"-"_s);
        e.equals();
        QVERIFY(e.activeOperator().isEmpty());
    }

    void repeatedEquals_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        QTest::newRow("add repeats") << u"2+3==="_s << u"11"_s;
        QTest::newRow("sub repeats") << u"10-2=="_s << u"6"_s;
        QTest::newRow("mul repeats") << u"2*3=="_s << u"18"_s;
        QTest::newRow("div repeats") << u"100/2=="_s << u"25"_s;
        QTest::newRow("square with =") << u"5*="_s << u"25"_s;
        QTest::newRow("double with =") << u"4+="_s << u"8"_s;
        QTest::newRow("repeat on new entry") << u"2+3=10="_s << u"13"_s;
        QTest::newRow("last op repeats after precedence") << u"2+3*4=="_s << u"56"_s;
        QTest::newRow("lone equals") << u"7="_s << u"7"_s;
        QTest::newRow("equals on zero") << u"="_s << u"0"_s;
    }
    void repeatedEquals()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(run(keys), display);
    }

    void continueAfterResult()
    {
        QCOMPARE(run(u"2+3=*2="_s), u"10"_s);   // operator continues with the result
        QCOMPARE(run(u"2+3=7"_s), u"7"_s);      // a digit starts a new number
        QCOMPARE(run(u"2+3=7+1="_s), u"8"_s);
        QCOMPARE(run(u"2+3=.5"_s), u"0.5"_s);
    }

    void percent_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        QTest::newRow("plain") << u"50%"_s << u"0.5"_s;
        QTest::newRow("percent of addend") << u"200+10%"_s << u"20"_s;
        QTest::newRow("add percent") << u"200+10%="_s << u"220"_s;
        QTest::newRow("subtract percent") << u"80-25%="_s << u"60"_s;
        QTest::newRow("multiply percent") << u"50*10%"_s << u"0.1"_s;
        QTest::newRow("multiply percent result") << u"50*10%="_s << u"5"_s;
        QTest::newRow("divide percent") << u"50/10%="_s << u"500"_s;
        QTest::newRow("percent of result") << u"2+3=%"_s << u"0.05"_s;
        QTest::newRow("percent of reduced left") << u"2*50+10%"_s << u"10"_s;
        QTest::newRow("percent with no entry") << u"50+%"_s << u"25"_s;
        QTest::newRow("double percent") << u"5%%"_s << u"0.0005"_s;
    }
    void percent()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(run(keys), display);
    }

    void negate_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        QTest::newRow("entry") << u"5n"_s << u"-5"_s;
        QTest::newRow("twice") << u"5nn"_s << u"5"_s;
        QTest::newRow("before digits") << u"n"_s << u"-0"_s;
        QTest::newRow("then digits") << u"n7"_s << u"-7"_s;
        QTest::newRow("keeps typing") << u"12n3"_s << u"-123"_s;
        QTest::newRow("decimal") << u"1.5n"_s << u"-1.5"_s;
        QTest::newRow("after operator") << u"5*n"_s << u"-0"_s;
        QTest::newRow("after operator then digit") << u"5*n2="_s << u"-10"_s;
        QTest::newRow("result") << u"2+3=n"_s << u"-5"_s;
        QTest::newRow("result then op") << u"2+3=n+1="_s << u"-4"_s;
        QTest::newRow("grouped") << u"1234567n"_s << u"-1,234,567"_s;
        QTest::newRow("zero result is not -0") << u"0n="_s << u"0"_s;
    }
    void negate()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(run(keys), display);
    }

    void backspace()
    {
        QCOMPARE(run(u"123b"_s), u"12"_s);
        QCOMPARE(run(u"1bb"_s), u"0"_s);
        QCOMPARE(run(u"1.5b"_s), u"1."_s);
        QCOMPARE(run(u"1.5bb"_s), u"1"_s);
        QCOMPARE(run(u"5nb"_s), u"0"_s);
        QCOMPARE(run(u"12345b+1="_s), u"1,235"_s);
        QCOMPARE(run(u"2+3=b"_s), u"5"_s);   // results can't be edited
        QCOMPARE(run(u"4+b"_s), u"4"_s);     // nothing typed yet
    }

    void deleteOrClearKey()
    {
        CalcEngine e;
        QVERIFY(!e.canBackspace());   // shows AC
        e.input(u"12"_s);
        QVERIFY(e.canBackspace());    // shows Delete
        e.deleteOrClear();
        QCOMPARE(e.display(), u"1"_s);
        e.deleteOrClear();
        QCOMPARE(e.display(), u"0"_s);
        QVERIFY(!e.canBackspace());
        e.input(u"5+3"_s);
        e.deleteOrClear();            // deletes the 3
        QCOMPARE(e.display(), u"0"_s);
        e.deleteOrClear();            // now AC: the pending 5 + is gone
        e.input(u"2="_s);
        QCOMPARE(e.display(), u"2"_s);
        e.input(u"+"_s);
        QVERIFY(!e.canBackspace());
    }

    void clearEntryKeepsPending()
    {
        QCOMPARE(run(u"5+3c2="_s), u"7"_s);
        QCOMPARE(run(u"5*3c="_s), u"0"_s);
        QCOMPARE(run(u"2+3*4c5="_s), u"17"_s);
        QCOMPARE(run(u"5+3a2="_s), u"2"_s);   // AC forgets everything
        QCOMPARE(run(u"2+3=a="_s), u"0"_s);   // ... including the repeat
    }

    void escapeIsClearThenAllClear()
    {
        CalcEngine e;
        e.input(u"5+3"_s);
        e.escape();                       // C: entry only
        QCOMPARE(e.display(), u"0"_s);
        e.input(u"2="_s);
        QCOMPARE(e.display(), u"7"_s);
        e.input(u"+4"_s);
        e.escape();
        e.escape();                       // second Esc: AC
        e.input(u"1="_s);
        QCOMPARE(e.display(), u"1"_s);
        e.input(u"2+3="_s);
        e.escape();                       // clears the result
        QCOMPARE(e.display(), u"0"_s);
    }

    void divisionByZero()
    {
        CalcEngine e;
        e.input(u"5/0="_s);
        QCOMPARE(e.display(), u"Error"_s);
        QVERIFY(e.error());
        e.input(u"+=%nb*"_s);                  // operators and functions do nothing in Error
        QCOMPARE(e.display(), u"Error"_s);
        e.input(u"7"_s);                       // a digit starts over
        QVERIFY(!e.error());
        QCOMPARE(e.display(), u"7"_s);
        QCOMPARE(run(u"0/0="_s), u"Error"_s);
        QCOMPARE(run(u"1+5/0+"_s), u"Error"_s);   // caught while reducing at an operator
        QCOMPARE(run(u"5/0=a"_s), u"0"_s);
        QCOMPARE(run(u"5/0=c"_s), u"0"_s);
        QCOMPARE(run(u"5/0=e"_s), u"0"_s);
        QCOMPARE(run(u"5/0=.5"_s), u"0.5"_s);
        QCOMPARE(run(u"5/0=n%b"_s), u"Error"_s);
        QCOMPARE(run(u"2/0="_s), u"Error"_s);
        QCOMPARE(run(u"4/2=0/="_s), u"Error"_s);   // 0 / 0 via repeat
    }

    void overflowIsError()
    {
        CalcEngine e;
        e.paste(u"1e300"_s);
        e.input(u"*"_s);
        e.paste(u"1e300"_s);
        e.equals();
        QCOMPARE(e.display(), u"Error"_s);
    }

    void format_data()
    {
        QTest::addColumn<double>("value");
        QTest::addColumn<QString>("display");
        QTest::newRow("zero") << 0.0 << u"0"_s;
        QTest::newRow("negative zero") << -0.0 << u"0"_s;
        QTest::newRow("int") << 42.0 << u"42"_s;
        QTest::newRow("grouped") << 1234567.0 << u"1,234,567"_s;
        QTest::newRow("nine digits") << 999999999.0 << u"999,999,999"_s;
        QTest::newRow("rounds into exponent") << 999999999.7 << u"1e9"_s;
        QTest::newRow("1e9") << 1e9 << u"1e9"_s;
        QTest::newRow("exponent mantissa") << 1234567890.0 << u"1.234568e9"_s;
        QTest::newRow("exponent two digits") << 1.5e12 << u"1.5e12"_s;
        QTest::newRow("exponent rounding") << 123456789012.0 << u"1.23457e11"_s;
        QTest::newRow("exponent carry") << 9.9999999e15 << u"1e16"_s;
        QTest::newRow("negative exponent big") << -2.5e10 << u"-2.5e10"_s;
        QTest::newRow("small fixed") << 0.00012345 << u"0.00012345"_s;
        QTest::newRow("small rounded") << 0.000123456789 << u"0.00012346"_s;
        QTest::newRow("smallest fixed") << 1e-8 << u"0.00000001"_s;
        QTest::newRow("tiny exponent") << 5e-9 << u"5e-9"_s;
        QTest::newRow("tiny exponent mantissa") << 1.23456789e-12 << u"1.23457e-12"_s;
        QTest::newRow("negative fraction") << -0.75 << u"-0.75"_s;
        QTest::newRow("pi") << 3.14159265358979 << u"3.14159265"_s;
        QTest::newRow("int part limits decimals") << 12345.6789123 << u"12,345.6789"_s;
        QTest::newRow("infinity") << qInf() << u"Error"_s;
        QTest::newRow("nan") << qQNaN() << u"Error"_s;
    }
    void format()
    {
        QFETCH(double, value);
        QFETCH(QString, display);
        CalcEngine e;
        QCOMPARE(e.format(value), display);
    }

    void exponentResults()
    {
        QCOMPARE(run(u"123456789*10="_s), u"1.234568e9"_s);
        QCOMPARE(run(u"999999999+1="_s), u"1e9"_s);
        QCOMPARE(run(u"1/3/100000000/1000="_s), u"3.33333e-12"_s);
        QCOMPARE(run(u"99999*99999*99999="_s), u"9.9997e14"_s);
    }

    void fullPrecisionKept()
    {
        // the display rounds, the value used for the next step doesn't
        QCOMPARE(run(u"2/3*3="_s), u"2"_s);
        QCOMPARE(run(u"10/3-3="_s), u"0.33333333"_s);
        QCOMPARE(run(u"123456789*10/10="_s), u"123,456,789"_s);
    }

    void locale()
    {
        CalcEngine e;
        e.setGroupSeparator(u"."_s);
        e.setDecimalPoint(u","_s);
        e.input(u"1234567.5"_s);
        QCOMPARE(e.display(), u"1.234.567,5"_s);
        QCOMPARE(e.copyText(), u"1234567,5"_s);
        e.input(u"*1000="_s);
        QCOMPARE(e.display(), u"1,234568e9"_s);
        QVERIFY(e.paste(u"2.500,25"_s));
        QCOMPARE(e.display(), u"2.500,25"_s);
    }

    void copy()
    {
        CalcEngine e;
        e.input(u"1234567.25"_s);
        QCOMPARE(e.copyText(), u"1234567.25"_s);
        e.input(u"*1000="_s);
        QCOMPARE(e.copyText(), u"1.234567e9"_s);
        e.input(u"a5/0="_s);
        QCOMPARE(e.copyText(), u"Error"_s);
    }

    void paste_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("ok");
        QTest::addColumn<QString>("display");
        QTest::newRow("int") << u"42"_s << true << u"42"_s;
        QTest::newRow("grouped") << u"1,234,567"_s << true << u"1,234,567"_s;
        QTest::newRow("spaces and newline") << u"  3.5\n"_s << true << u"3.5"_s;
        QTest::newRow("negative") << u"-12"_s << true << u"-12"_s;
        QTest::newRow("unicode minus") << QString(QChar(0x2212)) + u"7"_s << true << u"-7"_s;
        QTest::newRow("leading zeros") << u"007"_s << true << u"7"_s;
        QTest::newRow("long becomes value") << u"12345678901"_s << true << u"1.23457e10"_s;
        QTest::newRow("exponent") << u"2.5e3"_s << true << u"2,500"_s;
        QTest::newRow("text rejected") << u"hello"_s << false << u"0"_s;
        QTest::newRow("empty rejected") << u""_s << false << u"0"_s;
        QTest::newRow("inf rejected") << u"inf"_s << false << u"0"_s;
    }
    void paste()
    {
        QFETCH(QString, text);
        QFETCH(bool, ok);
        QFETCH(QString, display);
        CalcEngine e;
        QCOMPARE(e.paste(text), ok);
        QCOMPARE(e.display(), display);
    }

    void pasteIsAnOperand()
    {
        CalcEngine e;
        e.input(u"10+"_s);
        QVERIFY(e.paste(u"5"_s));
        e.input(u"="_s);
        QCOMPARE(e.display(), u"15"_s);
        QVERIFY(e.paste(u"12"_s));
        e.input(u"3"_s);   // a short paste stays editable
        QCOMPARE(e.display(), u"123"_s);
        e.input(u"5/0="_s);
        QVERIFY(e.paste(u"8"_s));   // paste recovers from Error
        QCOMPARE(e.display(), u"8"_s);
    }

    void history()
    {
        CalcEngine e;
        const auto last = [&] { const QVariantMap m = e.history().value(0).toMap(); return m.value(u"expression"_s).toString() + u" = "_s + m.value(u"result"_s).toString(); };
        e.input(u"2+3*4="_s);
        QCOMPARE(last(), u"2 + 3 \u00d7 4 = 14"_s);
        e.input(u"="_s);                       // repeats x 4
        QCOMPARE(last(), u"14 \u00d7 4 = 56"_s);
        e.input(u"-+1000="_s);                 // the second operator replaces the first
        QCOMPARE(last(), u"56 + 1,000 = 1,056"_s);
        e.input(u"9+a5="_s);                   // cleared: no calculation
        e.input(u"5/0="_s);                    // no result
        QCOMPARE(e.history().size(), 3);
        QVERIFY(e.error());
        e.useResult(2);
        QCOMPARE(e.display(), u"14"_s);
        e.input(u"+1="_s);
        QCOMPARE(last(), u"14 + 1 = 15"_s);
        e.input(u"20-"_s);
        e.useResult(0);                        // as an operand
        e.input(u"="_s);
        QCOMPARE(last(), u"20 \u2212 15 = 5"_s);
        e.clearHistory();
        QVERIFY(e.history().isEmpty());
    }

    // the display of a sequence with `digits` digits, on a fresh engine
    static QString calc(const char *keys, int digits)
    {
        CalcEngine e;
        e.setScientific(digits == CalcEngine::ScientificDigits);
        e.input(QString::fromUtf8(keys));
        return e.display();
    }

    void againstMpmath_data()
    {
        QTest::addColumn<int>("row");
        for (int i = 0; i < int(std::size(scientificRows)); ++i)
            QTest::newRow(scientificRows[i].keys) << i;
    }
    void againstMpmath()
    {
        QFETCH(int, row);
        QCOMPARE(calc(scientificRows[row].keys, 15), QString::fromUtf8(scientificRows[row].display));
    }

    // + - x / against fractions: no binary floating point in decimal arithmetic
    void againstFractions_data()
    {
        QTest::addColumn<int>("row");
        for (int i = 0; i < int(std::size(decimalRows)); ++i)
            QTest::addRow("%s (%d)", decimalRows[i].keys, decimalRows[i].digits) << i;
    }
    void againstFractions()
    {
        QFETCH(int, row);
        const DecimalRow &r = decimalRows[row];
        QCOMPARE(calc(r.keys, r.digits), QString::fromUtf8(r.display));
    }

    void scientific_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("display");
        const auto row = [](const char *keys, const char *display) { QTest::newRow(keys) << QString::fromUtf8(keys) << QString::fromUtf8(display); };
        // round answers stay round
        row("30[sin]", "0.5"); row("60[cos]", "0.5"); row("45[tan]", "1"); row("180[sin]", "0"); row("90[cos]", "0"); row("360[tan]", "0");
        row("270[sin]", "-1"); row("180[cos]", "-1"); row("90n[sin]", "-1"); row("30n[sin]", "-0.5"); row("36000000030[sin]", "0.5"); row("150[sin]", "0.5");
        row("0.5[asin]", "30"); row("1n[acos]", "180"); row("1[atan]", "45"); row("0.5[acos]", "60");
        row("90[tan]", "Error"); row("270[tan]", "Error"); row("2[asin]", "Error"); row("1.1n[acos]", "Error"); row("1[atanh]", "Error"); row("0.5[acosh]", "Error");
        row("2[sqrt][sq]", "2"); row("2[sqrt][sq]-2=", "0"); row("3[cbrt][cube]", "3"); row("5[ln][exp]", "5"); row("7[exp][ln]", "7"); row("2[log10][exp10]", "2");
        row("[e][ln]", "1"); row("1[exp]", "2.71828182845905"); row("1000[log10]", "3"); row("1024[log2]", "10"); row("0.001[log10]", "-3"); row("8[logy]2=", "3");
        row("20[sin][sq]+20[cos][sq]=", "1"); row("[pi]-[pi]=", "0"); row("[pi]/[pi]=", "1"); row("2[sqrt]*8[sqrt]=", "4"); row("1/3[sqrt]*3[sqrt]=", "1");
        // powers and roots
        row("2^10=", "1,024"); row("2^3^2=", "512"); row("2*3^2=", "18"); row("2^3*2=", "16"); row("1+2^3=", "9"); row("8^(1/3)=", "2"); row("8n^(1/3)=", "-2"); row("8n^(2/3)=", "4");
        row("4n^0.5=", "Error"); row("4n[sqrt]", "Error"); row("27n[cbrt]", "-3"); row("27[root]3=", "3"); row("32n[root]5=", "-2"); row("16n[root]4=", "Error"); row("0.04[sqrt]", "0.2");
        row("0^0=", "1"); row("0^2=", "0"); row("0^2n=", "Error"); row("0[root]0=", "Error"); row("5[root]0=", "Error"); row("1^999999999=", "1"); row("1n^999999999=", "-1"); row("2^1000=", "1.0715086072e301");
        row("2^1100=", "Error"); row("10^308=", "1e308"); row("10^309=", "Error"); row("0.5^1100=", "7.362151829e-332"); row("2^10000000000=", "Error"); row("0.5^10000000000=", "0"); row("3[ypow]2=", "8");
        row("1.5^2=", "2.25"); row("0.1^2=", "0.01"); row("1.1[sq]", "1.21"); row("1.1[cube]", "1.331"); row("8[inv]", "0.125"); row("0[inv]", "Error"); row("3[inv]*3=", "1");
        // factorial
        row("5[fact]", "120"); row("0[fact]", "1"); row("3n[fact]", "Error"); row("171[fact]", "Error"); row("1000000[fact]", "Error"); row("[ln]", "Error"); row("0.5[fact][sq]*4/[pi]=", "1");
        // parentheses
        row("2*(3+4)=", "14"); row("(2+3)*(4+5)=", "45"); row("((2+3)*2)^2=", "100"); row("2(3+4)=", "14"); row("(1+2)3=", "9"); row("(1+2)(3+4)=", "21"); row("2*(3+4=", "14"); row("(((5=", "5");
        row("(2+3", "3"); row("(2+3)", "5"); row(")", "0"); row("5)", "5"); row("()", "0"); row("(5+)", "10"); row("10-(2+3)=", "5"); row("10-(2+3)==", "0"); row("2+3=(4+5)=", "9"); row("(1/0)", "Error"); row("(1/0)+", "Error");
        row("2^(1/2)^2=", "1.18920711500272"); row("(3-5)[sq]", "4"); row("100-(50+10%)=", "45"); row("2[pi]", "3.14159265358979"); row("2+3[pi]=", "11.4247779607694"); row("[pi]2=", "6.28318530717959");
        // exponent entry
        row("1.5[ee]3", "1.5e3"); row("1.5[ee]", "1.5e0"); row("1.5[ee]3=", "1,500"); row("1.5[ee]3n=", "0.0015"); row("2[ee]3n4", "2e-34"); row("2[ee]34b", "2e3"); row("2[ee]3bb", "2"); row("[ee]6=", "1,000,000");
        row("2[ee]1234=", "2e123"); row("5[ee]999=", "Error"); row("5[ee]999+", "Error"); row("2[ee]05=", "200,000"); row("2[ee].5=", "200,000"); row("2+3=[ee]2", "5e2"); row("1[ee]400n+1=", "1");
        // memory
        row("5[m+]3[m+]a[mr]", "8"); row("5[m+]3[m-]a[mr]", "2"); row("5[m+][mc][mr]", "0"); row("5[m+]2*[mr]=", "10"); row("0.1[m+]0.2[m+]a[mr]-0.3=", "0"); row("5/0=[m+]a[mr]", "0");
        // long entries and results
        row("1234567890123456", "123,456,789,012,345"); row("999999999999999+1=", "1e15"); row("1/3=", "0.33333333333333"); row("2/3=", "0.66666666666667"); row("123456789*1000=", "123,456,789,000");
        row("2+3=[sin]=", "0.08715574274766"); row("5[xyz]", "5");
    }
    void scientific()
    {
        QFETCH(QString, keys);
        QFETCH(QString, display);
        QCOMPARE(calc(keys.toUtf8().constData(), 15), display);
    }

    void radians()
    {
        CalcEngine e;
        e.setScientific(true);
        e.setDegrees(false);
        const auto run = [&e](const char *keys) { e.allClear(); e.input(QString::fromUtf8(keys)); return e.display(); };
        QCOMPARE(run("[pi][sin]"), u"0"_s);
        QCOMPARE(run("[pi][cos]"), u"-1"_s);
        QCOMPARE(run("[pi]/2=[sin]"), u"1"_s);
        QCOMPARE(run("[pi]/2=[cos]"), u"0"_s);
        QCOMPARE(run("[pi]/2=[tan]"), u"Error"_s);
        QCOMPARE(run("[pi]/6=[sin]"), u"0.5"_s);
        QCOMPARE(run("1[sin]"), u"0.8414709848079"_s);
        QCOMPARE(run("1[atan]*4-[pi]="), u"0"_s);
        QCOMPARE(run("100[sin]"), u"-0.50636564110976"_s);
        QCOMPARE(run("2[sinh]"), u"3.62686040784702"_s);   // no angle: the same in both
        QCOMPARE(run("1[ee]100[sin]"), u"Error"_s);
    }

    void randomNumbers()
    {
        CalcEngine e;
        e.setScientific(true);
        QSet<QString> seen;
        for (int i = 0; i < 50; ++i) {
            e.input(u"[rand]"_s);
            const double v = e.copyText().toDouble();
            QVERIFY(v >= 0 && v <= 1);
            seen << e.display();
        }
        QVERIFY(seen.size() > 45);
    }

    void scientificHistory()
    {
        CalcEngine e;
        e.setScientific(true);
        const auto last = [&e](const char *keys) {
            e.allClear();
            e.input(QString::fromUtf8(keys));
            return e.history().value(0).toMap().value(u"expression"_s).toString();
        };
        QCOMPARE(last("2*(3+4)="), u"2 \u00d7 (3 + 4)"_s);
        QCOMPARE(last("30[sin]="), u"sin(30\u00b0)"_s);
        QCOMPARE(last("30[sin]*2="), u"sin(30\u00b0) \u00d7 2"_s);
        QCOMPARE(last("(2+3)="), u"2 + 3"_s);
        QCOMPARE(last("5n[sq]="), u"(-5)\u00b2"_s);
        QCOMPARE(last("(2+3)[sqrt]="), u"\u221a(2 + 3)"_s);
        QCOMPARE(last("2[pi]="), u"2 \u00d7 \u03c0"_s);
        QCOMPARE(last("27[root]3="), u"27 \u02b8\u221a 3"_s);
        e.allClear();
        e.input(u"2*(3+4"_s);
        QCOMPARE(e.expression(), u"2 \u00d7 (3 +"_s);
        QCOMPARE(e.openParens(), 1);
        e.input(u")"_s);
        QCOMPARE(e.expression(), u"2 \u00d7 (3 + 4)"_s);
        for (int i = 0; i < 120; ++i)
            e.input(u"1+1="_s);
        QCOMPARE(e.history().size(), CalcEngine::HistoryLength);
        e.input(u"a2/3="_s);
        e.input(u"a"_s);
        e.useResult(0);                        // unrounded
        e.input(u"*3="_s);
        QCOMPARE(e.display(), u"2"_s);
    }

    void switchingModes()
    {
        CalcEngine e;
        e.setScientific(true);
        e.input(u"123456789012"_s);
        e.setScientific(false);                // more digits than Basic shows: kept, rounded on display
        QCOMPARE(e.display(), u"1.23457e11"_s);
        e.setScientific(true);
        QCOMPARE(e.display(), u"123,456,789,012"_s);
        QCOMPARE(e.wholeValue(), u"123456789012"_s);
        e.input(u"/7="_s);
        QCOMPARE(e.wholeValue(), QString());
        e.takeValue(u"-5"_s);
        QCOMPARE(e.display(), u"-5"_s);
        e.input(u"+7="_s);
        QCOMPARE(e.display(), u"2"_s);
    }

    void pasteLimits()
    {
        CalcEngine e;
        QVERIFY(!e.paste(u"1e999999999"_s));
        QVERIFY(!e.paste(u"1e99999"_s));
        QVERIFY(!e.paste(u"\u0661\u0662"_s));   // other digits
        QVERIFY(!e.paste(u"1.2.3"_s));
        QVERIFY(!e.paste(QString(5000, u'9')));
        QVERIFY(!e.paste(u"."_s));
        QVERIFY(e.paste(u"0.1"_s));
        e.input(u"*3-0.3="_s);
        QCOMPARE(e.display(), u"0"_s);
        QVERIFY(e.paste(u"3.14159265358979323846"_s));   // more than is shown, not lost
        e.input(u"-3.14159265="_s);
        QCOMPARE(e.display(), u"3.589793e-9"_s);
    }

    // long chains neither slow down nor grow without end
    void longChains()
    {
        CalcEngine e;
        e.setScientific(true);
        e.input(u"1.000001"_s);
        for (int i = 0; i < 400; ++i)
            e.fn(i % 2 ? u"cbrt"_s : u"cube"_s);
        QVERIFY(!e.error());
        for (int i = 0; i < 400; ++i)
            e.fn(i % 2 ? u"atan"_s : u"sqrt"_s);
        QVERIFY(!e.error());
        e.input(u"a3"_s);
        for (int i = 0; i < 2000; ++i)
            e.input(u"/7*6.9+0.1="_s);
        QVERIFY(!e.error());
        e.input(u"a"_s + QString(200, u'(') + u"5="_s);
        QCOMPARE(e.display(), u"5"_s);
    }

    // Whatever is typed or pasted is answered at once: huge powers, factorials, angles, text of any size
    void neverHangs()
    {
        const QStringList numbers{u"0"_s, u"1"_s, u"2"_s, u"-1"_s, u"0.5"_s, u"3"_s, u"-0.5"_s, u"1.000000000000001"_s, u"0.999999999999999"_s, u"999999999999999"_s, u"-999999999999999.5"_s, u"-99999.5"_s,
                                  u"1e308"_s, u"-1e308"_s, u"9.99e308"_s, u"1e-308"_s, u"1e-9999"_s, u"1.7e-9000"_s, u"-1.7e-9000"_s, u"1000"_s, u"999.5"_s, u"-1e15"_s, u"-123456789012.25"_s, u"123456789.123456789"_s,
                                  u"1e-30"_s, u"179.999999999999"_s, u"1e30"_s, u"1234567e20"_s, u"-3"_s, u"0.333333333333333333333333333333333333333333333333333333333333"_s};
        const QStringList fns{u"sq"_s, u"cube"_s, u"inv"_s, u"sqrt"_s, u"cbrt"_s, u"exp"_s, u"exp10"_s, u"exp2"_s, u"ln"_s, u"log10"_s, u"log2"_s, u"fact"_s, u"sin"_s, u"cos"_s, u"tan"_s,
                              u"asin"_s, u"acos"_s, u"atan"_s, u"sinh"_s, u"cosh"_s, u"tanh"_s, u"asinh"_s, u"acosh"_s, u"atanh"_s};
        QStringList slow;
        std::clock_t t = 0;   // its own CPU time: other work on the computer doesn't count
        const auto timed = [&](const QString &what, const std::function<void()> &f) {
            t = std::clock();
            f();
            const qint64 ms = (std::clock() - t) * 1000 / CLOCKS_PER_SEC;
            if (ms > 300) slow << what + u' ' + QString::number(ms) + u" ms"_s;
        };
        CalcEngine e;
        e.setScientific(true);
        for (const bool degrees : {true, false}) {
            e.setDegrees(degrees);
            for (const QString &n : numbers)
                for (const QString &f : fns)
                    timed(f + u' ' + n, [&] { e.allClear(); e.paste(n); e.fn(f); (void)e.display(); e.fn(f); (void)e.display(); (void)e.expression(); });
        }
        for (const QString &a : numbers)
            for (const QString &b : numbers)
                for (const QString &o : QStringList{u"+"_s, u"-"_s, u"*"_s, u"/"_s, u"^"_s, u"root"_s, u"logy"_s, u"ypow"_s})
                    timed(a + o + b, [&] { e.allClear(); e.paste(a); e.op(o); e.paste(b); e.equals(); (void)e.display(); e.equals(); (void)e.display(); });
        for (const QString &text : QStringList{QString(20'000'000, u'9'), QString(20'000'000, u' '), QString(20'000'000, u','), u"1."_s + QString(20'000'000, u'0') + u'x', QString(20'000'000, u'-'),
                                    u"1e"_s + QString(20'000'000, u'9'), QString(1990, u'9') + u"e-19000"_s})
            timed(u"paste "_s + text.left(3), [&] { e.allClear(); (void)e.paste(text); (void)e.display(); });
        // the running text of a key held down stays short enough to draw
        e.allClear();
        e.input(u"1"_s);
        for (int i = 0; i < 5000; ++i) e.fn(i % 2 ? u"sin"_s : u"atan"_s);
        QVERIFY2(e.expression().size() < 2000, qPrintable(QString::number(e.expression().size())));
        e.allClear();
        for (int i = 0; i < 5000; ++i) e.input(u"1.5+"_s);
        QVERIFY2(e.expression().size() < 2000, qPrintable(QString::number(e.expression().size())));
        // random keys
        QRandomGenerator rnd(5);
        const QString keys = u"0123456789.+-*/^()=%nbc"_s;
        QString typed;
        for (int i = 0; i < 60'000; ++i) {
            const int k = rnd.bounded(100);
            const QString key = k < 80 ? QString(keys.at(rnd.bounded(keys.size()))) : k < 82 ? QString(u'a')
                : u'[' + (k < 95 ? fns.at(rnd.bounded(fns.size())) : QStringList{u"ee"_s, u"m+"_s, u"m-"_s, u"mr"_s, u"root"_s, u"logy"_s, u"ypow"_s, u"pi"_s, u"e"_s}.at(rnd.bounded(9))) + u']';
            typed = QString(typed + key).right(400);
            timed(typed, [&] { e.input(key); (void)e.display(); (void)e.expression(); });
        }
        QVERIFY2(slow.isEmpty(), qPrintable(slow.join(u'\n')));
    }

    void changedSignal()
    {
        CalcEngine e;
        QSignalSpy spy(&e, &CalcEngine::changed);
        e.input(u"1+2="_s);
        QCOMPARE(spy.count(), 4);
    }
};

QTEST_GUILESS_MAIN(TestCalcEngine)
#include "tst_calcengine.moc"
