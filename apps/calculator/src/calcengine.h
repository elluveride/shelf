// Calculator engine (macOS 27 Calculator, Basic and Scientific). Pure logic, no UI: the QML keypad and the keyboard both
// drive these slots, and tests/tst_calcengine.cpp pins the behaviour down. The numbers are exact (number.h).
//
// Behaviour (what macOS/iOS does):
// - Precedence: powers and roots bind tighter than x and /, those tighter than + and -. Pressing an operator evaluates
//   everything it can, so the display shows the running value (2 + 3 x shows 3, 2 x 3 + shows 6, 2 + 3 x 4 + shows 14).
//   2 ^ 3 ^ 2 is 2 ^ 9.
// - Pressing another operator right after one replaces it (2 + x 3 = 6).
// - = repeats the last operation (2 + 3 = = = gives 5, 8, 11); "5 x =" squares; a new entry after = with no
//   operator applies the repeat to it (2 + 3 = then 10 = gives 13). It closes the parentheses that are still open.
// - %: after + or - it is a percentage of the left operand (200 + 10 % shows 20, = gives 220); otherwise x / 100.
// - +/- negates the entry (or the result); right after an operator it starts a "-0" entry, after EE it turns the exponent.
// - The top-left key is Delete (backspace) while there's a typed entry, else AC (all clear). C clears the entry
//   only, keeping the pending calculation (5 + 3 C 2 = gives 7). Esc = C, then AC.
// - A number next to a parenthesis or a constant multiplies: 2 ( 3 + 4 ), 2 pi.
// - At most 9 digits (15 in Scientific) can be typed. Results show at most that many with digit grouping; beyond that they
//   switch to exponent notation (1.234568e9). Division by zero, and what has no real answer, shows "Error".
#pragma once

#include "number.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class CalcEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString display READ display NOTIFY changed)
    Q_PROPERTY(QString expression READ expression NOTIFY changed)   // what the next = works out, up to the entry
    Q_PROPERTY(bool canBackspace READ canBackspace NOTIFY changed)
    Q_PROPERTY(QString activeOperator READ activeOperator NOTIFY changed)
    Q_PROPERTY(bool error READ error NOTIFY changed)
    Q_PROPERTY(int openParens READ openParens NOTIFY changed)
    Q_PROPERTY(bool hasMemory READ hasMemory NOTIFY changed)
    Q_PROPERTY(bool scientific READ scientific WRITE setScientific NOTIFY changed)
    Q_PROPERTY(bool degrees READ degrees WRITE setDegrees NOTIFY changed)
    // finished calculations, the latest first: [{expression, result}]
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QString groupSeparator READ groupSeparator WRITE setGroupSeparator NOTIFY changed)
    Q_PROPERTY(QString decimalPoint READ decimalPoint WRITE setDecimalPoint NOTIFY changed)

public:
    static constexpr int BasicDigits = 9;
    static constexpr int ScientificDigits = 15;
    static constexpr int HistoryLength = 100;

    explicit CalcEngine(QObject *parent = nullptr);

    QString display() const;
    QString expression() const;
    bool canBackspace() const;
    QString activeOperator() const;
    bool error() const { return m_error; }
    int openParens() const { return int(m_frames.size()) - 1; }
    bool hasMemory() const { return !m_memory.isZero(); }
    bool scientific() const { return m_digits == ScientificDigits; }
    void setScientific(bool on);
    bool degrees() const { return m_degrees; }
    void setDegrees(bool on);
    QVariantList history() const { return m_history; }
    Q_INVOKABLE void useResult(int row);      // an earlier result becomes the entry
    Q_INVOKABLE void clearHistory();
    QString groupSeparator() const { return m_group; }
    void setGroupSeparator(const QString &s);
    QString decimalPoint() const { return m_point; }
    void setDecimalPoint(const QString &s);

    // Display formatting of a value (exposed for tests): grouping, digit limit, exponent beyond.
    QString format(const Num &v) const;
    QString format(double v) const { return format(Num::fromDouble(v)); }

    // for the switch to Programmer and back: whole numbers only
    Q_INVOKABLE QString wholeValue() const;   // "" when it isn't one
    Q_INVOKABLE void takeValue(const QString &plain);
    // for Convert: the number on display, unrounded, and one from outside in its place
    Num currentValue() const { return m_error ? Num::error() : current(); }
    void take(const Num &v);

public Q_SLOTS:
    void digit(int d);
    void point();
    void op(const QString &o);   // "+", "-", "*", "/" (also accepts x, ×, ÷, −), "^", "root", "logy", "ypow"
    // the keys that work on the entry: sq cube inv sqrt cbrt exp exp10 exp2 ln log10 log2 fact sin cos tan asin acos atan
    // sinh cosh tanh asinh acosh atanh; and those that enter a number: pi e rand
    void fn(const QString &name);
    void openParen();
    void closeParen();
    void ee();                   // the digits that follow are the exponent of ten
    void memoryClear();
    void memoryAdd();
    void memorySubtract();
    void memoryRecall();
    void equals();
    void percent();
    void negate();
    void backspace();
    void clearEntry();
    void allClear();
    void escape();
    void deleteOrClear();   // the top-left key: Delete while typing, else AC
    // Feed a key sequence: digits . + - * / ^ ( ) = % n(egate) c(lear entry) a(ll clear) b(ackspace) e(sc) and, in brackets,
    // the other keys: [sin] [pi] [ee] [m+] [root]. Spaces ignored.
    void input(const QString &keys);
    // Clipboard text: the displayed value without grouping. paste() returns false if the text isn't a number.
    QString copyText() const;
    bool paste(const QString &text);
    void copyToClipboard() const;
    bool pasteFromClipboard();

Q_SIGNALS:
    void changed();
    void historyChanged();

private:
    enum class State { None, Typing, Value };
    struct Frame {            // one level of parentheses
        QList<Num> vals;
        QStringList ops;
        QStringList typed;    // what has been entered up to the last operator: "2", "+", "3", "×"
    };
    Frame &frame() { return m_frames.last(); }
    const Frame &frame() const { return m_frames.last(); }
    void note(const QString &expression);     // with the result that is on display now
    Num current() const;
    QString operandText() const;
    void setValue(const Num &v, const QString &label = {});
    void pushOperator(const Num &x, const QString &o);
    bool reduceTop();
    bool closeFrame();
    void multiplyIfOperand();
    void fail();
    void reset();
    QString group(const QString &plain) const;
    QString exponent(const Num &v) const;
    static int precedence(const QString &o);
    static Num apply(const Num &a, const QString &o, const Num &b);
    static int digitCount(const QString &s);

    QList<Frame> m_frames{Frame{}};
    State m_state = State::None;
    QString m_text;          // typed entry, '.' as the decimal point, 'e' before an exponent
    Num m_value;             // State::Value
    QString m_label;         // ... and how it came about ("sin(30°)"), "" = the number itself
    Num m_shown;             // State::None: the running value on display
    bool m_error = false;
    bool m_closed = false;   // the value is a closed parenthesis or a constant: a number after it multiplies
    bool m_finished = false; // the value is what = gave: the next number starts over
    bool m_hasRepeat = false;
    QString m_repeatOp;
    Num m_repeatOperand;
    Num m_memory;
    int m_digits = BasicDigits;
    bool m_degrees = true;
    QVariantList m_history;
    QList<Num> m_results;    // the unrounded results of m_history
    QString m_group = QStringLiteral(",");
    QString m_point = QStringLiteral(".");
};
