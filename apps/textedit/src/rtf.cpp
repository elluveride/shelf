#include "rtf.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QHash>
#include <QImageReader>
#include <QMutex>
#include <QPainter>
#include <QSet>
#include <QStack>
#include <QStringDecoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QUrl>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace Rtf
{
namespace
{

constexpr qreal kTwips = 20;   // per point

struct Font { QString family; int charset = 0; };

struct State {
    enum Dest { Body, FontTable, ColorTable, Skip, FieldInstruction } dest = Body;
    int font = -1, color = 0, back = 0, uc = 1;
    qreal size = 12;
    bool bold = false, italic = false, underline = false, strike = false;
    QTextCharFormat::VerticalAlignment script = QTextCharFormat::AlignNormal;
    QString link;
    // paragraph
    Qt::Alignment align = Qt::AlignLeft;
    int left = 0, right = 0, first = 0, before = 0, after = 0, line = 0;
    bool multiple = false;
    bool starred = false;
};

QByteArray codepageFor(int charset)
{
    switch (charset) {
    case 128: return "Shift_JIS";
    case 129: return "windows-949";
    case 134: return "GB18030";
    case 136: return "Big5";
    case 161: return "windows-1253";
    case 162: return "windows-1254";
    case 163: return "windows-1258";
    case 177: return "windows-1255";
    case 178: return "windows-1256";
    case 186: return "windows-1257";
    case 204: return "windows-1251";
    case 222: return "windows-874";
    case 238: return "windows-1250";
    default: return {};   // the document's own
    }
}

// groups whose contents aren't part of the text and cost nothing visible when they go
const QSet<QByteArray> &harmlessGroups()
{
    static const QSet<QByteArray> s{"stylesheet", "info", "generator", "expandedcolortbl", "latentstyles", "themedata", "colorschememapping",
        "datastore", "rsidtbl", "xmlnstbl", "mmathPr", "pgdsctbl", "listtable", "listoverridetable", "filetbl", "panose", "falt", "wgrffmtfilter",
        "cocoafontfeatures"};
    return s;
}

// ---- pictures: name -> the group it came from. For the life of the program: undo, the clipboard and other windows may
// still hold the name of one that is no longer in any document.
constexpr QLatin1String kScheme("shelf-picture:");

struct Blip {
    QByteArray source;         // the RTF group(s), as in the file
    QByteArray data;           // the PNG or JPEG in it; empty = a kind this editor can't show (WMF, EMF, PICT)
    QSizeF size;               // points
};

QMutex s_lock;
QHash<QString, Blip> &blips()
{
    static QHash<QString, Blip> h;
    return h;
}

QImage standIn(const QSizeF &size)   // for a kind that can't be shown: a crossed box in its place
{
    QImage img(size.toSize().expandedTo({24, 24}).boundedTo({2000, 2000}), QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(128, 128, 128, 40));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QColor(128, 128, 128));
    p.drawRect(img.rect().adjusted(0, 0, -1, -1));
    p.drawLine(0, 0, img.width(), img.height());
    p.drawLine(img.width(), 0, 0, img.height());
    return img;
}

// Only what the group may hold. Qt would go by the contents, and an SVG that calls itself a PNG can take for ever to draw.
QImage decode(QByteArray data, QSize *sizeOnly = nullptr)
{
    const bool png = data.startsWith("\x89PNG"), jpeg = data.startsWith("\xff\xd8");
    if (!png && !jpeg) return {};
    QBuffer in(&data);
    QImageReader r(&in, png ? "png" : "jpeg");
    r.setAutoDetectImageFormat(false);
    if (sizeOnly) { *sizeOnly = r.size(); return {}; }
    return r.read();
}

QVariant provide(const QUrl &url)
{
    if (!url.toString().startsWith(kScheme)) return {};
    Blip b;
    {
        QMutexLocker l(&s_lock);
        b = blips().value(url.toString());
    }
    if (b.source.isEmpty()) return {};
    const QImage img = decode(b.data);
    return img.isNull() ? standIn(b.size) : img;
}

QTextImageFormat keep(const Blip &b)
{
    static const bool once = [] { QTextDocument::setDefaultResourceProvider(provide); return true; }();
    Q_UNUSED(once)
    const QString name = kScheme + QString::fromLatin1(QCryptographicHash::hash(b.source, QCryptographicHash::Sha256).toHex());
    {
        QMutexLocker l(&s_lock);
        blips().insert(name, b);
    }
    QTextImageFormat f;
    f.setName(name);
    f.setWidth(b.size.width());
    f.setHeight(b.size.height());
    return f;
}

// Where the group beginning at `open` ends (behind its '}'), minding escapes and \\bin data; -1 = it doesn't
qsizetype groupEnd(const QByteArray &b, qsizetype open)
{
    int depth = 0;
    for (qsizetype i = open; i < b.size(); ++i) {
        const char c = b.at(i);
        if (c == '{') ++depth;
        else if (c == '}') { if (--depth == 0) return i + 1; }
        else if (c == '\\') {
            if (b.mid(i, 4) == "\\bin" && i + 4 < b.size() && b.at(i + 4) >= '0' && b.at(i + 4) <= '9') {
                qsizetype k = i + 4;
                while (k < b.size() && b.at(k) >= '0' && b.at(k) <= '9') ++k;
                const qsizetype n = b.mid(i + 4, k - i - 4).toLongLong();
                if (k < b.size() && b.at(k) == ' ') ++k;
                if (n > b.size() - k) return -1;
                i = k + n - 1;
            } else {
                ++i;
            }
        }
    }
    return -1;
}

// what is in a {\\pict ...} group
Blip parsePicture(const QByteArray &source)
{
    Blip out;
    out.source = source;
    const qsizetype at = source.indexOf("\\pict");
    int depth = 0, w = 0, h = 0, goalW = 0, goalH = 0, scaleX = 100, scaleY = 100, cropX = 0, cropY = 0;
    bool shown = false;
    QByteArray hex;
    // the braces before \\pict don't count: depth 0 is the inside of its own group
    for (qsizetype i = at + 5; i < source.size(); ++i) {
        const char c = source.at(i);
        if (c == '{') { ++depth; continue; }
        if (c == '}') { if (--depth < 0) break; continue; }
        if (c != '\\') { if (depth == 0 && uchar(c) > ' ') hex += c; continue; }
        qsizetype j = i + 1;
        while (j < source.size() && ((source.at(j) >= 'a' && source.at(j) <= 'z') || (source.at(j) >= 'A' && source.at(j) <= 'Z'))) ++j;
        if (j == i + 1) { ++i; continue; }
        const QByteArray word = source.mid(i + 1, j - i - 1);
        qsizetype k = j;
        if (k < source.size() && source.at(k) == '-') ++k;
        while (k < source.size() && source.at(k) >= '0' && source.at(k) <= '9') ++k;
        const int v = source.mid(j, k - j).toInt();
        i = k < source.size() && source.at(k) == ' ' ? k : k - 1;
        if (word == "bin") {
            const qsizetype n = std::clamp<qsizetype>(v, 0, source.size() - i - 1);   // below zero: over the same bytes for ever
            if (depth == 0) out.data = source.mid(i + 1, n);
            i += n;
            continue;
        }
        if (depth) continue;
        if (word == "pngblip" || word == "jpegblip") shown = true;
        else if (word == "picw") w = v;
        else if (word == "pich") h = v;
        else if (word == "picwgoal") goalW = v;
        else if (word == "pichgoal") goalH = v;
        else if (word == "picscalex") scaleX = v;
        else if (word == "picscaley") scaleY = v;
        else if (word == "piccropl" || word == "piccropr") cropX += v;
        else if (word == "piccropt" || word == "piccropb") cropY += v;
    }
    if (out.data.isEmpty()) out.data = QByteArray::fromHex(hex);
    if (!shown) out.data.clear();
    QSizeF size(goalW / kTwips, goalH / kTwips);
    if (size.isEmpty() && !out.data.isEmpty()) {
        QSize pixels;
        decode(out.data, &pixels);
        size = pixels;
    }
    if (size.isEmpty()) size = {w / kTwips, h / kTwips};
    size -= QSizeF(cropX / kTwips, cropY / kTwips);
    size = {size.width() * (scaleX > 0 ? scaleX : 100) / 100, size.height() * (scaleY > 0 ? scaleY : 100) / 100};
    if (size.isEmpty()) size = {72, 72};
    out.size = size.boundedTo({4000, 4000});
    return out;
}

const QHash<QByteArray, QString> &losses()
{
    static const QString pictures = u"pictures"_s, tables = u"tables"_s, lists = u"lists"_s, headers = u"headers and footers"_s, notes = u"notes"_s,
                         layout = u"page layout"_s, other = u"other formatting"_s;
    static const QHash<QByteArray, QString> h{
        {"pict", pictures}, {"shp", pictures}, {"shpinst", pictures}, {"object", pictures},
        {"NeXTGraphic", pictures}, {"do", pictures}, {"background", pictures},
        {"trowd", tables}, {"intbl", tables}, {"cell", tables}, {"row", tables}, {"nesttableprops", tables}, {"nestcell", tables}, {"nestrow", tables},
        {"ls", lists}, {"listtext", lists}, {"pn", lists}, {"pntext", lists}, {"pnseclvl", lists},
        {"header", headers}, {"headerl", headers}, {"headerr", headers}, {"headerf", headers},
        {"footer", headers}, {"footerl", headers}, {"footerr", headers}, {"footerf", headers},
        {"footnote", notes}, {"annotation", notes}, {"atnid", notes}, {"atnauthor", notes}, {"ftnsep", notes}, {"ftnsepc", notes},
        {"sect", layout}, {"page", layout}, {"column", layout}, {"cols", layout}, {"pagebb", layout},
        {"v", u"hidden text"_s}, {"deleted", u"tracked changes"_s}, {"revised", u"tracked changes"_s}};
    return h;
}

// words with no effect on what this editor shows: page setup defaults, spell-check languages, revision ids
bool harmless(const QByteArray &w)
{
    static const QSet<QByteArray> s{"rtf", "ansi", "mac", "deff", "deflang", "deflangfe", "adeflang", "adeff", "stshfdbch", "stshfloch", "stshfhich",
        "stshfbi", "cocoartf", "cocoatextscaling", "cocoaplatform", "cocoasubrtf", "cocoascreenfonts", "paperw", "paperh", "margl", "margr", "margt",
        "margb", "vieww", "viewh", "viewkind", "viewscale", "viewbksp", "pardirnatural", "partightenfactor", "tx", "tqr", "tqc", "tqdec", "deftab", "kerning", "expnd", "expndtw",
        "CocoaLigature", "outl", "strokewidth", "strokec", "strokecolor", "lang", "langfe", "langnp", "langfenp", "alang", "noproof", "nowidctlpar", "widctlpar", "wrapdefault", "faauto",
        "adjustright", "rin", "lin", "itap", "loch", "hich", "dbch", "af", "afs", "ltrpar", "ltrch", "rtlch", "ltrsect", "aspalpha", "aspnum", "fcs", "fromtext",
        "plain", "nouicompat", "ltrmark", "cbpat", "slmult", "lnbrkrule", "horzdoc", "s", "cs", "hyphpar", "uldb0", "readonlyrecommended"};
    return s.contains(w) || w.contains("rsid");
}

class Reader
{
public:
    Reader(const QByteArray &b, QTextDocument *doc, qreal scale) : m_b(b), m_doc(doc), m_cursor(doc), m_scale(scale) {}

    Read run()
    {
        m_doc->setUndoRedoEnabled(false);
        m_doc->clear();
        m_s = {};
        const qsizetype n = m_b.size();
        while (m_i < n) {
            const char c = m_b.at(m_i++);
            if (c == '{') {
                bytesDone();
                if (m_s.dest == State::Body && takePicture()) continue;
                m_afterWrapped = {};
                if (m_stack.size() > 2000) return {};   // nobody nests like that
                m_stack.push(m_s);
                m_s.starred = false;
                m_groupStart = true;
                continue;
            }
            if (c == '}') {
                bytesDone();
                if (m_stack.isEmpty()) return {};
                flush();
                const State::Dest was = m_s.dest;
                m_s = m_stack.pop();
                if (was == State::FieldInstruction && m_s.dest != State::FieldInstruction) fieldInstruction();
                if (m_stack.isEmpty()) {
                    m_done = true;
                    break;
                }
                m_groupStart = false;
                continue;
            }
            if (c == '\\') {
                control();
                continue;
            }
            m_groupStart = false;
            if (c == '\r' || c == '\n') continue;
            m_afterWrapped = {};
            byte(c);
        }
        bytesDone();
        flush();
        paragraphFormat();
        m_doc->setUndoRedoEnabled(true);
        Read r;
        r.ok = m_done;
        r.lost = m_lost;
        return r;
    }

private:
    void lose(const QString &what) { if (!m_lost.contains(what)) m_lost.append(what); }

    // m_i is behind a '{': is this a picture's group? Takes all of it in, and Word's fallback for old programs, which
    // follows its picture, along with it.
    bool takePicture()
    {
        const auto begins = [this](const char *w) {
            const qsizetype n = qsizetype(qstrlen(w));
            const char next = m_i + n < m_b.size() ? m_b.at(m_i + n) : '}';
            return m_b.mid(m_i, n) == w && !((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z'));
        };
        const bool wrapped = begins("\\*\\shppict"), fallback = begins("\\nonshppict");
        if (!wrapped && !fallback && !begins("\\pict")) return false;
        const qsizetype open = m_i - 1, end = groupEnd(m_b, open);
        if (end < 0) return false;                       // cut off: the reader finds that out itself
        QByteArray source = m_b.mid(open, end - open);
        if (source.indexOf("\\pict") < 0) return false;
        flush();
        if (fallback && !m_afterWrapped.source.isEmpty()) {
            m_afterWrapped.source += source;              // same picture, second form
            m_cursor.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);
            m_cursor.removeSelectedText();
            insert(std::exchange(m_afterWrapped, {}));
        } else {
            const Blip b = parsePicture(source);
            insert(b);
            m_afterWrapped = wrapped ? b : Blip{};
        }
        m_i = end;
        m_groupStart = false;
        return true;
    }

    void insert(const Blip &b)
    {
        QTextImageFormat f = keep(b);
        if (!m_s.link.isEmpty()) { f.setAnchor(true); f.setAnchorHref(m_s.link); }
        m_cursor.insertText(QString(QChar::ObjectReplacementCharacter), f);
    }

    void control()
    {
        m_afterWrapped = {};
        if (m_i >= m_b.size()) return;
        const char c = m_b.at(m_i);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) {
            ++m_i;
            if (c == '\'') {
                const int v = m_b.mid(m_i, 2).toInt(nullptr, 16);
                m_i += 2;
                byte(char(v));
                return;
            }
            bytesDone();
            if (c == '*') { m_s.starred = true; return; }
            m_groupStart = false;
            if (c == '\r' || c == '\n') { if (c == '\r' && m_i < m_b.size() && m_b.at(m_i) == '\n') ++m_i; paragraph(); }
            else if (c == '~') text(QChar(0xA0));
            else if (c == '-') text(QChar(0xAD));
            else if (c == '_') text(QChar(0x2011));
            else if (c == '\\' || c == '{' || c == '}') byte(c);
            return;
        }
        qsizetype j = m_i;
        while (j < m_b.size() && ((m_b.at(j) >= 'a' && m_b.at(j) <= 'z') || (m_b.at(j) >= 'A' && m_b.at(j) <= 'Z'))) ++j;
        const QByteArray w = m_b.mid(m_i, j - m_i);
        qsizetype k = j;
        if (k < m_b.size() && m_b.at(k) == '-') ++k;
        const qsizetype digits = k;
        while (k < m_b.size() && k - digits < 10 && m_b.at(k) >= '0' && m_b.at(k) <= '9') ++k;
        const bool has = k > digits;
        const int v = has ? m_b.mid(j, k - j).toInt() : 0;
        m_i = has ? k : j;
        if (m_i < m_b.size() && m_b.at(m_i) == ' ') ++m_i;
        if (w == "bin") {   // raw bytes follow
            m_i = std::min<qsizetype>(m_b.size(), m_i + std::max(0, v));
            return;
        }
        if (w != "u") bytesDone();
        word(w, has, v);
        m_groupStart = false;
    }

    void word(const QByteArray &w, bool has, int v)
    {
        const bool on = !has || v != 0;
        if (m_groupStart || m_s.starred) {   // a destination
            const bool starred = m_s.starred;
            m_s.starred = false;
            if (w == "fonttbl") { m_s.dest = State::FontTable; return; }
            if (w == "colortbl") { m_s.dest = State::ColorTable; m_colors.clear(); m_rgb = {}; return; }
            if (m_s.dest == State::FontTable && !starred && w == "f") { m_font = v; m_fonts[v] = {}; return; }
            if (w == "field") return;
            if (w == "fldinst") { m_s.dest = State::FieldInstruction; m_instruction.clear(); return; }
            if (w == "fldrslt") { m_s.link = m_link; m_link.clear(); return; }
            if (harmlessGroups().contains(w)) { m_s.dest = State::Skip; return; }
            if (losses().contains(w)) {
                lose(losses().value(w));
                // the marker of a list item is text one can read; the rest isn't
                if (w != "listtext" && w != "pntext") m_s.dest = State::Skip;
                return;
            }
            if (starred) {
                if (m_s.dest == State::Body) lose(u"other formatting"_s);
                m_s.dest = State::Skip;
                return;
            }
        }
        if (m_s.dest == State::Skip) return;
        if (w == "ansicpg") { m_codepage = "windows-" + QByteArray::number(v); return; }
        if (w == "uc") { m_s.uc = std::max(0, v); return; }
        if (w == "u") {
            bytesDone();
            text(QChar(char16_t(v < 0 ? v + 65536 : v)));
            m_skip = m_s.uc;
            return;
        }
        if (m_s.dest == State::FontTable) {
            if (w == "f") { m_font = v; m_fonts[v] = {}; }
            else if (w == "fcharset") m_fonts[m_font].charset = v;
            return;
        }
        if (m_s.dest == State::ColorTable) {
            if (w == "red") m_rgb.setRed(std::clamp(v, 0, 255));
            else if (w == "green") m_rgb.setGreen(std::clamp(v, 0, 255));
            else if (w == "blue") m_rgb.setBlue(std::clamp(v, 0, 255));
            return;
        }
        if (w == "par") { paragraph(); return; }
        if (w == "line") { text(QChar(0x2028)); return; }
        if (w == "tab") { text(u"\t"_s); return; }
        static const QHash<QByteArray, char16_t> chars{{"emdash", 0x2014}, {"endash", 0x2013}, {"bullet", 0x2022}, {"lquote", 0x2018}, {"rquote", 0x2019},
            {"ldblquote", 0x201C}, {"rdblquote", 0x201D}, {"emspace", 0x2003}, {"enspace", 0x2002}, {"zwj", 0x200D}, {"zwnj", 0x200C}, {"rtlmark", 0x200F}};
        if (const auto it = chars.constFind(w); it != chars.cend()) { text(QChar(*it)); return; }

        flush();   // the text so far has the old look
        if (w == "pard") {
            const State d;
            m_s.align = d.align;
            m_s.left = m_s.right = m_s.first = m_s.before = m_s.after = m_s.line = 0;
            m_s.multiple = false;
        } else if (w == "plain") {
            const State d;
            m_s.font = m_defaultFont; m_s.size = d.size; m_s.color = m_s.back = 0;
            m_s.bold = m_s.italic = m_s.underline = m_s.strike = false;
            m_s.script = d.script;
        } else if (w == "deff") { m_defaultFont = v; if (m_s.font < 0) m_s.font = v; }
        else if (w == "f") m_s.font = v;
        else if (w == "fs") m_s.size = has && v > 0 ? v / 2.0 : 12;
        else if (w == "b") m_s.bold = on;
        else if (w == "i") m_s.italic = on;
        else if (w == "ul") m_s.underline = on;
        else if (w == "ulnone") m_s.underline = false;
        else if (w == "strike") m_s.strike = on;
        else if (w == "ulw" || w == "uld" || w == "uldb" || w == "ulwave" || w == "uldash" || w == "ulth") { m_s.underline = on; if (on) lose(u"other formatting"_s); }
        else if (w == "striked") { m_s.strike = on; if (on) lose(u"other formatting"_s); }
        else if (w == "super") m_s.script = on ? QTextCharFormat::AlignSuperScript : QTextCharFormat::AlignNormal;
        else if (w == "sub") m_s.script = on ? QTextCharFormat::AlignSubScript : QTextCharFormat::AlignNormal;
        else if (w == "nosupersub") m_s.script = QTextCharFormat::AlignNormal;
        else if (w == "cf") m_s.color = v;
        else if (w == "cb" || w == "highlight" || w == "chcbpat") m_s.back = v;
        else if (w == "ql") m_s.align = Qt::AlignLeft;
        else if (w == "qr") m_s.align = Qt::AlignRight;
        else if (w == "qc") m_s.align = Qt::AlignHCenter;
        else if (w == "qj") m_s.align = Qt::AlignJustify;
        else if (w == "li") m_s.left = v;
        else if (w == "ri") m_s.right = v;
        else if (w == "fi") m_s.first = v;
        else if (w == "sb") m_s.before = v;
        else if (w == "sa") m_s.after = v;
        else if (w == "sl") m_s.line = v;
        else if (w == "slmult") m_s.multiple = v == 1;
        else if (w == "strokewidth" || w == "outl" || w == "kerning" || w == "expnd" || w == "expndtw") { if (has && v != 0) lose(u"other formatting"_s); }
        else if (w == "tx" || w == "tqr" || w == "tqc" || w == "tqdec") { if (!defaultTab(w, v)) lose(u"tab stops"_s); }
        else if (losses().contains(w)) { if (on) lose(losses().value(w)); if (w == "cell") text(u"\t"_s); if (w == "row" || w == "sect" || w == "page") paragraph(); }
        else if (!harmless(w)) lose(u"other formatting"_s);
    }

    // macOS's TextEdit writes its default stops (every 28 pt or every centimetre) out on each paragraph
    static bool defaultTab(const QByteArray &w, int v)
    {
        if (w != "tx") return false;
        for (const double step : {560.0, 566.929, 720.0})
            if (std::abs(v - std::round(v / step) * step) <= 1.01) return true;
        return false;
    }

    void byte(char c)
    {
        if (m_skip > 0) { --m_skip; return; }
        m_bytes += c;
    }

    void bytesDone()
    {
        m_skip = 0;
        if (m_bytes.isEmpty()) return;
        const QByteArray b = std::exchange(m_bytes, {});
        if (m_s.dest == State::Skip) return;
        const bool ascii = std::all_of(b.begin(), b.end(), [](char c) { return uchar(c) < 0x80; });
        if (ascii) { text(QString::fromLatin1(b)); return; }
        QByteArray page = m_s.dest == State::Body ? codepageFor(m_fonts.value(m_s.font).charset) : QByteArray();
        if (page.isEmpty()) page = m_codepage;
        QStringDecoder dec(page.constData());
        QString s = dec.isValid() ? QString(dec.decode(b)) : QString::fromLatin1(b);
        if (!dec.isValid() || dec.hasError()) lose(u"characters in an unknown encoding"_s);
        text(s);
    }

    void text(const QString &s)
    {
        switch (m_s.dest) {
        case State::Skip: return;
        case State::FieldInstruction: m_instruction += s; return;
        case State::FontTable: {
            QString name = s;
            if (name.endsWith(u';')) name.chop(1);
            m_fonts[m_font].family += name;
            return;
        }
        case State::ColorTable:
            for (const QChar c : s)
                if (c == u';') { m_colors.append(m_rgb); m_rgb = {}; }
            return;
        case State::Body: m_text += s; return;
        }
    }

    void fieldInstruction()
    {
        const QString t = m_instruction.trimmed();
        if (t.startsWith(u"HYPERLINK"_s)) {
            const qsizetype a = t.indexOf(u'"'), b = t.indexOf(u'"', a + 1);
            m_link = a > 0 && b > a ? t.mid(a + 1, b - a - 1) : t.section(u' ', 1, 1);
        } else {
            lose(u"fields"_s);
        }
    }

    QColor color(int index) const   // invalid = the default
    {
        if (index <= 0 || index >= m_colors.size()) return {};
        return m_colors.at(index);
    }

    void flush()
    {
        if (m_text.isEmpty()) return;
        QTextCharFormat f;
        const QString family = m_fonts.value(m_s.font).family;
        f.setFontFamilies({family.isEmpty() ? u"Helvetica"_s : family});
        f.setFontPointSize(m_s.size * m_scale);
        // Cocoa names the bold face itself: "Helvetica-Bold" with \b
        if (m_s.bold) f.setFontWeight(QFont::Bold);
        if (m_s.italic) f.setFontItalic(true);
        if (m_s.underline) f.setFontUnderline(true);
        if (m_s.strike) f.setFontStrikeOut(true);
        if (m_s.script != QTextCharFormat::AlignNormal) f.setVerticalAlignment(m_s.script);
        // black is the default, so it follows Dark Mode like TextEdit's
        if (const QColor c = color(m_s.color); c.isValid() && c != QColor(Qt::black)) f.setForeground(c);
        if (const QColor c = color(m_s.back); c.isValid() && c != QColor(Qt::white)) f.setBackground(c);
        if (!m_s.link.isEmpty()) { f.setAnchor(true); f.setAnchorHref(m_s.link); f.setFontUnderline(true); }
        m_cursor.insertText(m_text, f);
        m_text.clear();
    }

    void paragraphFormat()
    {
        QTextBlockFormat b;
        b.setAlignment(m_s.align);
        if (m_s.left) b.setLeftMargin(m_s.left / kTwips);
        if (m_s.right) b.setRightMargin(m_s.right / kTwips);
        if (m_s.first) b.setTextIndent(m_s.first / kTwips);
        if (m_s.before) b.setTopMargin(m_s.before / kTwips);
        if (m_s.after) b.setBottomMargin(m_s.after / kTwips);
        if (m_s.line && m_s.multiple) b.setLineHeight(m_s.line / 240.0 * 100, QTextBlockFormat::ProportionalHeight);
        else if (m_s.line > 0) b.setLineHeight(m_s.line / kTwips, QTextBlockFormat::MinimumHeight);
        else if (m_s.line < 0) b.setLineHeight(-m_s.line / kTwips, QTextBlockFormat::FixedHeight);
        m_cursor.setBlockFormat(b);
    }

    void paragraph()
    {
        if (m_s.dest != State::Body) return;
        flush();
        paragraphFormat();
        m_cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
    }

    const QByteArray &m_b;
    QTextDocument *m_doc;
    QTextCursor m_cursor;
    qreal m_scale;
    qsizetype m_i = 0;
    State m_s;
    QStack<State> m_stack;
    bool m_groupStart = false, m_done = false;
    int m_skip = 0, m_font = 0, m_defaultFont = 0;
    QByteArray m_bytes, m_codepage = "windows-1252";
    QString m_text, m_instruction, m_link;
    QHash<int, Font> m_fonts;
    QList<QColor> m_colors;
    QColor m_rgb;
    QStringList m_lost;
    Blip m_afterWrapped;       // a \\shppict just read, whose \\nonshppict may follow
};

QByteArray escaped(const QString &s)
{
    QByteArray out;
    for (const QChar ch : s) {
        const char16_t c = ch.unicode();
        if (c == u'\\' || c == u'{' || c == u'}') { out += '\\'; out += char(c); }
        else if (c == u'\t') out += "\\tab ";
        else if (c == 0x2028) out += "\\line ";
        else if (c == 0xA0) out += "\\~";
        else if (c == 0xAD) out += "\\-";
        else if (c == 0xFFFC) continue;   // the place of something that isn't in the file; pictures are written by write()
        else if (c < 0x20) out += "\\'" + QByteArray::number(c, 16).rightJustified(2, '0');
        else if (c < 0x80) out += char(c);
        else out += "\\u" + QByteArray::number(c > 32767 ? int(c) - 65536 : int(c)) + "?";
    }
    return out;
}

} // namespace

bool isRtf(const QByteArray &bytes) { return bytes.startsWith("{\\rtf"); }

Read read(const QByteArray &bytes, QTextDocument *doc, qreal pointScale)
{
    if (!isRtf(bytes)) return {};
    return Reader(bytes, doc, pointScale).run();
}

QByteArray write(const QTextDocument *doc, qreal pointScale)
{
    QStringList fonts{u"Helvetica"_s};
    QList<QRgb> colors;
    const auto fontIndex = [&](const QString &f) {
        qsizetype i = fonts.indexOf(f);
        if (i < 0) { i = fonts.size(); fonts.append(f); }
        return QByteArray::number(i);
    };
    const auto colorIndex = [&](const QColor &c) {
        qsizetype i = colors.indexOf(c.rgb());
        if (i < 0) { i = colors.size(); colors.append(c.rgb()); }
        return QByteArray::number(i + 1);
    };
    const auto twips = [](qreal points) { return QByteArray::number(qRound(points * kTwips)); };

    QByteArray body;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat p = b.blockFormat();
        body += "\\pard";
        const Qt::Alignment a = p.alignment() & Qt::AlignHorizontal_Mask;
        body += a & Qt::AlignRight ? "\\qr" : a & Qt::AlignHCenter ? "\\qc" : a & Qt::AlignJustify ? "\\qj" : "\\ql";
        if (p.leftMargin() || p.indent()) body += "\\li" + twips(p.leftMargin() + 36 * p.indent());
        if (p.rightMargin()) body += "\\ri" + twips(p.rightMargin());
        if (p.textIndent()) body += "\\fi" + twips(p.textIndent());
        if (p.topMargin()) body += "\\sb" + twips(p.topMargin());
        if (p.bottomMargin()) body += "\\sa" + twips(p.bottomMargin());
        if (p.lineHeightType() == QTextBlockFormat::ProportionalHeight && p.lineHeight() != 100)
            body += "\\sl" + QByteArray::number(qRound(p.lineHeight() * 2.4)) + "\\slmult1";
        else if (p.lineHeightType() == QTextBlockFormat::MinimumHeight) body += "\\sl" + twips(p.lineHeight()) + "\\slmult0";
        else if (p.lineHeightType() == QTextBlockFormat::FixedHeight) body += "\\sl-" + twips(p.lineHeight()) + "\\slmult0";
        body += '\n';
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) continue;
            const QTextCharFormat f = frag.charFormat();
            if (f.isImageFormat()) {
                QMutexLocker l(&s_lock);
                const QByteArray group = blips().value(f.toImageFormat().name()).source;
                const bool link = f.isAnchor() && !f.anchorHref().isEmpty();
                for (qsizetype i = frag.text().count(QChar::ObjectReplacementCharacter); i > 0 && !group.isEmpty(); --i) {
                    if (link) body += "{\\field{\\*\\fldinst{HYPERLINK \"" + escaped(f.anchorHref().remove(u'"')) + "\"}}{\\fldrslt " + group + "}}";
                    else body += group;
                }
                continue;
            }
            const QStringList families = f.fontFamilies().toStringList();
            qreal size = f.fontPointSize() / pointScale;
            if (size <= 0) size = f.hasProperty(QTextFormat::FontPixelSize) ? f.intProperty(QTextFormat::FontPixelSize) : doc->defaultFont().pointSizeF() / pointScale;
            QByteArray run = "\\f" + fontIndex(families.isEmpty() ? doc->defaultFont().families().value(0, u"Helvetica"_s) : families.first())
                + "\\fs" + QByteArray::number(std::max(2, qRound(size * 2)));
            if (f.fontWeight() >= QFont::DemiBold) run += "\\b";
            if (f.fontItalic()) run += "\\i";
            const bool link = f.isAnchor() && !f.anchorHref().isEmpty();
            if (f.fontUnderline() && !link) run += "\\ul";
            if (f.fontStrikeOut()) run += "\\strike";
            if (f.verticalAlignment() == QTextCharFormat::AlignSuperScript) run += "\\super";
            if (f.verticalAlignment() == QTextCharFormat::AlignSubScript) run += "\\sub";
            if (f.foreground().style() == Qt::SolidPattern && !link) run += "\\cf" + colorIndex(f.foreground().color());
            if (f.background().style() == Qt::SolidPattern) run += "\\cb" + colorIndex(f.background().color());
            const QByteArray text = "{" + run + ' ' + escaped(frag.text()) + "}";
            if (link) {
                QString href = f.anchorHref();
                href.remove(u'"');
                body += "{\\field{\\*\\fldinst{HYPERLINK \"" + escaped(href) + "\"}}{\\fldrslt " + text + "}}";
            } else {
                body += text;
            }
        }
        if (b.next().isValid()) body += "\\par\n";
    }
    QByteArray out = "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1\n{\\fonttbl";
    for (qsizetype i = 0; i < fonts.size(); ++i) {
        QString name = fonts.at(i);
        name.remove(u';');
        out += "{\\f" + QByteArray::number(i) + "\\fnil\\fcharset0 " + escaped(name) + ";}";
    }
    out += "}\n{\\colortbl;";
    for (const QRgb c : std::as_const(colors))
        out += "\\red" + QByteArray::number(qRed(c)) + "\\green" + QByteArray::number(qGreen(c)) + "\\blue" + QByteArray::number(qBlue(c)) + ';';
    return out + "}\n" + body + "}\n";
}

QTextImageFormat picture(const QByteArray &file, qreal widest)
{
    QByteArray data = file;
    QBuffer in(&data);
    QImageReader reader(&in);
    const QByteArray kind = reader.format();
    if (kind.startsWith("svg")) return {};   // a few of them take for ever to draw; the caller says it can't be inserted
    const QImage img = reader.read();
    if (img.isNull()) return {};
    if (kind != "png" && kind != "jpeg") return picture(img, widest);
    Blip b;
    b.data = file;
    b.size = img.size();
    if (b.size.width() > widest) b.size *= widest / b.size.width();
    const auto n = [](qreal v) { return QByteArray::number(qRound(v)); };
    QByteArray hex = file.toHex();
    b.source = "{\\pict" + QByteArray(kind == "png" ? "\\pngblip" : "\\jpegblip") + "\\picw" + n(img.width()) + "\\pich" + n(img.height())
        + "\\picwgoal" + n(b.size.width() * kTwips) + "\\pichgoal" + n(b.size.height() * kTwips) + '\n';
    b.source.reserve(b.source.size() + hex.size() + hex.size() / 128 + 2);
    for (qsizetype i = 0; i < hex.size(); i += 128) b.source += QByteArrayView(hex).sliced(i, std::min<qsizetype>(128, hex.size() - i)).toByteArray() + '\n';
    b.source += '}';
    return keep(b);
}

QTextImageFormat picture(const QImage &image, qreal widest)
{
    QByteArray png;
    QBuffer out(&png);
    if (image.isNull() || !out.open(QIODevice::WriteOnly) || !image.save(&out, "PNG")) return {};
    return picture(png, widest);
}

QStringList pictures(const QTextDocument *doc)
{
    QStringList out;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it)
            if (const QTextFragment f = it.fragment(); f.charFormat().isImageFormat()) {
                const QString name = f.charFormat().toImageFormat().name();
                if (name.startsWith(kScheme)) out += QStringList(f.text().count(QChar::ObjectReplacementCharacter), name);
            }
    return out;
}

} // namespace Rtf
