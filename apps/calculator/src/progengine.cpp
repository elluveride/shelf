#include "progengine.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHash>

#include <bit>
#include <limits>
#include <utility>

using namespace Qt::StringLiterals;

QString ProgEngine::format(quint64 v) const
{
    if (m_base == 16)
        return u"0x"_s + QString::number(v, 16).toUpper();
    if (m_base == 8)
        return QString::number(v, 8);
    QString s = QString::number(qint64(v));
    const int first = s.startsWith(u'-') ? 1 : 0;
    for (auto i = s.size() - 3; i > first; i -= 3)
        s.insert(i, m_group);
    return s;
}

QString ProgEngine::display() const
{
    return m_error ? u"Error"_s : format(m_x);
}

QString ProgEngine::bits() const
{
    return QString::number(m_error ? 0 : m_x, 2).rightJustified(64, u'0');
}

QString ProgEngine::character() const
{
    if (m_error || m_x == 0)
        return {};
    if (!m_unicode) {   // up to eight bytes, the highest first; anything unprintable is a dot
        QString s;
        for (int i = 56; i >= 0; i -= 8) {
            const uint b = uint(m_x >> i) & 0xff;
            if (b == 0 && s.isEmpty())
                continue;
            s += b >= 0x20 && b < 0x7f ? QChar(b) : QChar(u'.');
        }
        return s;
    }
    if (m_x > 0x10ffff || QChar::isSurrogate(char32_t(m_x)) || !QChar::isPrint(char32_t(m_x)))
        return {};
    const char32_t c = char32_t(m_x);
    return QString::fromUcs4(&c, 1);
}

void ProgEngine::setBase(int b)
{
    if ((b == 8 || b == 10 || b == 16) && b != m_base) {
        m_base = b;
        // what was typed goes on in the new base; the running text is shown in it from here
        Q_EMIT changed();
    }
}

void ProgEngine::setUnicode(bool on)
{
    if (on != m_unicode) {
        m_unicode = on;
        Q_EMIT changed();
    }
}

void ProgEngine::setGroupSeparator(const QString &s)
{
    if (s != m_group) {
        m_group = s;
        Q_EMIT changed();
    }
}

void ProgEngine::reset()
{
    m_x = 0;
    m_typing = m_waiting = m_error = false;
    m_vals.clear();
    m_ops.clear();
    m_typed.clear();
    m_repeatOp.clear();
}

void ProgEngine::fail()
{
    reset();
    m_error = true;
}

void ProgEngine::setValue(quint64 v)
{
    m_x = v;
    m_typing = m_waiting = false;
}

void ProgEngine::takeValue(const QString &plain)
{
    bool ok = false;
    const qint64 v = plain.toLongLong(&ok);
    reset();
    m_x = ok ? quint64(v) : 0;
    Q_EMIT changed();
}

bool ProgEngine::digitWorks(const QString &d) const
{
    if (d.isEmpty())
        return false;
    for (const QChar c : d) {
        bool ok = false;
        QString(c).toInt(&ok, m_base);
        if (!ok)
            return false;
    }
    return true;
}

void ProgEngine::digit(const QString &d)
{
    if (!digitWorks(d))
        return;
    if (m_error)
        reset();
    if (!m_typing) {
        m_typing = true;
        m_waiting = false;
        m_x = 0;
    }
    for (const QChar c : d) {
        const quint64 n = quint64(QString(c).toInt(nullptr, m_base));
        // a digit that doesn't fit any more is ignored, like in the other modes
        const quint64 limit = m_base == 10 ? quint64(std::numeric_limits<qint64>::max()) : std::numeric_limits<quint64>::max();
        if (m_x > (limit - n) / quint64(m_base))
            break;
        m_x = m_x * quint64(m_base) + n;
    }
    Q_EMIT changed();
}

int ProgEngine::precedence(const QString &o)
{
    static const QHash<QString, int> p{{u"*"_s, 6}, {u"/"_s, 6}, {u"+"_s, 5}, {u"-"_s, 5}, {u"shl"_s, 4}, {u"shr"_s, 4},
                                       {u"and"_s, 3}, {u"xor"_s, 2}, {u"or"_s, 1}, {u"nor"_s, 1}};
    return p.value(o);
}

static QString sign(const QString &o)
{
    static const QHash<QString, QString> s{{u"*"_s, u"\u00d7"_s}, {u"/"_s, u"\u00f7"_s}, {u"-"_s, u"\u2212"_s}, {u"shl"_s, u"<<"_s}, {u"shr"_s, u">>"_s}};
    return s.value(o, o.toUpper());
}

bool ProgEngine::apply(quint64 &a, const QString &o, quint64 b) const
{
    if (o == u"+") a += b;
    else if (o == u"-") a -= b;
    else if (o == u"*") a *= b;
    else if (o == u"and") a &= b;
    else if (o == u"or") a |= b;
    else if (o == u"xor") a ^= b;
    else if (o == u"nor") a = ~(a | b);
    else if (o == u"shl") a = b < 64 ? a << b : 0;
    else if (o == u"shr") a = b < 64 ? a >> b : 0;
    else if (o == u"/") {
        if (b == 0)
            return false;
        // the one quotient that doesn't fit (-2^63 / -1) wraps instead of trapping
        a = qint64(b) == -1 ? 0 - a : quint64(qint64(a) / qint64(b));
    }
    return true;
}

bool ProgEngine::reduce(int above)
{
    while (!m_ops.isEmpty() && precedence(m_ops.last()) >= above) {
        const quint64 b = m_vals.takeLast();
        if (!apply(m_vals.last(), m_ops.takeLast(), b)) {
            fail();
            return false;
        }
    }
    return true;
}

void ProgEngine::op(const QString &o)
{
    if (m_error || !precedence(o))
        return;
    m_repeatOp.clear();
    if (m_waiting) {   // replaces the operator before it
        m_ops.removeLast();
        m_typed.last() = sign(o);
    } else {
        m_typed << format(m_x) << sign(o);
        m_vals.append(m_x);
    }
    if (reduce(precedence(o))) {
        m_ops.append(o);
        m_x = m_vals.last();
        m_waiting = true;
        m_typing = false;
    }
    Q_EMIT changed();
}

void ProgEngine::note(const QString &expression)
{
    m_history.prepend(QVariantMap{{u"expression"_s, expression.right(300)}, {u"result"_s, display()}});
    m_results.prepend(m_x);
    while (m_history.size() > HistoryLength) {
        m_history.removeLast();
        m_results.removeLast();
    }
    Q_EMIT historyChanged();
}

void ProgEngine::equals()
{
    if (m_error)
        return;
    if (!m_ops.isEmpty()) {
        m_repeatOp = m_ops.last();
        m_repeatOperand = m_x;
        const QString expression = (std::exchange(m_typed, {}) << format(m_x)).join(u' ');
        m_vals.append(m_x);
        const QString repeat = m_repeatOp;
        if (reduce(0)) {
            setValue(m_vals.takeLast());
            m_repeatOp = repeat;
            note(expression);
        }
    } else if (!m_repeatOp.isEmpty()) {
        const QString expression = QStringList{format(m_x), sign(m_repeatOp), format(m_repeatOperand)}.join(u' ');
        quint64 v = m_x;
        if (apply(v, m_repeatOp, m_repeatOperand)) {
            setValue(v);
            note(expression);
        } else {
            fail();
        }
    } else {
        m_typing = false;
    }
    Q_EMIT changed();
}

void ProgEngine::fn(const QString &name)
{
    if (m_error)
        return;
    quint64 v = m_x;
    if (name == u"shl1") v <<= 1;
    else if (name == u"shr1") v >>= 1;
    else if (name == u"rol") v = std::rotl(v, 1);
    else if (name == u"ror") v = std::rotr(v, 1);
    else if (name == u"ones") v = ~v;
    else if (name == u"twos") v = 0 - v;
    else if (name == u"byteflip") v = (v & 0x00ff00ff00ff00ffULL) << 8 | (v >> 8 & 0x00ff00ff00ff00ffULL);
    else if (name == u"wordflip") v = (v & 0x0000ffff0000ffffULL) << 16 | (v >> 16 & 0x0000ffff0000ffffULL);
    else return;
    setValue(v);
    Q_EMIT changed();
}

void ProgEngine::toggleBit(int bit)
{
    if (bit < 0 || bit > 63)
        return;
    if (m_error)
        reset();
    setValue(m_x ^ (quint64(1) << bit));
    Q_EMIT changed();
}

void ProgEngine::backspace()
{
    if (m_error || !m_typing)
        return;
    m_x /= quint64(m_base);
    Q_EMIT changed();
}

void ProgEngine::clearEntry()
{
    if (m_error)
        reset();
    m_x = 0;
    m_typing = true;
    m_waiting = false;
    Q_EMIT changed();
}

void ProgEngine::allClear()
{
    reset();
    Q_EMIT changed();
}

void ProgEngine::escape()
{
    if (!m_error && !m_waiting && m_x != 0)
        clearEntry();
    else
        allClear();
}

void ProgEngine::useResult(int row)
{
    if (row < 0 || row >= m_results.size())
        return;
    if (m_error)
        reset();
    setValue(m_results.at(row));
    Q_EMIT changed();
}

void ProgEngine::clearHistory()
{
    m_history.clear();
    m_results.clear();
    Q_EMIT historyChanged();
}

void ProgEngine::input(const QString &keys)
{
    static const QHash<QChar, QString> ops{{u'&', u"and"_s}, {u'|', u"or"_s}, {u'^', u"xor"_s}, {u'<', u"shl"_s}, {u'>', u"shr"_s}};
    for (int i = 0; i < keys.size(); ++i) {
        const QChar c = keys[i];
        if (c == u'[') {
            const auto end = keys.indexOf(u']', i);
            if (end < 0)
                return;
            const QString k = keys.mid(i + 1, end - i - 1);
            i = int(end);
            precedence(k) ? op(k) : k == u"00" || k == u"FF" ? digit(k) : fn(k);
        } else if (c.isDigit() || (c >= u'A' && c <= u'F'))
            digit(QString(c));
        else if (c == u'=')
            equals();
        else if (c == u'c')
            clearEntry();
        else if (c == u'a')
            allClear();
        else if (c == u'b')
            backspace();
        else if (!c.isSpace())
            op(ops.value(c, QString(c)));
    }
}

QString ProgEngine::copyText() const
{
    QString s = display();
    if (m_base == 10 && !m_group.isEmpty())
        s.remove(m_group);
    return s;
}

bool ProgEngine::paste(const QString &text)
{
    QString s = text.trimmed();
    s.remove(u' ');
    s.remove(u'_');
    if (m_base == 10 && !m_group.isEmpty())
        s.remove(m_group);
    bool ok = false;
    quint64 v = 0;
    if (s.startsWith(u"0x", Qt::CaseInsensitive))
        v = s.mid(2).toULongLong(&ok, 16);
    else if (s.startsWith(u"0b", Qt::CaseInsensitive))
        v = s.mid(2).toULongLong(&ok, 2);
    else if (m_base == 10 && s.startsWith(u'-'))
        v = quint64(s.toLongLong(&ok, 10));
    else
        v = s.toULongLong(&ok, m_base);
    if (!ok)
        return false;
    if (m_error)
        reset();
    setValue(v);
    Q_EMIT changed();
    return true;
}

void ProgEngine::copyToClipboard() const
{
    if (auto *cb = QGuiApplication::clipboard())
        cb->setText(copyText());
}

bool ProgEngine::pasteFromClipboard()
{
    auto *cb = QGuiApplication::clipboard();
    return cb && paste(cb->text());
}
