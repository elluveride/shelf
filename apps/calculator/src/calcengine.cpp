#include "calcengine.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QRegularExpression>

#include <cmath>
#include <utility>

CalcEngine::CalcEngine(QObject *parent)
    : QObject(parent)
{
}

// ---------------------------------------------------------------- formatting

int CalcEngine::digitCount(const QString &s)
{
    int n = 0;
    for (QChar c : s)
        n += c.isDigit();
    return n;
}

QString CalcEngine::group(const QString &plain) const
{
    // plain: [-]digits[.digits]  ->  grouped integer part, locale decimal point
    QString sign, intPart = plain, frac;
    bool hasPoint = false;
    if (intPart.startsWith(u'-')) {
        sign = QStringLiteral("-");
        intPart.remove(0, 1);
    }
    if (const int dot = intPart.indexOf(u'.'); dot >= 0) {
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
    return sign + out + (hasPoint ? m_point + frac : QString());
}

QString CalcEngine::exponent(double v) const
{
    const double a = std::fabs(v);
    int e = int(std::floor(std::log10(a)));
    for (int attempt = 0; attempt < 3; ++attempt) {
        const int sig = MaxDigits - 1 - int(QString::number(std::abs(e)).size());   // mantissa + exponent digits <= 8
        const double mant = v / std::pow(10.0, e);
        QString m = QString::number(mant, 'f', std::max(0, sig - 1));
        const double back = std::fabs(m.toDouble());
        if (back >= 10.0) { ++e; continue; }
        if (back < 1.0) { --e; continue; }
        if (m.contains(u'.')) {
            while (m.endsWith(u'0'))
                m.chop(1);
            if (m.endsWith(u'.'))
                m.chop(1);
        }
        return m.replace(u'.', m_point) + u'e' + QString::number(e);
    }
    return QStringLiteral("Error");
}

QString CalcEngine::format(double v) const
{
    if (!std::isfinite(v))
        return QStringLiteral("Error");
    if (v == 0)
        return QStringLiteral("0");
    const double a = std::fabs(v);
    if (a >= 1e9 || a < 1e-8)
        return exponent(v);
    const int intDigits = a < 1 ? 1 : int(QString::number(std::floor(a), 'f', 0).size());
    QString s = QString::number(v, 'f', std::max(0, MaxDigits - intDigits));
    if (s.contains(u'.')) {
        while (s.endsWith(u'0'))
            s.chop(1);
        if (s.endsWith(u'.'))
            s.chop(1);
    }
    if (s == u"-0" || s == u"0")
        return exponent(v);   // can't happen above 1e-8, kept as a guard
    const QString intPart = s.section(u'.', 0, 0);
    if (digitCount(intPart) > MaxDigits)   // 999999999.7 rounds up to ten digits
        return exponent(v);
    return group(s);
}

QString CalcEngine::display() const
{
    if (m_error)
        return QStringLiteral("Error");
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

bool CalcEngine::canBackspace() const
{
    return !m_error && m_state == State::Typing && m_text != u"0" && m_text != u"-0";
}

QString CalcEngine::activeOperator() const
{
    return !m_error && m_state == State::None && !m_ops.isEmpty() ? QString(m_ops.last()) : QString();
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

// ---------------------------------------------------------------- arithmetic

int CalcEngine::precedence(QChar o)
{
    return o == u'*' || o == u'/' ? 2 : 1;
}

double CalcEngine::apply(double a, QChar o, double b)
{
    switch (o.unicode()) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': return b == 0 ? std::nan("") : a / b;
    }
    return std::nan("");
}

double CalcEngine::current() const
{
    switch (m_state) {
    case State::Typing: return m_text.toDouble();
    case State::Value: return m_value;
    case State::None: break;
    }
    return m_shown;
}

void CalcEngine::fail()
{
    m_vals.clear();
    m_ops.clear();
    m_typed.clear();
    m_hasRepeat = false;
    m_state = State::None;
    m_shown = 0;
    m_error = true;
}

void CalcEngine::setValue(double v)
{
    if (!std::isfinite(v)) {
        fail();
        return;
    }
    m_state = State::Value;
    m_value = v == 0 ? 0 : v;   // no "-0" results
}

bool CalcEngine::reduceTop()
{
    const double b = m_vals.takeLast();
    const double a = m_vals.takeLast();
    const double r = apply(a, m_ops.takeLast(), b);
    if (!std::isfinite(r)) {
        fail();
        return false;
    }
    m_vals.append(r);
    return true;
}

void CalcEngine::pushOperator(double x, QChar o)
{
    m_vals.append(x);
    while (!m_ops.isEmpty() && precedence(m_ops.last()) >= precedence(o))
        if (!reduceTop())
            return;
    m_ops.append(o);
    m_shown = m_vals.last();
    m_state = State::None;
}

// ---------------------------------------------------------------- keys

void CalcEngine::digit(int d)
{
    if (d < 0 || d > 9)
        return;
    if (m_error)
        allClear();
    const QChar c = QChar(u'0' + d);
    if (m_state != State::Typing) {
        m_state = State::Typing;
        m_text = c;
    } else if (m_text == u"0") {
        m_text = c;
    } else if (m_text == u"-0") {
        m_text = QStringLiteral("-") + c;
    } else if (digitCount(m_text) < MaxDigits) {
        m_text += c;
    }
    Q_EMIT changed();
}

void CalcEngine::point()
{
    if (m_error)
        allClear();
    if (m_state != State::Typing) {
        m_state = State::Typing;
        m_text = QStringLiteral("0.");
    } else if (!m_text.contains(u'.') && digitCount(m_text) < MaxDigits) {
        m_text += u'.';
    }
    Q_EMIT changed();
}

static QString sign(QChar o)
{
    return o == u'*' ? QStringLiteral("\u00d7") : o == u'/' ? QStringLiteral("\u00f7") : o == u'-' ? QStringLiteral("\u2212") : QString(o);
}

void CalcEngine::note(const QString &expression)
{
    m_history.prepend(QVariantMap{{QStringLiteral("expression"), expression}, {QStringLiteral("result"), display()}, {QStringLiteral("value"), m_value}});
    while (m_history.size() > 100)
        m_history.removeLast();
    Q_EMIT historyChanged();
}

void CalcEngine::useResult(int row)
{
    if (row < 0 || row >= m_history.size())
        return;
    if (m_error)
        allClear();
    setValue(m_history.at(row).toMap().value(QStringLiteral("value")).toDouble());
    Q_EMIT changed();
}

void CalcEngine::clearHistory()
{
    m_history.clear();
    Q_EMIT historyChanged();
}

void CalcEngine::op(const QString &o)
{
    if (m_error || o.isEmpty())
        return;
    QChar c = o[0];
    if (c == u'x' || c == u'X' || c == QChar(0x00D7))
        c = u'*';
    else if (c == QChar(0x00F7))
        c = u'/';
    else if (c == QChar(0x2212))
        c = u'-';
    if (c != u'+' && c != u'-' && c != u'*' && c != u'/')
        return;
    m_hasRepeat = false;
    if (m_state == State::None && !m_ops.isEmpty()) m_typed.chop(3);
    else m_typed += format(current());
    m_typed += u' ' + sign(c) + u' ';
    if (m_state == State::None && !m_ops.isEmpty()) {   // operator right after an operator: replace it
        m_ops.removeLast();
        const double x = m_vals.takeLast();
        pushOperator(x, c);
    } else {
        pushOperator(current(), c);
    }
    Q_EMIT changed();
}

void CalcEngine::equals()
{
    if (m_error)
        return;
    if (!m_ops.isEmpty()) {
        const double x = m_state == State::None ? m_vals.last() : current();
        m_repeatOp = m_ops.last();
        m_repeatOperand = x;
        m_hasRepeat = true;
        const QString expression = std::exchange(m_typed, {}) + format(x);
        m_vals.append(x);
        while (!m_ops.isEmpty())
            if (!reduceTop()) {
                Q_EMIT changed();
                return;
            }
        const double r = m_vals.takeLast();
        m_vals.clear();
        setValue(r);
        note(expression);
    } else if (m_hasRepeat) {
        const QString expression = format(current()) + u' ' + sign(m_repeatOp) + u' ' + format(m_repeatOperand);
        setValue(apply(current(), m_repeatOp, m_repeatOperand));
        if (!m_error)
            note(expression);
    } else if (m_state == State::Typing) {
        setValue(current());   // "5." -> 5
    }
    Q_EMIT changed();
}

void CalcEngine::percent()
{
    if (m_error)
        return;
    double x = current();
    if (!m_ops.isEmpty() && (m_ops.last() == u'+' || m_ops.last() == u'-'))
        x = m_vals.last() * x / 100.0;
    else
        x = x / 100.0;
    setValue(x);
    Q_EMIT changed();
}

void CalcEngine::negate()
{
    if (m_error)
        return;
    switch (m_state) {
    case State::Typing:
        if (m_text.startsWith(u'-'))
            m_text.remove(0, 1);
        else
            m_text.prepend(u'-');
        break;
    case State::Value:
        m_value = m_value == 0 ? 0 : -m_value;
        break;
    case State::None:
        m_state = State::Typing;
        m_text = QStringLiteral("-0");
        break;
    }
    Q_EMIT changed();
}

void CalcEngine::backspace()
{
    if (m_error || m_state != State::Typing)
        return;
    m_text.chop(1);
    if (m_text.isEmpty() || m_text == u"-")
        m_text = QStringLiteral("0");
    Q_EMIT changed();
}

void CalcEngine::clearEntry()
{
    if (m_error) {
        allClear();
        return;
    }
    m_state = State::Typing;
    m_text = QStringLiteral("0");
    Q_EMIT changed();
}

void CalcEngine::allClear()
{
    m_vals.clear();
    m_ops.clear();
    m_typed.clear();
    m_state = State::None;
    m_text.clear();
    m_value = m_shown = 0;
    m_error = false;
    m_hasRepeat = false;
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
    for (QChar c : keys) {
        if (c.isDigit())
            digit(c.digitValue());
        else if (c == u'.' || c == u',')
            point();
        else if (c == u'=')
            equals();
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
        s.replace(m_point, QStringLiteral("."));
    bool ok = false;
    const double v = s.toDouble(&ok);
    if (!ok || !std::isfinite(v))
        return false;
    if (m_error)
        allClear();
    static const QRegularExpression plain(QStringLiteral("^-?\\d+(\\.\\d*)?$"));
    if (plain.match(s).hasMatch() && digitCount(s) <= MaxDigits) {
        // keep it as a typed entry (the user can keep typing), without leading zeros
        QString sign = s.startsWith(u'-') ? QStringLiteral("-") : QString();
        QString body = sign.isEmpty() ? s : s.mid(1);
        while (body.size() > 1 && body.startsWith(u'0') && body[1] != u'.')
            body.remove(0, 1);
        m_state = State::Typing;
        m_text = sign + body;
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
