#include "calcengine.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QRandomGenerator>
#include <QRegularExpression>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

CalcEngine::CalcEngine(QObject *parent)
    : QObject(parent)
{
}

// ---------------------------------------------------------------- formatting

int CalcEngine::digitCount(const QString &s)
{
    int n = 0;
    for (QChar c : s) {
        if (c == u'e')
            break;
        n += c.isDigit();
    }
    return n;
}

QString CalcEngine::group(const QString &plain) const
{
    // plain: [-]digits[.digits][e[-]digits]  ->  grouped integer part, locale decimal point
    QString sign, intPart = plain, frac, exp;
    bool hasPoint = false;
    if (const auto e = intPart.indexOf(u'e'); e >= 0) {
        exp = intPart.mid(e);
        if (!exp.back().isDigit())
            exp += u'0';
        intPart.truncate(e);
    }
    if (intPart.startsWith(u'-')) {
        sign = u"-"_s;
        intPart.remove(0, 1);
    }
    if (const auto dot = intPart.indexOf(u'.'); dot >= 0) {
        hasPoint = true;
        frac = intPart.mid(dot + 1);
        intPart.truncate(dot);
    }
    QString out;
    for (int i = 0; i < intPart.size(); ++i) {
        if (i > 0 && (intPart.size() - i) % 3 == 0)
            out += m_group;
        out += intPart[i];
    }
    return sign + out + (hasPoint ? m_point + frac : QString()) + exp;
}

static QString trimmed(QString s)   // "1.500" -> "1.5", "2.000" -> "2"
{
    if (s.contains(u'.')) {
        while (s.endsWith(u'0'))
            s.chop(1);
        if (s.endsWith(u'.'))
            s.chop(1);
    }
    return s;
}

QString CalcEngine::exponent(const Num &v) const
{
    int e = v.exponent10();
    for (int attempt = 0; attempt < 2; ++attempt) {
        const int sig = std::max<int>(1, m_digits - 1 - int(QString::number(std::abs(e)).size()));   // mantissa + exponent digits fit
        const QString m = v.scaled10(-e).fixed(sig - 1);
        if (m.section(u'.', 0, 0).size() > 1) {   // 9.99999 rounded up to 10
            ++e;
            continue;
        }
        return (v.sign() < 0 ? u"-"_s : QString()) + trimmed(m).replace(u'.', m_point) + u'e' + QString::number(e);
    }
    return u"Error"_s;
}

QString CalcEngine::format(const Num &v) const
{
    if (!v.ok())
        return u"Error"_s;
    if (v.isZero())
        return u"0"_s;
    const int e = v.exponent10();
    if (e >= m_digits || e < 1 - m_digits)
        return exponent(v);
    const QString s = v.fixed(m_digits - std::max(1, e + 1));
    if (s.section(u'.', 0, 0).size() > m_digits)   // 999999999.7 rounds up to ten digits
        return exponent(v);
    return group((v.sign() < 0 ? u"-"_s : QString()) + trimmed(s));
}

QString CalcEngine::display() const
{
    if (m_error)
        return u"Error"_s;
    switch (m_state) {
    case State::Typing:
        return group(m_text);
    case State::Value:
        return format(m_value);
    case State::None:
        break;
    }
    return format(m_shown);
}

// The end of a very long calculation: a key held down made it thousands of characters, laid out again with every press
static QString shortened(const QString &s)
{
    constexpr int Most = 300;
    return s.size() > Most ? u"\u2026"_s + s.right(Most) : s;
}

QString CalcEngine::expression() const
{
    if (m_error)
        return {};
    QStringList parts;
    for (const Frame &f : m_frames)
        parts << (f.typed.join(u' ') + (&f == &m_frames.last() ? QString() : (f.typed.isEmpty() ? u"("_s : u" ("_s)));
    QString s = parts.join(QString());
    if (m_state == State::Value && !m_label.isEmpty())
        s += (s.isEmpty() || s.endsWith(u'(') ? QString() : u" "_s) + m_label;
    return shortened(s);
}

bool CalcEngine::canBackspace() const
{
    return !m_error && m_state == State::Typing && m_text != u"0" && m_text != u"-0";
}

QString CalcEngine::activeOperator() const
{
    return !m_error && m_state == State::None && !frame().ops.isEmpty() ? frame().ops.last() : QString();
}

void CalcEngine::setGroupSeparator(const QString &s)
{
    if (s != m_group) {
        m_group = s;
        Q_EMIT changed();
    }
}

void CalcEngine::setDecimalPoint(const QString &s)
{
    if (!s.isEmpty() && s != m_point) {
        m_point = s;
        Q_EMIT changed();
    }
}

void CalcEngine::setScientific(bool on)
{
    if (on == scientific())
        return;
    if (m_state == State::Typing && !on && (digitCount(m_text) > BasicDigits || m_text.contains(u'e')))
        setValue(current());   // longer than Basic lets one type: a value, unrounded
    m_digits = on ? ScientificDigits : BasicDigits;
    Q_EMIT changed();
}

void CalcEngine::setDegrees(bool on)
{
    if (on != m_degrees) {
        m_degrees = on;
        Q_EMIT changed();
    }
}

// ---------------------------------------------------------------- arithmetic

int CalcEngine::precedence(const QString &o)
{
    return o == u"+" || o == u"-" ? 1 : o == u"*" || o == u"/" ? 2 : 3;
}

Num CalcEngine::apply(const Num &a, const QString &o, const Num &b)
{
    if (o == u"+") return a + b;
    if (o == u"-") return a - b;
    if (o == u"*") return a * b;
    if (o == u"/") return a / b;
    if (o == u"^") return Num::pow(a, b);
    if (o == u"ypow") return Num::pow(b, a);
    if (o == u"root") return Num::root(a, b);
    if (o == u"logy") return Num::logBase(a, b);
    return Num::error();
}

Num CalcEngine::current() const
{
    switch (m_state) {
    case State::Typing: {
        QString s = m_text;
        while (s.endsWith(u'-') || s.endsWith(u'e'))   // an exponent nobody typed yet
            s.chop(1);
        return Num::parse(s);
    }
    case State::Value: return m_value;
    case State::None: break;
    }
    return m_shown;
}

QString CalcEngine::operandText() const
{
    return m_state == State::Value && !m_label.isEmpty() ? m_label : format(current());
}

void CalcEngine::reset()
{
    m_frames = {Frame{}};
    m_state = State::None;
    m_text.clear();
    m_label.clear();
    m_value = m_shown = Num();
    m_closed = m_finished = m_hasRepeat = m_error = false;
}

void CalcEngine::fail()
{
    reset();
    m_error = true;
}

void CalcEngine::setValue(const Num &v, const QString &label)
{
    if (!v.ok()) {
        fail();
        return;
    }
    m_state = State::Value;
    m_value = v;
    m_label = label.size() > 300 ? QString() : label;   // sin(sin(sin(...: from here on the number itself
    m_closed = m_finished = false;
}

bool CalcEngine::reduceTop()
{
    Frame &f = frame();
    const Num b = f.vals.takeLast();
    const Num a = f.vals.takeLast();
    const Num r = apply(a, f.ops.takeLast(), b);
    if (!r.ok()) {
        fail();
        return false;
    }
    f.vals.append(r);
    return true;
}

void CalcEngine::pushOperator(const Num &x, const QString &o)
{
    if (!x.ok()) {
        fail();
        return;
    }
    Frame &f = frame();
    f.vals.append(x);
    while (!f.ops.isEmpty() && (precedence(f.ops.last()) > precedence(o) || (precedence(f.ops.last()) == precedence(o) && o != u"^")))
        if (!reduceTop())
            return;
    f.ops.append(o);
    m_shown = f.vals.last();
    m_state = State::None;
    m_label.clear();
    m_closed = m_finished = false;
}

// ---------------------------------------------------------------- keys

// 2 ( and ) 2 and 2 pi multiply; a finished result is replaced instead, as when typing a digit after it
void CalcEngine::multiplyIfOperand()
{
    if (m_state == State::None || m_finished || (m_state == State::Typing && current().isZero()))
        return;
    frame().typed << operandText() << u"\u00d7"_s;
    pushOperator(current(), u"*"_s);
}

void CalcEngine::digit(int d)
{
    if (d < 0 || d > 9)
        return;
    if (m_error)
        reset();
    if (m_closed)
        multiplyIfOperand();
    const QChar c = QChar(u'0' + d);
    if (m_state != State::Typing) {
        m_state = State::Typing;
        m_text = c;
        m_finished = false;
    } else if (const auto e = m_text.indexOf(u'e'); e >= 0) {
        QString exp = m_text.mid(e + 1);
        const bool minus = exp.startsWith(u'-');
        if (minus)
            exp.remove(0, 1);
        exp = exp == u"0" ? QString(c) : exp.size() < 3 ? exp + c : exp;
        m_text = m_text.left(e + 1) + (minus ? u"-"_s : QString()) + exp;
    } else if (m_text == u"0") {
        m_text = c;
    } else if (m_text == u"-0") {
        m_text = u"-"_s + c;
    } else if (digitCount(m_text) < m_digits) {
        m_text += c;
    }
    Q_EMIT changed();
}

void CalcEngine::point()
{
    if (m_error)
        reset();
    if (m_closed)
        multiplyIfOperand();
    if (m_state != State::Typing) {
        m_state = State::Typing;
        m_text = u"0."_s;
        m_finished = false;
    } else if (!m_text.contains(u'.') && !m_text.contains(u'e') && digitCount(m_text) < m_digits) {
        m_text += u'.';
    }
    Q_EMIT changed();
}

void CalcEngine::ee()
{
    if (m_error)
        return;
    if (m_state == State::Typing) {
        if (!m_text.contains(u'e'))
            m_text += u'e';
    } else if (m_state == State::None && frame().ops.isEmpty()) {
        m_state = State::Typing;
        m_text = u"1e"_s;
    } else if (m_state == State::Value && !m_closed) {
        // a result goes on as a typed number when it can be written down
        const QString plain = copyText().replace(m_point, u"."_s);
        if (!plain.contains(u'e') && Num::parse(plain) == m_value) {
            m_state = State::Typing;
            m_text = plain + u'e';
            m_finished = false;
        }
    }
    Q_EMIT changed();
}

static QString sign(const QString &o)
{
    static const QHash<QString, QString> shown{{u"*"_s, u"\u00d7"_s}, {u"/"_s, u"\u00f7"_s}, {u"-"_s, u"\u2212"_s},
                                               {u"root"_s, u"\u02b8\u221a"_s}, {u"logy"_s, u"log\u1d67"_s}, {u"ypow"_s, u"y\u02e3"_s}};
    return shown.value(o, o);
}

void CalcEngine::note(const QString &expression)
{
    m_history.prepend(QVariantMap{{u"expression"_s, shortened(expression)}, {u"result"_s, display()}});
    m_results.prepend(m_value);
    while (m_history.size() > HistoryLength) {
        m_history.removeLast();
        m_results.removeLast();
    }
    Q_EMIT historyChanged();
}

void CalcEngine::useResult(int row)
{
    if (row < 0 || row >= m_results.size())
        return;
    if (m_error)
        reset();
    setValue(m_results.at(row));
    Q_EMIT changed();
}

void CalcEngine::clearHistory()
{
    m_history.clear();
    m_results.clear();
    Q_EMIT historyChanged();
}

QString CalcEngine::wholeValue() const
{
    const Num v = current();
    return !m_error && v.isInteger() ? (v.sign() < 0 ? u"-"_s : QString()) + v.fixed(0) : QString();
}

void CalcEngine::takeValue(const QString &plain)
{
    take(Num::parse(plain));
}

void CalcEngine::take(const Num &v)
{
    if (!v.ok())
        return;
    reset();
    if (!v.isZero())
        setValue(v);
    Q_EMIT changed();
}

void CalcEngine::op(const QString &o)
{
    if (m_error || o.isEmpty())
        return;
    static const QHash<QString, QString> other{{u"x"_s, u"*"_s}, {u"X"_s, u"*"_s}, {u"\u00d7"_s, u"*"_s}, {u"\u00f7"_s, u"/"_s}, {u"\u2212"_s, u"-"_s}};
    const QString c = other.value(o, o);
    static const QStringList known{u"+"_s, u"-"_s, u"*"_s, u"/"_s, u"^"_s, u"root"_s, u"logy"_s, u"ypow"_s};
    if (!known.contains(c))
        return;
    m_hasRepeat = false;
    Frame &f = frame();
    if (m_state == State::None && !f.ops.isEmpty()) {   // operator right after an operator: replace it
        f.typed.last() = sign(c);
        f.ops.removeLast();
        const Num x = f.vals.takeLast();
        pushOperator(x, c);
    } else {
        f.typed << operandText() << sign(c);
        pushOperator(current(), c);
    }
    Q_EMIT changed();
}

void CalcEngine::openParen()
{
    if (m_error)
        reset();
    if (m_frames.size() > 50)
        return;
    multiplyIfOperand();
    if (m_error) {   // the number before it was out of range
        Q_EMIT changed();
        return;
    }
    m_frames.append(Frame{});
    m_state = State::None;
    m_shown = Num();
    m_finished = m_hasRepeat = false;
    Q_EMIT changed();
}

// the innermost parenthesis becomes a value
bool CalcEngine::closeFrame()
{
    Frame &f = frame();
    const bool open = m_state == State::None && !f.ops.isEmpty();   // "(5 +)" works like "5 + ="
    const Num x = open ? f.vals.last() : current();
    const QString text = (f.typed + QStringList{open ? format(x) : operandText()}).join(u' ');
    if (!x.ok()) {
        fail();
        return false;
    }
    f.vals.append(x);
    while (!f.ops.isEmpty())
        if (!reduceTop())
            return false;
    const Num r = frame().vals.last();
    m_frames.removeLast();
    setValue(r, u"("_s + text + u")"_s);
    m_closed = true;
    return !m_error;
}

void CalcEngine::closeParen()
{
    if (m_error || m_frames.size() < 2)
        return;
    closeFrame();
    Q_EMIT changed();
}

void CalcEngine::equals()
{
    if (m_error)
        return;
    while (m_frames.size() > 1)
        if (!closeFrame()) {
            Q_EMIT changed();
            return;
        }
    Frame &f = frame();
    if (!f.ops.isEmpty()) {
        const bool open = m_state == State::None;
        const Num x = open ? f.vals.last() : current();
        m_repeatOp = f.ops.last();
        m_repeatOperand = x;
        m_hasRepeat = true;
        const QString expression = (std::exchange(f.typed, {}) + QStringList{open ? format(x) : operandText()}).join(u' ');
        if (!x.ok()) {
            fail();
            Q_EMIT changed();
            return;
        }
        f.vals.append(x);
        while (!f.ops.isEmpty())
            if (!reduceTop()) {
                Q_EMIT changed();
                return;
            }
        const Num r = f.vals.takeLast();
        f.vals.clear();
        setValue(r);
        note(expression);
    } else if (m_hasRepeat) {
        const QString expression = operandText() + u' ' + sign(m_repeatOp) + u' ' + format(m_repeatOperand);
        setValue(apply(current(), m_repeatOp, m_repeatOperand));
        if (!m_error)
            note(expression);
    } else if (m_state == State::Value && !m_label.isEmpty()) {   // sin(30) = , (2 + 3) =
        QString expression = m_label;
        if (expression.startsWith(u'(') && expression.endsWith(u')') && expression.count(u'(') == 1)
            expression = expression.mid(1, expression.size() - 2);
        setValue(m_value);
        note(expression);
    } else if (m_state == State::Typing) {
        setValue(current());   // "5." -> 5
    }
    m_finished = m_state == State::Value;
    Q_EMIT changed();
}

void CalcEngine::percent()
{
    if (m_error)
        return;
    Num x = current();
    const Frame &f = frame();
    if (!f.ops.isEmpty() && (f.ops.last() == u"+" || f.ops.last() == u"-"))
        x = f.vals.last() * x / Num(100);
    else
        x = x / Num(100);
    setValue(x);
    Q_EMIT changed();
}

void CalcEngine::fn(const QString &name)
{
    if (name == u"pi" || name == u"e" || name == u"rand") {
        if (m_error)
            reset();
        multiplyIfOperand();
        m_hasRepeat = false;
        if (!m_error) {
            if (name == u"rand") {
                setValue(Num(long(QRandomGenerator::global()->bounded(quint64(1000000000000000)))) / Num(1000000000000000));
            } else {
                setValue(name == u"pi" ? Num::pi() : Num::e(), name == u"pi" ? u"\u03c0"_s : name);
                m_closed = true;
            }
        }
        Q_EMIT changed();
        return;
    }
    if (m_error)
        return;
    const Num x = current();
    const QString t = operandText();
    const bool plain = !t.contains(u' ') && !t.startsWith(u'-');
    const QString in = t.startsWith(u'(') && t.endsWith(u')') && t.count(u'(') == 1 ? t : u"("_s + t + u")"_s;   // sin(30)
    const QString base = plain || t == in ? t : in;                                                              // 5², (−5)²
    Num r;
    QString label;
    if (name == u"sq") r = x * x, label = base + u"\u00b2"_s;
    else if (name == u"cube") r = x * x * x, label = base + u"\u00b3"_s;
    else if (name == u"inv") r = Num(1) / x, label = base + u"\u207b\u00b9"_s;
    else if (name == u"sqrt") r = x.sign() < 0 ? Num::error() : Num::pow(x, Num(1) / Num(2)), label = u"\u221a"_s + in;
    else if (name == u"cbrt") r = x.sign() < 0 ? -Num::root(-x, Num(3)) : Num::root(x, Num(3)), label = u"\u221b"_s + in;
    else if (name == u"exp") r = x == Num(1) ? Num::e() : Num::pow(Num::e(), x), label = u"e^"_s + in;
    else if (name == u"exp10") r = Num::pow(Num(10), x), label = u"10^"_s + in;
    else if (name == u"exp2") r = Num::pow(Num(2), x), label = u"2^"_s + in;
    else if (name == u"ln") r = Num::ln(x), label = u"ln"_s + in;
    else if (name == u"log10") r = Num::logBase(x, Num(10)), label = u"log\u2081\u2080"_s + in;
    else if (name == u"log2") r = Num::logBase(x, Num(2)), label = u"log\u2082"_s + in;
    else if (name == u"fact") r = Num::factorial(x), label = base + u'!';
    else {
        static const QStringList trig{u"sin"_s, u"cos"_s, u"tan"_s, u"asin"_s, u"acos"_s, u"atan"_s,
                                      u"sinh"_s, u"cosh"_s, u"tanh"_s, u"asinh"_s, u"acosh"_s, u"atanh"_s};
        const auto i = trig.indexOf(name);
        if (i < 0)
            return;
        r = Num::trig(name, x, m_degrees);
        QString arg = in;
        if (m_degrees && i < 3)   // the angle's unit shows
            arg.insert(arg.size() - 1, u'\u00b0');
        label = (name.startsWith(u'a') ? name.mid(1) + u"\u207b\u00b9"_s : name) + arg;
    }
    m_hasRepeat = false;
    setValue(r, label);
    Q_EMIT changed();
}

void CalcEngine::memoryClear()
{
    m_memory = Num();
    Q_EMIT changed();
}

void CalcEngine::memoryAdd()
{
    if (m_error)
        return;
    if (const Num r = m_memory + current(); r.ok())
        m_memory = r;
    if (m_state == State::Typing)   // the entry is over: the next digit starts another
        setValue(current());
    m_finished = m_state == State::Value;
    Q_EMIT changed();
}

void CalcEngine::memorySubtract()
{
    if (m_error)
        return;
    if (const Num r = m_memory - current(); r.ok())
        m_memory = r;
    if (m_state == State::Typing)   // the entry is over: the next digit starts another
        setValue(current());
    m_finished = m_state == State::Value;
    Q_EMIT changed();
}

void CalcEngine::memoryRecall()
{
    if (m_error)
        reset();
    if (m_closed)
        multiplyIfOperand();
    setValue(m_memory);
    Q_EMIT changed();
}

void CalcEngine::negate()
{
    if (m_error)
        return;
    switch (m_state) {
    case State::Typing: {
        const auto at = m_text.indexOf(u'e') + 1;   // 0 without an exponent
        if (m_text.mid(at, 1) == u"-")
            m_text.remove(at, 1);
        else
            m_text.insert(at, u'-');
        break;
    }
    case State::Value: {
        const bool closed = m_closed, finished = m_finished;
        setValue(-m_value, m_label.isEmpty() ? QString() : m_label.startsWith(u"-(") ? m_label.mid(2, m_label.size() - 3) : u"-("_s + m_label + u")"_s);
        m_closed = closed;
        m_finished = finished;
        break;
    }
    case State::None:
        m_state = State::Typing;
        m_text = u"-0"_s;
        break;
    }
    Q_EMIT changed();
}

void CalcEngine::backspace()
{
    if (m_error || m_state != State::Typing)
        return;
    m_text.chop(m_text.endsWith(u"e-") ? 2 : 1);
    if (m_text.isEmpty() || m_text == u"-")
        m_text = u"0"_s;
    Q_EMIT changed();
}

void CalcEngine::clearEntry()
{
    if (m_error) {
        allClear();
        return;
    }
    m_state = State::Typing;
    m_text = u"0"_s;
    m_closed = m_finished = false;
    Q_EMIT changed();
}

void CalcEngine::allClear()
{
    reset();
    Q_EMIT changed();
}

void CalcEngine::escape()
{
    if (!m_error && (canBackspace() || m_state == State::Value))
        clearEntry();
    else
        allClear();
}

void CalcEngine::deleteOrClear()
{
    if (canBackspace())
        backspace();
    else
        allClear();
}

void CalcEngine::input(const QString &keys)
{
    for (int i = 0; i < keys.size(); ++i) {
        const QChar c = keys[i];
        if (c == u'[') {
            const auto end = keys.indexOf(u']', i);
            const QString k = keys.mid(i + 1, end - i - 1);
            if (end < 0)
                return;
            i = int(end);
            if (k == u"ee") ee();
            else if (k == u"mc") memoryClear();
            else if (k == u"m+") memoryAdd();
            else if (k == u"m-") memorySubtract();
            else if (k == u"mr") memoryRecall();
            else if (k == u"root" || k == u"logy" || k == u"ypow") op(k);
            else fn(k);
        } else if (c.isDigit())
            digit(c.digitValue());
        else if (c == u'.' || c == u',')
            point();
        else if (c == u'=')
            equals();
        else if (c == u'(')
            openParen();
        else if (c == u')')
            closeParen();
        else if (c == u'%')
            percent();
        else if (c == u'n')
            negate();
        else if (c == u'c')
            clearEntry();
        else if (c == u'a')
            allClear();
        else if (c == u'b')
            backspace();
        else if (c == u'e')
            escape();
        else if (!c.isSpace())
            op(QString(c));
    }
}

// ---------------------------------------------------------------- clipboard

QString CalcEngine::copyText() const
{
    QString s = display();
    if (!m_group.isEmpty())
        s.remove(m_group);
    return s;
}

bool CalcEngine::paste(const QString &text)
{
    QString s = text.trimmed();
    s.remove(u' ');
    s.remove(QChar(0x00A0));
    s.remove(QChar(0x202F));
    s.replace(QChar(0x2212), u'-');
    if (!m_group.isEmpty() && m_group != m_point)
        s.remove(m_group);
    if (m_point != u".")
        s.replace(m_point, u"."_s);
    const Num v = Num::parse(s);
    if (!v.ok())
        return false;
    if (m_error)
        reset();
    if (m_closed)
        multiplyIfOperand();
    static const QRegularExpression plain(u"^-?\\d+(\\.\\d*)?$"_s);
    if (plain.match(s).hasMatch() && digitCount(s) <= m_digits) {
        // keep it as a typed entry (the user can keep typing), without leading zeros
        const QString minus = s.startsWith(u'-') ? u"-"_s : QString();
        QString body = minus.isEmpty() ? s : s.mid(1);
        while (body.size() > 1 && body.startsWith(u'0') && body[1] != u'.')
            body.remove(0, 1);
        m_state = State::Typing;
        m_text = minus + body;
        m_finished = false;
    } else {
        setValue(v);
    }
    Q_EMIT changed();
    return true;
}

void CalcEngine::copyToClipboard() const
{
    if (auto *cb = QGuiApplication::clipboard())
        cb->setText(copyText());
}

bool CalcEngine::pasteFromClipboard()
{
    auto *cb = QGuiApplication::clipboard();
    return cb && paste(cb->text());
}
