#include "textcodec.h"

#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTextDocument>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace TextCodec
{
namespace
{

// 0x80..0x9F of Windows-1252; 0 = not assigned
constexpr std::array<char16_t, 32> kCp1252{0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
                                           0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};

QStringConverter::Encoding qt(Encoding e)
{
    switch (e) {
    case Encoding::Utf16LE: return QStringConverter::Utf16LE;
    case Encoding::Utf16BE: return QStringConverter::Utf16BE;
    case Encoding::Utf32LE: return QStringConverter::Utf32LE;
    case Encoding::Utf32BE: return QStringConverter::Utf32BE;
    default: return QStringConverter::Utf8;
    }
}

QByteArray bom(Encoding e)
{
    switch (e) {
    case Encoding::Utf8: return QByteArrayLiteral("\xEF\xBB\xBF");
    case Encoding::Utf16LE: return QByteArrayLiteral("\xFF\xFE");
    case Encoding::Utf16BE: return QByteArrayLiteral("\xFE\xFF");
    case Encoding::Utf32LE: return QByteArray("\xFF\xFE\0\0", 4);
    case Encoding::Utf32BE: return QByteArray("\0\0\xFE\xFF", 4);
    default: return {};
    }
}

// false: bytes that aren't valid in this encoding
bool convert(QByteArrayView bytes, Encoding e, QString *out)
{
    // Stateless: an unfinished sequence at the end is an error; ConvertInitialBom: a second mark is a character
    QStringDecoder dec(qt(e), QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    *out = dec.decode(bytes);
    return !dec.hasError();
}

// UTF-16 without a mark: Latin text has a NUL in every other byte
bool looksUtf16(const QByteArray &b, bool *bigEndian)
{
    if (b.size() < 4 || b.size() % 2) return false;
    qsizetype even = 0, odd = 0;
    const qsizetype n = std::min<qsizetype>(b.size(), 4096) & ~1;
    for (qsizetype i = 0; i < n; ++i)
        if (!b.at(i)) ++(i % 2 ? odd : even);
    *bigEndian = even > odd;
    return std::max(even, odd) * 10 >= n / 2 * 7 && std::min(even, odd) * 20 <= n / 2;
}

} // namespace

QString encodingName(Encoding e)
{
    switch (e) {
    case Encoding::Utf8: return u"Unicode (UTF-8)"_s;
    case Encoding::Utf16LE:
    case Encoding::Utf16BE: return u"Unicode (UTF-16)"_s;
    case Encoding::Utf32LE:
    case Encoding::Utf32BE: return u"Unicode (UTF-32)"_s;
    case Encoding::Windows1252: return u"Western (Windows Latin 1)"_s;
    case Encoding::Latin1: return u"Western (ISO Latin 1)"_s;
    }
    return {};
}

Decoded decode(const QByteArray &bytes)
{
    Decoded d;
    QString text;
    bool done = false;
    // UTF-32 first: its little-endian mark begins with UTF-16's
    for (Encoding e : {Encoding::Utf32LE, Encoding::Utf32BE, Encoding::Utf8, Encoding::Utf16LE, Encoding::Utf16BE}) {
        const QByteArray mark = bom(e);
        if (!bytes.startsWith(mark)) continue;
        if (convert(QByteArrayView(bytes).sliced(mark.size()), e, &text)) {
            d.format.encoding = e;
            d.format.bom = true;
            done = true;
            break;
        }
    }
    bool big = false;
    if (!done && looksUtf16(bytes, &big) && convert(bytes, big ? Encoding::Utf16BE : Encoding::Utf16LE, &text)) {
        d.format.encoding = big ? Encoding::Utf16BE : Encoding::Utf16LE;
        done = true;
    }
    if (!done && convert(bytes, Encoding::Utf8, &text)) {
        done = true;
        d.binary = bytes.contains('\0');
    }
    if (!done) {
        bool cp1252 = false, unassigned = false;
        for (const char c : bytes) {
            const uchar u = uchar(c);
            if (u >= 0x80 && u < 0xA0) (kCp1252[u - 0x80] ? cp1252 : unassigned) = true;
        }
        text = QString::fromLatin1(bytes);
        d.format.encoding = cp1252 && !unassigned ? Encoding::Windows1252 : Encoding::Latin1;
        if (d.format.encoding == Encoding::Windows1252)
            for (QChar &c : text)
                if (c.unicode() >= 0x80 && c.unicode() < 0xA0) c = QChar(kCp1252[c.unicode() - 0x80]);
        d.binary = bytes.contains('\0');
    }

    // line endings: all \n in the editor, the usual one in the format, the odd ones by line number
    QList<std::pair<int, Eol>> eols;
    std::array<int, 6> count{};
    bool mixed = false;
    Eol first = LF;
    int line = 0;
    qsizetype out = 0;
    QChar *p = text.data();
    const qsizetype size = text.size();
    for (qsizetype i = 0; i < size; ++i) {
        const char16_t c = p[i].unicode();
        Eol e;
        if (c == u'\n') e = LF;
        else if (c == u'\r') e = i + 1 < size && p[i + 1] == u'\n' ? CRLF : CR;
        else if (c == 0x2029) e = ParagraphSeparator;
        else if (c == 0xFDD0) e = Fdd0;
        else if (c == 0xFDD1) e = Fdd1;
        else {
            p[out++] = p[i];
            continue;
        }
        if (e == CRLF) ++i;
        if (line == 0) first = e;
        if (e != first && !mixed) {
            mixed = true;
            for (int k = 0; k < line; ++k) eols.append({k, first});
        }
        if (mixed) eols.append({line, e});
        ++count[e];
        p[out++] = u'\n';
        ++line;
    }
    text.truncate(out);
    if (line) d.format.eol = Eol(std::max_element(count.begin(), count.begin() + 3) - count.begin());
    if (!mixed && line && first != d.format.eol)   // only unusual ones
        for (int k = 0; k < line; ++k) eols.append({k, first});
    for (const auto &e : std::as_const(eols))
        if (e.second != d.format.eol) d.otherEols.append(e);
    d.text = std::move(text);
    return d;
}

void load(QTextDocument *doc, const Decoded &d)
{
    doc->setPlainText(d.text);
    markLineEndings(doc, d);
}

void markLineEndings(QTextDocument *doc, const Decoded &d)
{
    for (const auto &[line, eol] : d.otherEols)
        doc->findBlockByNumber(line).setUserState(eol);
}

QByteArray encode(const QTextDocument *doc, const Format &format, bool *lossless)
{
    // not toPlainText(): it turns no-break spaces into spaces
    const QString raw = doc->toRawText();
    static const QString ends[] = {u"\n"_s, u"\r\n"_s, u"\r"_s, QString(QChar(0x2029)), QString(QChar(0xFDD0)), QString(QChar(0xFDD1))};
    QString text;
    text.reserve(raw.size() + (format.eol == CRLF ? doc->blockCount() : 0));
    QTextBlock block = doc->begin();
    qsizetype from = 0;
    while (true) {
        const qsizetype end = raw.indexOf(QChar(0x2029), from);
        if (end < 0) break;
        text += QStringView(raw).sliced(from, end - from);
        const int state = block.userState();
        text += ends[state >= 0 && state <= Fdd1 ? state : format.eol];
        block = block.next();
        from = end + 1;
    }
    text += QStringView(raw).sliced(from);

    *lossless = true;
    if (format.encoding == Encoding::Latin1 || format.encoding == Encoding::Windows1252) {
        QByteArray out(text.size(), Qt::Uninitialized);
        const bool win = format.encoding == Encoding::Windows1252;
        for (qsizetype i = 0; i < text.size(); ++i) {
            char16_t c = text.at(i).unicode();
            if (win && c >= 0x80 && (c < 0xA0 || c > 0xFF)) {
                const auto it = std::find(kCp1252.begin(), kCp1252.end(), c);
                c = it == kCp1252.end() ? 0x100 : char16_t(0x80 + (it - kCp1252.begin()));
            }
            if (c > 0xFF) {
                *lossless = false;
                return {};
            }
            out[i] = char(c);
        }
        return out;
    }
    QStringEncoder enc(qt(format.encoding), QStringConverter::Flag::Stateless);
    QByteArray out = format.bom ? bom(format.encoding) : QByteArray();
    out += QByteArray(enc.encode(text));
    if (enc.hasError()) {   // half a surrogate pair
        *lossless = false;
        return {};
    }
    return out;
}

} // namespace TextCodec
