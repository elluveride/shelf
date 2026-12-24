// Calculator engine (macOS 27 Calculator, Basic mode). Pure logic, no UI: the QML keypad and the keyboard both
// drive these slots, and tests/tst_calcengine.cpp pins the behaviour down.
//
// Behaviour (what macOS/iOS Basic mode does):
// - Precedence: x and / bind tighter than + and -. Pressing an operator evaluates everything it can, so the display
//   shows the running value (2 + 3 x shows 3, 2 x 3 + shows 6, 2 + 3 x 4 + shows 14).
// - Pressing another operator right after one replaces it (2 + x 3 = 6).
// - = repeats the last operation (2 + 3 = = = gives 5, 8, 11); "5 x =" squares; a new entry after = with no
//   operator applies the repeat to it (2 + 3 = then 10 = gives 13).
// - %: after + or - it is a percentage of the left operand (200 + 10 % shows 20, = gives 220); otherwise x / 100.
// - +/- negates the entry (or the result); right after an operator it starts a "-0" entry.
// - The top-left key is Delete (backspace) while there's a typed entry, else AC (all clear). C clears the entry
//   only, keeping the pending calculation (5 + 3 C 2 = gives 7). Esc = C, then AC.
// - At most 9 digits can be typed. Results show at most 9 digits with digit grouping; beyond that (|x| >= 1e9 or
//   0 < |x| < 1e-8) they switch to exponent notation (1.234568e9). Division by zero shows "Error".
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class CalcEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString display READ display NOTIFY changed)
    Q_PROPERTY(bool canBackspace READ canBackspace NOTIFY changed)
    Q_PROPERTY(QString activeOperator READ activeOperator NOTIFY changed)
    Q_PROPERTY(bool error READ error NOTIFY changed)
    // finished calculations, the latest first: [{expression, result}]
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QString groupSeparator READ groupSeparator WRITE setGroupSeparator NOTIFY changed)
    Q_PROPERTY(QString decimalPoint READ decimalPoint WRITE setDecimalPoint NOTIFY changed)

public:
    static constexpr int MaxDigits = 9;

    explicit CalcEngine(QObject *parent = nullptr);

    QString display() const;
    bool canBackspace() const;
    QString activeOperator() const;
    bool error() const { return m_error; }
    QVariantList history() const { return m_history; }
    Q_INVOKABLE void useResult(int row);      // an earlier result becomes the entry
    Q_INVOKABLE void clearHistory();
    QString groupSeparator() const { return m_group; }
    void setGroupSeparator(const QString &s);
    QString decimalPoint() const { return m_point; }
    void setDecimalPoint(const QString &s);

    // Display formatting of a value (exposed for tests): grouping, 9-digit limit, exponent beyond.
    QString format(double v) const;

public Q_SLOTS:
    void digit(int d);
    void point();
    void op(const QString &o);   // "+", "-", "*", "/" (also accepts x, ×, ÷, −)
    void equals();
    void percent();
    void negate();
    void backspace();
    void clearEntry();
    void allClear();
    void escape();
    void deleteOrClear();   // the top-left key: Delete while typing, else AC
    // Feed a key sequence: digits . + - * / = % n(egate) c(lear entry) a(ll clear) b(ackspace) e(sc). Spaces ignored.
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
    void note(const QString &expression);     // with the result that is on display now
    enum class State { None, Typing, Value };
    double current() const;
    void setValue(double v);
    void pushOperator(double x, QChar o);
    bool reduceTop();
    void fail();
    QString group(const QString &plain) const;
    QString exponent(double v) const;
    static int precedence(QChar o);
    static double apply(double a, QChar o, double b);
    static int digitCount(const QString &s);

    QList<double> m_vals;
    QList<QChar> m_ops;
    State m_state = State::None;
    QString m_text;          // typed entry, '.' as the decimal point
    double m_value = 0;      // State::Value
    double m_shown = 0;      // State::None: the running value on display
    bool m_error = false;
    bool m_hasRepeat = false;
    QChar m_repeatOp;
    double m_repeatOperand = 0;
    QString m_typed;         // what has been entered up to the last operator: "2 + 3 \u00d7 "
    QVariantList m_history;
    QString m_group = QStringLiteral(",");
    QString m_point = QStringLiteral(".");
};
