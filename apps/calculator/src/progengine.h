// The Programmer calculator: 64-bit whole numbers, shown in base 8, 10 or 16 with all their bits. Pure logic, no UI
// (tests/tst_progengine.cpp).
//
// - Decimal shows two's complement: 5 - 7 is -2 and so is FFFF FFFF FFFF FFFE. Results wrap round at 64 bits.
// - / cuts towards zero; dividing by zero shows "Error".
// - Binding, tightest first: x /, + -, shifts by y, AND, XOR, OR and NOR. = repeats the last operation.
// - << and >> move by one bit and shift zeros in; X<<Y and X>>Y take the number of bits, 64 or more leaves 0.
// - RoL and RoR turn the 64 bits by one. "byte flip" swaps the two bytes in each 16 bits, "word flip" the two 16-bit words in
//   each 32 bits.
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class ProgEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString display READ display NOTIFY changed)
    Q_PROPERTY(QString expression READ expression NOTIFY changed)
    Q_PROPERTY(int base READ base WRITE setBase NOTIFY changed)
    Q_PROPERTY(QString bits READ bits NOTIFY changed)            // 64 characters, the highest bit first
    Q_PROPERTY(QString character READ character NOTIFY changed)  // what the value is as text, "" = nothing to show
    Q_PROPERTY(bool unicode READ unicode WRITE setUnicode NOTIFY changed)   // else ASCII
    Q_PROPERTY(bool canBackspace READ canBackspace NOTIFY changed)
    Q_PROPERTY(QString activeOperator READ activeOperator NOTIFY changed)
    Q_PROPERTY(bool error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QString groupSeparator READ groupSeparator WRITE setGroupSeparator NOTIFY changed)

public:
    static constexpr int HistoryLength = 100;
    using QObject::QObject;

    QString display() const;
    QString expression() const { return m_typed.join(u' ').right(300); }   // the end of a very long one
    int base() const { return m_base; }
    void setBase(int b);
    QString bits() const;
    QString character() const;
    bool unicode() const { return m_unicode; }
    void setUnicode(bool on);
    bool canBackspace() const { return !m_error && m_typing && m_x != 0; }
    QString activeOperator() const { return !m_error && m_waiting ? m_ops.last() : QString(); }
    bool error() const { return m_error; }
    QVariantList history() const { return m_history; }
    QString groupSeparator() const { return m_group; }
    void setGroupSeparator(const QString &s);
    quint64 value() const { return m_x; }
    QString format(quint64 v) const;
    Q_INVOKABLE bool digitWorks(const QString &d) const;   // 8 in octal doesn't
    Q_INVOKABLE void useResult(int row);
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE QString wholeValue() const { return m_error ? QString() : QString::number(qint64(m_x)); }
    Q_INVOKABLE void takeValue(const QString &plain);      // "" or out of range: 0

public Q_SLOTS:
    void digit(const QString &d);    // "0".."9", "A".."F", "00", "FF"
    void op(const QString &o);       // + - * / and or xor nor shl shr
    void fn(const QString &name);    // shl1 shr1 rol ror ones twos byteflip wordflip
    void toggleBit(int bit);         // 0 = the lowest
    void equals();
    void negate() { fn(QStringLiteral("twos")); }
    void backspace();
    void clearEntry();
    void allClear();
    void escape();
    void deleteOrClear() { canBackspace() ? backspace() : allClear(); }
    // digits 0-9 A-F, + - * / & | ^ = , [shl] [ones] ..., c(lear) a(ll clear) b(ackspace)
    void input(const QString &keys);
    QString copyText() const;
    bool paste(const QString &text);
    void copyToClipboard() const;
    bool pasteFromClipboard();

Q_SIGNALS:
    void changed();
    void historyChanged();

private:
    static int precedence(const QString &o);
    bool apply(quint64 &a, const QString &o, quint64 b) const;   // false: division by zero
    bool reduce(int above);
    void setValue(quint64 v);
    void fail();
    void reset();
    void note(const QString &expression);

    quint64 m_x = 0;            // on display
    int m_base = 10;
    bool m_typing = false;
    bool m_waiting = false;     // an operator waits for its right side
    bool m_error = false;
    bool m_unicode = false;
    QList<quint64> m_vals;
    QStringList m_ops;
    QStringList m_typed;
    QString m_repeatOp;
    quint64 m_repeatOperand = 0;
    QVariantList m_history;
    QList<quint64> m_results;
    QString m_group = QStringLiteral(",");
};
