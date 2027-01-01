#include "rtf.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QFontDatabase>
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
#include <QTextList>
#include <QTextTable>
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
    enum Dest { Body, FontTable, ColorTable, Skip, FieldInstruction, ListText } dest = Body;
    int font = -1, color = 0, back = 0, uc = 1;
    qreal size = 12;
    bool bold = false, italic = false, underline = false, strike = false;
    QTextCharFormat::VerticalAlignment script = QTextCharFormat::AlignNormal;
    QString link;
    // paragraph
    Qt::Alignment align = Qt::AlignLeft;
    int left = 0, right = 0, first = 0, before = 0, after = 0, line = 0;
    bool multiple = false;
    bool intbl = false;
    int list = 0, level = 0;
    QList<QTextOption::Tab> tabs;      // from the margin, twips
    bool starred = false;
};

// ---- tables
struct CellDef { QByteArray words; int right = 0, percent = 0; bool hMerged = false, vMerged = false; };
struct RowDef { QByteArray words; int left = 0; QList<CellDef> cells; };
struct TablePlan {
    QList<RowDef> rows;
    QList<int> edges;                  // of the columns, twips
    bool ok = true;
    int column(int twips) const        // of the edge that is there
    {
        for (int i = 0; i < edges.size(); ++i) if (std::abs(edges.at(i) - twips) <= 20) return i;
        return -1;
    }
    void finish()
    {
        ok = ok && !rows.isEmpty() && rows.size() <= 5000;
        QList<int> all;
        for (const RowDef &r : std::as_const(rows)) {
            all << r.left;
            for (const CellDef &c : r.cells) all << c.right;
        }
        std::sort(all.begin(), all.end());
        for (const int x : std::as_const(all)) if (edges.isEmpty() || x - edges.constLast() > 20) edges << x;
        ok = ok && edges.size() >= 2 && edges.size() <= 200;
        QList<std::pair<int, int>> above;
        for (const RowDef &r : std::as_const(rows)) {
            int from = column(r.left);
            QList<std::pair<int, int>> here;
            for (int i = 0; i < r.cells.size(); ++i) {
                const CellDef &c = r.cells.at(i);
                const int to = column(c.right);
                if (to <= from || from < 0 || (c.hMerged && i == 0)) { ok = false; return; }
                if (c.hMerged) here.last().second = to;
                else here << std::pair(from, to);
                from = to;
            }
            if (here.isEmpty()) { ok = false; return; }
            here.first().first = 0;
            qsizetype k = -1;
            for (const CellDef &c : r.cells) {
                if (!c.hMerged) ++k;
                if (c.vMerged && !above.contains(here.at(k))) { ok = false; return; }   // continues nothing
            }
            above = here;
        }
    }
};

bool rowWord(const QByteArray &w)
{
    return w.startsWith("tr") || w.startsWith("tbl") || w == "taflags" || w == "gaph" || w == "irow" || w == "irowband" || w == "lastrow" || w == "ltrrow" || w == "rtlrow" || w == "ts";
}

// Border of a side in a cell's words: width in points (0 = none) and colour
qreal border(const QByteArray &words, const char *side, QColor *color)
{
    qsizetype i = words.indexOf(side);
    if (i < 0) return 0;
    bool on = false;
    qreal width = 0.75;
    *color = QColor(Qt::black);
    for (const QByteArray &w : words.mid(i + qsizetype(qstrlen(side))).split('\\')) {
        if (w.isEmpty()) continue;
        if (!w.startsWith("brdr")) break;
        if (w == "brdrnil" || w == "brdrnone") return 0;
        if (w.startsWith("brdrw")) width = std::max(0.5, w.mid(5).toInt() / kTwips);
        else if (w.startsWith("brdrcf")) { if (w.at(6 < w.size() ? 6 : 0) == '#') *color = QColor(QString::fromLatin1(w.mid(6))); }
        else on = true;
    }
    return on ? std::min(width, 12.0) : 0;
}

qreal points(const QByteArray &words, const char *word, qreal otherwise)
{
    const qsizetype i = words.indexOf(word);
    if (i < 0) return otherwise;
    qsizetype k = i + qsizetype(qstrlen(word)), end = k;
    while (end < words.size() && ((words.at(end) >= '0' && words.at(end) <= '9') || (end == k && words.at(end) == '-'))) ++end;
    return end == k ? otherwise : std::clamp(words.mid(k, end - k).toInt() / kTwips, 0.0, 100.0);
}

// What the file's words look like, as far as Qt can show it
QTextTableCellFormat cellLook(const QByteArray &cell, const QByteArray &row)
{
    QTextTableCellFormat f;
    f.setProperty(CellWords, cell);
    f.setProperty(RowWords, row);
    QColor c;
    const auto solid = QTextFrameFormat::BorderStyle_Solid, none = QTextFrameFormat::BorderStyle_None;
    if (const qreal w = border(cell, "\\clbrdrt", &c); w > 0) { f.setTopBorder(w); f.setTopBorderStyle(solid); f.setTopBorderBrush(c); } else f.setTopBorderStyle(none);
    if (const qreal w = border(cell, "\\clbrdrb", &c); w > 0) { f.setBottomBorder(w); f.setBottomBorderStyle(solid); f.setBottomBorderBrush(c); } else f.setBottomBorderStyle(none);
    if (const qreal w = border(cell, "\\clbrdrl", &c); w > 0) { f.setLeftBorder(w); f.setLeftBorderStyle(solid); f.setLeftBorderBrush(c); } else f.setLeftBorderStyle(none);
    if (const qreal w = border(cell, "\\clbrdrr", &c); w > 0) { f.setRightBorder(w); f.setRightBorderStyle(solid); f.setRightBorderBrush(c); } else f.setRightBorderStyle(none);
    const qreal gap = points(row, "\\trgaph", 5);
    f.setLeftPadding(points(cell, "\\clpadl", points(row, "\\trpaddl", gap)));
    f.setRightPadding(points(cell, "\\clpadr", points(row, "\\trpaddr", gap)));
    f.setTopPadding(points(cell, "\\clpadt", points(row, "\\trpaddt", 0)));
    f.setBottomPadding(points(cell, "\\clpadb", points(row, "\\trpaddb", 0)));
    for (const QByteArray &from : {cell, row})
        if (const qsizetype i = std::max(from.indexOf("\\clcbpat#"), from.indexOf("\\trcbpat#")); i >= 0 && !f.hasProperty(QTextFormat::BackgroundBrush))
            f.setBackground(QColor(QString::fromLatin1(from.mid(i + 8, 7))));
    if (cell.contains("\\clvertalc")) f.setVerticalAlignment(QTextCharFormat::AlignMiddle);
    else if (cell.contains("\\clvertalb")) f.setVerticalAlignment(QTextCharFormat::AlignBottom);
    return f;
}

QTextTableFormat tableLook(const QByteArray &row)
{
    QTextTableFormat f;
    f.setBorder(0);
    f.setBorderCollapse(true);
    f.setCellSpacing(0);
    f.setCellPadding(0);
    if (row.contains("\\trqc")) f.setAlignment(Qt::AlignHCenter);
    else if (row.contains("\\trqr")) f.setAlignment(Qt::AlignRight);
    return f;
}

// ---- lists
struct ListLevel {
    int nfc = 0, start = 1;
    QString before, after;             // around the number; for a bullet `before` is the bullet
    bool odd = false;                  // more to it than this editor keeps
};

// {\*\listtable ...} and {\*\listoverridetable ...}, which are only names and numbers in groups
struct Lists {
    QHash<int, QList<ListLevel>> lists;
    QHash<int, std::pair<int, bool>> overrides;   // \ls -> \listid, and whether it changes the list

    void read(const QByteArray &b)
    {
        QList<ListLevel> levels;
        QList<std::pair<bool, int>> text;   // of \leveltext: written as \'xx?, and which
        int depth = 0, textDepth = 0, skipDepth = 0, uc = 1, skip = 0, listId = 0;
        bool odd = false;
        const auto unit = [&](bool hex, int v) {
            if (skip > 0) { --skip; return; }
            if (textDepth && !skipDepth) text << std::pair(hex, v);
        };
        for (qsizetype i = 0; i < b.size(); ++i) {
            const char c = b.at(i);
            if (c == '{') { ++depth; continue; }
            if (c == '}') {
                if (depth == textDepth) { if (!levels.isEmpty()) take(levels.last(), text); textDepth = 0; }
                if (depth == skipDepth) skipDepth = 0;
                --depth;
                continue;
            }
            if (c != '\\') { if (c != '\r' && c != '\n') unit(false, uchar(c)); continue; }
            if (i + 1 >= b.size()) return;
            if (b.at(i + 1) == '\'') { unit(true, b.mid(i + 2, 2).toInt(nullptr, 16)); i += 3; continue; }
            qsizetype j = i + 1;
            while (j < b.size() && ((b.at(j) >= 'a' && b.at(j) <= 'z') || (b.at(j) >= 'A' && b.at(j) <= 'Z'))) ++j;
            if (j == i + 1) { if (b.at(j) != '*') unit(false, uchar(b.at(j))); ++i; continue; }
            const QByteArray w = b.mid(i + 1, j - i - 1);
            qsizetype k = j;
            if (k < b.size() && b.at(k) == '-') ++k;
            while (k < b.size() && b.at(k) >= '0' && b.at(k) <= '9') ++k;
            const int v = b.mid(j, k - j).toInt();
            i = k < b.size() && b.at(k) == ' ' ? k : k - 1;
            if (skipDepth) continue;
            if (w == "uc") uc = v;
            else if (w == "u") { unit(false, v < 0 ? v + 65536 : v); skip = uc; }
            else if (w == "list") levels.clear();
            else if (w == "listlevel") levels << ListLevel();
            else if (w == "leveltext") { textDepth = depth; text.clear(); skip = 0; }
            else if (w == "levelnumbers" || w == "listname" || w == "levelmarker" || w == "liststylename" || w == "listpicture") skipDepth = depth;
            else if (w == "listid") { listId = v; if (!levels.isEmpty()) lists.insert(v, std::exchange(levels, {})); }
            else if (w == "listoverride") odd = false;
            else if (w == "lfolevel") odd = true;
            else if (w == "ls") overrides.insert(v, {listId, odd});
            else if (!levels.isEmpty()) {
                ListLevel &l = levels.last();
                if (w == "levelnfc") l.nfc = v;
                else if (w == "levelstartat") l.start = v;
                else if ((w == "levelfollow" || w == "leveljc" || w == "levellegal" || w == "levelnorestart" || w == "levelpicture" || w == "b" || w == "i" || w == "cf" || w == "ul" || w == "strike") && v != 0) l.odd = true;
            }
        }
    }

    static void take(ListLevel &l, const QList<std::pair<bool, int>> &text)
    {
        const qsizetype n = text.isEmpty() ? 0 : std::min<qsizetype>(text.at(0).second, text.size() - 1);
        int numbers = 0;
        l.before.clear();
        l.after.clear();
        for (qsizetype i = 1; i <= n; ++i) {
            const auto [hex, v] = text.at(i);
            if (hex && v < 9) ++numbers;
            else (numbers ? l.after : l.before) += QChar(char16_t(v));
        }
        if (l.nfc == 23) {
            const char16_t c = l.before.isEmpty() ? u'\0' : l.before.at(0).unicode();
            if (c == 0xF0B7 || c == 0xB7) l.before = QChar(0x2022);      // Word's, in its font of symbols
            else if (c == 0xF0A7) l.before = QChar(0x25AA);
            else if (c == u'o') l.before = QChar(0x25E6);
            else if (c == 0 || (c >= 0xE000 && c < 0xF900)) l.odd = true;
            if (l.before.size() != 1) l.odd = true;
        } else if (numbers != 1) {
            l.odd = true;
        }
    }
};

QTextListFormat::Style styleOf(const ListLevel &l, bool *known)
{
    *known = true;
    switch (l.nfc) {
    case 0: return QTextListFormat::ListDecimal;
    case 1: return QTextListFormat::ListUpperRoman;
    case 2: return QTextListFormat::ListLowerRoman;
    case 3: return QTextListFormat::ListUpperAlpha;
    case 4: return QTextListFormat::ListLowerAlpha;
    case 23: return l.before == QChar(0x25E6) ? QTextListFormat::ListCircle : l.before == QChar(0x25AA) ? QTextListFormat::ListSquare : QTextListFormat::ListDisc;
    default: *known = false; return QTextListFormat::ListDecimal;
    }
}

int numberFormat(QTextListFormat::Style s)
{
    switch (s) {
    case QTextListFormat::ListDecimal: return 0;
    case QTextListFormat::ListUpperRoman: return 1;
    case QTextListFormat::ListLowerRoman: return 2;
    case QTextListFormat::ListUpperAlpha: return 3;
    case QTextListFormat::ListLowerAlpha: return 4;
    default: return 23;
    }
}

QString marker(const QTextBlock &b)
{
    const QTextList *l = b.textList();
    const QTextListFormat f = l->format();
    if (const QString m = f.stringProperty(Marker); !m.isEmpty()) return m;
    switch (f.style()) {
    case QTextListFormat::ListDisc: return QChar(0x2022);
    case QTextListFormat::ListCircle: return QChar(0x25E6);
    case QTextListFormat::ListSquare: return QChar(0x25AA);
    default: return l->itemText(b);
    }
}

// ---- a document piece by piece, as the file has it: paragraphs, and tables without Qt's empty paragraph before them
struct Piece { QTextBlock block; const QTextTable *table = nullptr; };

void collect(QTextFrame::iterator it, QList<Piece> *out, bool tables)
{
    for (; !it.atEnd(); ++it) {
        if (QTextFrame *f = it.currentFrame()) {
            if (const auto *t = qobject_cast<QTextTable *>(f); t && tables) {
                if (!out->isEmpty() && !out->constLast().table && out->constLast().block.length() == 1) out->removeLast();
                out->append(Piece{QTextBlock(), t});
            } else {
                collect(f->begin(), out, tables);
            }
        } else if (it.currentBlock().isValid()) {
            out->append(Piece{it.currentBlock(), nullptr});
        }
    }
}
QList<Piece> pieces(const QTextDocument *doc) { QList<Piece> out; collect(doc->rootFrame()->begin(), &out, true); return out; }
QList<Piece> pieces(const QTextTableCell &cell) { QList<Piece> out; collect(cell.begin(), &out, false); return out; }

bool filler(const QTextTableCell &c) { return c.format().boolProperty(NoCell) && c.firstPosition() == c.lastPosition(); }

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
        "datastore", "rsidtbl", "xmlnstbl", "mmathPr", "pgdsctbl", "filetbl", "panose", "falt", "wgrffmtfilter",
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
        {"ls", lists}, {"pn", lists}, {"pntext", lists}, {"pnseclvl", lists},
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
        "stshfbi", "cocoartf", "cocoatextscaling", "cocoaplatform", "cocoasubrtf", "cocoascreenfonts", "itap", "ltrrow", "lastrow", "pardeftab",  "paperw", "paperh", "margl", "margr", "margt",
        "margb", "vieww", "viewh", "viewkind", "viewscale", "viewbksp", "pardirnatural", "partightenfactor", "deftab", "kerning", "expnd", "expndtw",
        "CocoaLigature", "outl", "strokewidth", "strokec", "strokecolor", "lang", "langfe", "langnp", "langfenp", "alang", "noproof", "nowidctlpar", "widctlpar", "wrapdefault", "faauto",
        "adjustright", "rin", "lin", "loch", "hich", "dbch", "af", "afs", "ltrpar", "ltrch", "rtlch", "ltrsect", "aspalpha", "aspnum", "fcs", "fromtext",
        "plain", "nouicompat", "ltrmark", "cbpat", "slmult", "lnbrkrule", "horzdoc", "s", "cs", "hyphpar", "uldb0", "readonlyrecommended"};
    return s.contains(w) || w.contains("rsid");
}

class Reader
{
public:
    // `plans`: the tables in the file, which a first reader has counted (tables()). Without: cells become text with tabs
    Reader(const QByteArray &b, QTextDocument *doc, qreal scale, const QList<TablePlan> *plans = nullptr) : m_b(b), m_doc(doc), m_cursor(doc), m_scale(scale), m_plans(plans) {}
    QList<TablePlan> tables() const { return m_found; }

    Read run()
    {
        m_doc->setUndoRedoEnabled(false);
        m_doc->clear();
        m_doc->setIndentWidth(kIndent);
        m_s = {};
        const qsizetype n = m_b.size();
        while (m_i < n) {
            const char c = m_b.at(m_i++);
            if (c == '{') {
                bytesDone();
                if (m_s.dest == State::Body && (takePicture() || takeLists())) continue;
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
                if (m_stack.size() == 1) finish();   // the last paragraph has the looks of this moment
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

    void finish()
    {
        place();
        paragraphFormat();
        if (!m_table) return;
        leaveTable();
        m_dirty = false;
    }

    // the list tables stand before the text
    bool takeLists()
    {
        if (m_b.mid(m_i, 11) != "\\*\\listtabl" && m_b.mid(m_i, 18) != "\\*\\listoverridetab") return false;
        const qsizetype open = m_i - 1, end = groupEnd(m_b, open);
        if (end < 0) return false;
        m_lists.read(m_b.mid(open, end - open));
        m_i = end;
        m_groupStart = false;
        return true;
    }

    // ---- tables. Everything that puts something into the text calls place() first
    void place()
    {
        if (m_rowOpen || (m_s.intbl && !m_afterRow)) {
            if (!m_table) enterTable();
            if (m_joined && m_grid) { m_cursor.insertBlock(QTextBlockFormat(), QTextCharFormat()); m_joined = false; }   // text in a cell that only continues another
            m_dirty = true;
        } else if (m_table) {
            leaveTable();
        }
    }

    void enterTable()
    {
        m_table = true;
        m_row = m_cell = 0;
        m_dirty = false;
        m_found.append(TablePlan());
        m_grid = nullptr;
        if (!m_plans) return;
        m_plan = m_plans->value(m_found.size() - 1);
        if (!m_plan.ok) { lose(u"tables"_s); return; }
        if (m_cursor.block().length() > 1) m_cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
        QTextTableFormat f = tableLook(m_plan.rows.constFirst().words);
        QList<QTextLength> widths;
        const RowDef &first = m_plan.rows.constFirst();
        bool percent = true;
        for (const RowDef &r : std::as_const(m_plan.rows))
            for (const CellDef &c : r.cells) percent = percent && c.percent > 0 && r.cells.size() == m_plan.edges.size() - 1;
        for (int i = 0; i + 1 < m_plan.edges.size(); ++i)
            widths << (percent ? QTextLength(QTextLength::PercentageLength, first.cells.at(i).percent / 50.0) : QTextLength(QTextLength::FixedLength, (m_plan.edges.at(i + 1) - m_plan.edges.at(i)) / kTwips));
        f.setColumnWidthConstraints(widths);
        if (percent) f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        f.setProperty(TableLeft, m_plan.edges.constFirst());
        m_cursor.setBlockFormat(QTextBlockFormat());
        m_grid = m_cursor.insertTable(int(m_plan.rows.size()), int(widths.size()), f);
        QHash<int, int> top;           // column -> the row its cell begins in
        m_places.clear();
        for (int r = 0; r < m_plan.rows.size(); ++r) {
            const RowDef &def = m_plan.rows.at(r);
            QList<std::pair<int, int>> at;   // of each cell in the file: row and column in the grid
            int from = 0;
            for (int i = 0; i < def.cells.size();) {
                int end = i;
                while (end + 1 < def.cells.size() && def.cells.at(end + 1).hMerged) ++end;
                const int to = m_plan.column(def.cells.at(end).right);
                if (!def.cells.at(i).vMerged) top[from] = r;
                if (to - from > 1) m_grid->mergeCells(r, from, 1, to - from);
                if (top.value(from) == r) m_grid->cellAt(r, from).setFormat(cellLook(def.cells.at(i).words, def.words));
                for (; i <= end; ++i) at << std::pair(top.value(from), from);
                from = to;
            }
            for (; from < widths.size(); ++from) {
                QTextTableCellFormat none = cellLook({}, def.words);
                none.setProperty(NoCell, true);
                m_grid->cellAt(r, from).setFormat(none);
                top.remove(from);
            }
            m_places << at;
        }
        // from the last row up, so a cell over three rows is merged once
        for (int r = int(m_plan.rows.size()) - 1; r > 0; --r)
            for (const auto &[row, column] : std::as_const(m_places.at(r)))
                if (row < r && m_grid->cellAt(r, column).row() == r) m_grid->mergeCells(row, column, r - row + 1, m_grid->cellAt(r, column).columnSpan());
        goToCell();
    }

    void goToCell()
    {
        if (!m_grid || m_row >= m_places.size() || m_cell >= m_places.at(m_row).size()) return;
        const auto [row, column] = m_places.at(m_row).at(m_cell);
        const QTextTableCell c = m_grid->cellAt(row, column);
        m_joined = row < m_row || m_plan.rows.at(m_row).cells.at(m_cell).hMerged;
        m_cursor = m_joined ? c.lastCursorPosition() : c.firstCursorPosition();
    }

    void leaveTable()
    {
        TablePlan &t = m_found.last();
        t.ok = t.ok && !m_rowOpen && !m_dirty;
        t.finish();
        if (m_grid) m_cursor.setPosition(m_grid->lastPosition() + 1);
        m_grid = nullptr;
        m_table = m_rowOpen = m_dirty = m_joined = false;
    }

    void cellEnd()
    {
        m_rowOpen = true;
        flush();
        if (!m_table) enterTable();
        if (m_grid) {
            if (!m_joined) paragraphFormat();
            if (m_cell < m_places.value(m_row).size()) {   // what is typed into it while it is empty looks like this
                const auto [row, column] = m_places.at(m_row).at(m_cell);
                QTextTableCell c = m_grid->cellAt(row, column);
                QTextCharFormat f = c.format();
                f.merge(typing(look()));
                c.setFormat(f);
            }
        }
        else { m_text += u'\t'; flush(); }
        m_listText.clear();
        ++m_cell;
        m_joined = m_dirty = false;
        goToCell();
    }

    void rowEnd()
    {
        m_rowOpen = true;
        flush();
        if (!m_table) enterTable();
        TablePlan &t = m_found.last();
        if (m_cell != m_def.cells.size() || m_dirty) t.ok = false;
        t.rows << m_def;
        if (!m_grid) { paragraphFormat(); m_cursor.insertBlock(QTextBlockFormat(), QTextCharFormat()); }
        ++m_row;
        m_cell = 0;
        m_rowOpen = m_dirty = false;
        m_afterRow = true;
        goToCell();
    }

    // \trowd ... \cellx4320 \cellx8640
    void definition(const QByteArray &w, bool has, int v)
    {
        const QByteArray number = has ? QByteArray::number(v) : QByteArray();
        if (w == "cellx") {
            m_cellDef.right = v;
            m_def.cells << std::exchange(m_cellDef, {});
        } else if (w == "trleft") { m_def.left = v; m_def.words += "\\trleft" + number; }
        else if (w == "irow" || w == "irowband" || w == "lastrow" || w == "trwWidth" || w == "trftsWidth") return;   // written anew
        else if (w == "clmgf" || w == "clvmgf") return;
        else if (w == "clmrg") m_cellDef.hMerged = true;
        else if (w == "clvmrg") m_cellDef.vMerged = true;
        else if (w == "clftsWidth") m_cellDef.percent = v == 2 ? std::max(1, m_cellDef.percent) : -1;
        else if (w == "clwWidth") { if (m_cellDef.percent >= 0) m_cellDef.percent = v; }
        else {
            const bool cell = w.startsWith("cl"), row = rowWord(w);
            if (cell || row) m_rowBorder = row;
            QByteArray word = '\\' + w + number;
            if (has && (w == "brdrcf" || w.endsWith("bpat") || w.endsWith("fpat")))
                if (const QColor c = color(v); c.isValid()) word = '\\' + w + c.name().toLatin1();
            (m_rowBorder ? m_def.words : m_cellDef.words) += word;
        }
    }

    void insert(const Blip &b)
    {
        place();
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
            if (w == "listtext") { m_s.dest = State::ListText; m_listText.clear(); return; }
            if (w == "fldrslt") { m_s.link = m_link; m_link.clear(); return; }
            if (harmlessGroups().contains(w)) { m_s.dest = State::Skip; return; }
            if (losses().contains(w)) {
                lose(losses().value(w));
                // the marker of a list item is text one can read; the rest isn't
                if (w != "pntext") m_s.dest = State::Skip;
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
        if (w == "tab" && m_s.dest == State::ListText) { m_listText += u'\t'; return; }
        if (m_s.dest == State::ListText) return;
        if (w == "trowd") { flush(); m_def = {}; m_cellDef = {}; m_rowBorder = true; m_inDef = true; m_afterRow = false; return; }
        if (m_inDef && (w == "cellx" || w.startsWith("cl") || w.startsWith("brdr") || rowWord(w))) { definition(w, has, v); return; }
        if (w == "pard" || w == "cell" || w == "row" || w == "intbl" || w == "par") m_inDef = false;
        if (w == "cell") { cellEnd(); return; }
        if (w == "row") { rowEnd(); return; }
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
            m_s.multiple = m_s.intbl = false;
            m_s.list = m_s.level = 0;
            m_s.tabs.clear();
            m_tab = QTextOption::LeftTab;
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
        else if (w == "intbl") { m_s.intbl = on; m_afterRow = false; }
        else if (w == "itap") { if (v > 1) lose(u"tables"_s); }
        else if (w == "ls") m_s.list = v;
        else if (w == "ilvl") m_s.level = std::clamp(v, 0, 8);
        else if (w == "tqr") m_tab = QTextOption::RightTab;
        else if (w == "tqc") m_tab = QTextOption::CenterTab;
        else if (w == "tqdec") m_tab = QTextOption::DelimiterTab;
        else if (w == "tx") { m_s.tabs << QTextOption::Tab(v, std::exchange(m_tab, QTextOption::LeftTab), QLocale().decimalPoint().at(0)); }
        else if (w == "tb" || w.startsWith("tl")) lose(u"tab stops"_s);
        else if (losses().contains(w)) { if (on) lose(losses().value(w)); if (w == "nestcell") text(u"\t"_s); if (w == "nestrow" || w == "sect" || w == "page") paragraph(); }
        else if (!harmless(w)) lose(u"other formatting"_s);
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
        case State::ListText: m_listText += s; return;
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
        place();
        m_cursor.insertText(m_text, look());
        m_text.clear();
    }

    QTextCharFormat look() const
    {
        QTextCharFormat f;
        const QString name = m_fonts.value(m_s.font).family;
        // Cocoa names the face itself: "Helvetica-Bold" with \b
        const Face face = Rtf::face(name.isEmpty() ? u"Helvetica"_s : name);
        f.setFontFamilies({face.family});
        if (face.family != name && !name.isEmpty()) f.setProperty(FaceName, name);
        f.setFontPointSize(m_s.size * m_scale);
        if (face.weight != QFont::Normal) f.setFontWeight(face.weight);
        else if (m_s.bold) f.setFontWeight(QFont::Bold);
        if (m_s.italic || face.italic) f.setFontItalic(true);
        if (m_s.underline) f.setFontUnderline(true);
        if (m_s.strike) f.setFontStrikeOut(true);
        if (m_s.script != QTextCharFormat::AlignNormal) f.setVerticalAlignment(m_s.script);
        // black is the default, so it follows Dark Mode like TextEdit's
        if (const QColor c = color(m_s.color); c.isValid() && c != QColor(Qt::black)) f.setForeground(c);
        if (const QColor c = color(m_s.back); c.isValid() && c != QColor(Qt::white)) f.setBackground(c);
        if (!m_s.link.isEmpty()) { f.setAnchor(true); f.setAnchorHref(m_s.link); f.setFontUnderline(true); }
        return f;
    }

    // the list this paragraph belongs to; false = none this editor can keep
    bool joinList()
    {
        const auto over = m_lists.overrides.constFind(m_s.list);
        if (m_s.list <= 0 || over == m_lists.overrides.cend()) return false;
        const QList<ListLevel> levels = m_lists.lists.value(over->first);
        if (m_s.level >= levels.size()) return false;
        const ListLevel &l = levels.at(m_s.level);
        bool known = false;
        const auto style = styleOf(l, &known);
        if (!known) return false;
        if (l.odd || over->second) lose(u"lists"_s);
        m_open.removeIf([this](auto it) { return it.key().first == m_s.list && it.key().second > m_s.level; });   // what is inside starts over
        QTextList *&list = m_open[{m_s.list, m_s.level}];
        if (list) { list->add(m_cursor.block()); return true; }
        QTextListFormat f;
        f.setStyle(style);
        f.setIndent(m_s.level + 1);
        if (l.nfc == 23) {
            if (style == QTextListFormat::ListDisc && l.before != QChar(0x2022)) f.setProperty(Marker, l.before);
        } else {
            f.setNumberPrefix(l.before);
            f.setNumberSuffix(l.after);
            f.setStart(l.start);
        }
        list = m_cursor.createList(f);
        return true;
    }

    void paragraphFormat()
    {
        m_cursor.setBlockFormat(QTextBlockFormat());
        const bool list = joinList();
        if (!list && m_s.list > 0) lose(u"lists"_s);
        if (!list && !m_listText.isEmpty()) {   // its marker stays as text
            lose(u"lists"_s);
            QTextCursor start(m_cursor.block());
            start.insertText(m_listText, look());
        }
        m_listText.clear();
        QTextBlockFormat b = m_cursor.blockFormat();
        b.setAlignment(m_s.align);
        const qreal inside = list ? kIndent * (m_s.level + 1) : 0;
        if (m_s.left / kTwips != inside) b.setLeftMargin(m_s.left / kTwips - inside);
        if (m_s.right) b.setRightMargin(m_s.right / kTwips);
        if (list) b.setProperty(ListFirst, m_s.first);
        else if (m_s.first) b.setTextIndent(m_s.first / kTwips);
        if (!m_s.tabs.isEmpty()) {   // Qt counts them from where the paragraph begins
            QList<QTextOption::Tab> tabs = m_s.tabs;
            for (auto &t : tabs) t.position = (t.position - m_s.left) / kTwips;
            b.setTabPositions(tabs);
        }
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
        place();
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
    Lists m_lists;
    QHash<std::pair<int, int>, QTextList *> m_open;   // \ls and \ilvl
    QString m_listText;
    QTextOption::TabType m_tab = QTextOption::LeftTab;
    // tables
    const QList<TablePlan> *m_plans;
    QList<TablePlan> m_found;
    TablePlan m_plan;
    RowDef m_def;
    CellDef m_cellDef;
    bool m_inDef = false, m_rowBorder = true, m_table = false, m_rowOpen = false, m_afterRow = false, m_dirty = false, m_joined = false;
    int m_row = 0, m_cell = 0;
    QTextTable *m_grid = nullptr;
    QList<QList<std::pair<int, int>>> m_places;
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
    Reader first(bytes, doc, pointScale);
    const Read r = first.run();
    const QList<TablePlan> tables = first.tables();
    return r.ok && !tables.isEmpty() ? Reader(bytes, doc, pointScale, &tables).run() : r;
}

Face face(const QString &name)
{
    const qsizetype dash = name.lastIndexOf(u'-');
    if (dash <= 0) return {name};
    QString s = name.mid(dash + 1).toLower().remove(u' ');
    Face f;
    for (const QString &slant : {u"italic"_s, u"oblique"_s})
        if (s.contains(slant)) { f.italic = true; s.remove(slant); }
    if (s.endsWith(u"mt")) s.chop(2);
    static const QHash<QString, int> weights{{QString(), 400}, {u"regular"_s, 400}, {u"roman"_s, 400}, {u"thin"_s, 100}, {u"extralight"_s, 200}, {u"ultralight"_s, 200}, {u"light"_s, 300},
        {u"medium"_s, 500}, {u"semibold"_s, 600}, {u"demibold"_s, 600}, {u"bold"_s, 700}, {u"extrabold"_s, 800}, {u"heavy"_s, 800}, {u"black"_s, 900}};
    const auto w = weights.constFind(s);
    if (w == weights.cend()) return {name};
    f.weight = *w;
    f.family = name.first(dash);
    static const QHash<QString, QString> families = [] {   // "HelveticaNeue" is called "Helvetica Neue" here
        QHash<QString, QString> h;
        for (const QString &n : QFontDatabase::families()) h.insert(QString(n).remove(u' ').toLower(), n);
        return h;
    }();
    f.family = families.value(QString(f.family).remove(u' ').toLower(), f.family);
    return f;
}

static QString fontName(const QTextCharFormat &f, const QString &family)
{
    const int weight = f.fontWeight();
    if (const QString name = f.stringProperty(FaceName); !name.isEmpty())
        if (const Face is = face(name); is.family == family && (is.weight == weight || (is.weight == 400 && weight == 700)) && (!is.italic || f.fontItalic())) return name;
    static const QHash<int, QString> names{{100, u"Thin"_s}, {200, u"ExtraLight"_s}, {300, u"Light"_s}, {500, u"Medium"_s}, {600, u"SemiBold"_s}, {800, u"ExtraBold"_s}, {900, u"Black"_s}};
    const auto n = names.constFind(weight);
    return n == names.cend() ? family : family + u'-' + *n + (f.fontItalic() ? u"Italic"_s : QString());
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

    // colours in a table's words: #rrggbb -> the number in this file's table
    const auto indexed = [&](QByteArray words) {
        for (qsizetype i; (i = words.indexOf('#')) >= 0;) words.replace(i, 7, colorIndex(QColor(QString::fromLatin1(words.mid(i, 7)))));
        return words;
    };

    QByteArray body;
    QList<const QTextList *> lists;
    const auto paragraph = [&](const QTextBlock &b, bool inTable) {
        const QTextBlockFormat p = b.blockFormat();
        const QTextList *list = b.textList();
        const qreal left = p.leftMargin() + kIndent * (p.indent() + (list ? list->format().indent() : 0));
        body += inTable ? "\\pard\\intbl\\itap1" : "\\pard";
        QList<QTextOption::Tab> tabs = p.tabPositions();
        for (auto &t : tabs) t.position += left;
        if (list && tabs.isEmpty()) tabs = {QTextOption::Tab(left - 25, QTextOption::LeftTab), QTextOption::Tab(left, QTextOption::LeftTab)};   // as macOS's TextEdit
        for (const QTextOption::Tab &t : std::as_const(tabs))
            body += (t.type == QTextOption::RightTab ? "\\tqr" : t.type == QTextOption::CenterTab ? "\\tqc" : t.type == QTextOption::DelimiterTab ? "\\tqdec" : "") + QByteArray("\\tx") + twips(t.position);
        const Qt::Alignment a = p.alignment() & Qt::AlignHorizontal_Mask;
        body += a & Qt::AlignRight ? "\\qr" : a & Qt::AlignHCenter ? "\\qc" : a & Qt::AlignJustify ? "\\qj" : "\\ql";
        if (left) body += "\\li" + twips(left);
        if (p.rightMargin()) body += "\\ri" + twips(p.rightMargin());
        if (list) body += "\\fi" + (p.hasProperty(ListFirst) ? QByteArray::number(p.intProperty(ListFirst)) : twips(-left));
        else if (p.textIndent()) body += "\\fi" + twips(p.textIndent());
        if (p.topMargin()) body += "\\sb" + twips(p.topMargin());
        if (p.bottomMargin()) body += "\\sa" + twips(p.bottomMargin());
        if (p.lineHeightType() == QTextBlockFormat::ProportionalHeight && p.lineHeight() != 100)
            body += "\\sl" + QByteArray::number(qRound(p.lineHeight() * 2.4)) + "\\slmult1";
        else if (p.lineHeightType() == QTextBlockFormat::MinimumHeight) body += "\\sl" + twips(p.lineHeight()) + "\\slmult0";
        else if (p.lineHeightType() == QTextBlockFormat::FixedHeight) body += "\\sl-" + twips(p.lineHeight()) + "\\slmult0";
        if (list) {
            if (!lists.contains(list)) lists << list;
            body += "\\ls" + QByteArray::number(lists.indexOf(list) + 1) + "\\ilvl" + QByteArray::number(std::clamp(list->format().indent(), 1, 9) - 1)
                + "\n{\\listtext\\tab " + escaped(marker(b)) + "\\tab }";
        }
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
            QByteArray run = "\\f" + fontIndex(fontName(f, families.isEmpty() ? doc->defaultFont().families().value(0, u"Helvetica"_s) : families.first()))
                + "\\fs" + QByteArray::number(std::max(2, qRound(size * 2)));
            if (f.fontWeight() >= QFont::DemiBold) run += "\\b";
            if (f.fontItalic()) run += "\\i";
            const bool link = f.isAnchor() && !f.anchorHref().isEmpty();
            if (f.fontUnderline() && !link) run += "\\ul";
            if (f.fontStrikeOut()) run += "\\strike";
            if (f.verticalAlignment() == QTextCharFormat::AlignSuperScript) run += "\\super";
            if (f.verticalAlignment() == QTextCharFormat::AlignSubScript) run += "\\sub";
            if (f.foreground().style() == Qt::SolidPattern && !link) run += "\\cf" + colorIndex(f.foreground().color());
            if (f.background().style() == Qt::SolidPattern && !f.hasProperty(CellWords)) run += "\\cb" + colorIndex(f.background().color());
            const QByteArray text = "{" + run + ' ' + escaped(frag.text()) + "}";
            if (link) {
                QString href = f.anchorHref();
                href.remove(u'"');
                body += "{\\field{\\*\\fldinst{HYPERLINK \"" + escaped(href) + "\"}}{\\fldrslt " + text + "}}";
            } else {
                body += text;
            }
        }
    };
    const auto table = [&](const QTextTable *t) {
        // the columns' right edges
        QList<int> edges{t->format().intProperty(TableLeft)};
        const QList<QTextLength> widths = t->format().columnWidthConstraints();
        const qreal page = 432;        // what per cent count from in programs that don't know them: six inches
        bool percent = widths.size() == t->columns();
        qreal whole = 0, at = edges.constFirst();
        for (const QTextLength &w : widths) { percent = percent && w.type() == QTextLength::PercentageLength; whole += w.rawValue(); }
        const bool fixed = widths.size() == t->columns() && !percent && std::all_of(widths.begin(), widths.end(), [](const QTextLength &w) { return w.type() == QTextLength::FixedLength; });
        for (int c = 0; c < t->columns(); ++c) {
            at += kTwips * (fixed ? widths.at(c).rawValue() : percent ? widths.at(c).rawValue() / 100 * page : page / t->columns());
            edges << std::max(edges.constLast() + 21, qRound(at));
        }
        const auto grey = [&] { return colorIndex(QColor(0xBF, 0xBF, 0xBF)); };
        for (int r = 0; r < t->rows(); ++r) {
            QByteArray words;
            for (int c = 0; c < t->columns() && words.isEmpty(); ++c)
                if (const QTextTableCell cell = t->cellAt(r, c); cell.row() == r || r == 0) words = cell.format().property(RowWords).toByteArray();
            for (int c = 0; c < t->columns() && words.isEmpty(); ++c) words = t->cellAt(r, c).format().property(RowWords).toByteArray();
            body += "\\trowd" + (words.isEmpty() ? "\\trgaph108" + (edges.constFirst() ? "\\trleft" + QByteArray::number(edges.constFirst()) : QByteArray()) : indexed(words));
            if (percent) body += "\\trftsWidth2\\trwWidth" + QByteArray::number(qRound(whole * 50));
            body += '\n';
            for (int c = 0; c < t->columns();) {
                const QTextTableCell cell = t->cellAt(r, c);
                const int end = cell.column() + cell.columnSpan();
                if (!filler(cell)) {
                    const QTextCharFormat f = cell.format();
                    const QByteArray own = f.property(CellWords).toByteArray();
                    if (!own.isEmpty()) {
                        body += indexed(own);
                    } else if (!f.hasProperty(CellWords)) {   // from a web page
                        const bool lines = t->format().border() > 0 || f.hasProperty(QTextFormat::TableCellTopBorder) || f.hasProperty(QTextFormat::TableCellBottomBorder);
                        for (const char *side : {"\\clbrdrt", "\\clbrdrl", "\\clbrdrb", "\\clbrdrr"}) body += lines ? side + QByteArray("\\brdrs\\brdrw20\\brdrcf") + grey() : QByteArray();
                        if (f.background().style() == Qt::SolidPattern) body += "\\clcbpat" + colorIndex(f.background().color());
                    }
                    if (cell.rowSpan() > 1) body += cell.row() == r ? "\\clvmgf" : "\\clvmrg";
                    if (percent && cell.columnSpan() == 1) body += "\\clftsWidth2\\clwWidth" + QByteArray::number(qRound(widths.at(c).rawValue() * 50));
                    else body += "\\clftsWidth3\\clwWidth" + QByteArray::number(edges.at(end) - edges.at(c));
                    body += "\\cellx" + QByteArray::number(edges.at(end)) + '\n';
                }
                c = end;
            }
            for (int c = 0; c < t->columns();) {
                const QTextTableCell cell = t->cellAt(r, c);
                c = cell.column() + cell.columnSpan();
                if (filler(cell)) continue;
                if (cell.row() == r) {
                    const QList<Piece> inside = pieces(cell);
                    for (qsizetype i = 0; i < inside.size(); ++i) {
                        if (i) body += "\\par\n";
                        paragraph(inside.at(i).block, true);
                    }
                } else {
                    body += "\\pard\\intbl\\itap1 ";
                }
                body += "\\cell\n";
            }
            body += "\\row\n";
        }
    };
    const QList<Piece> all = pieces(doc);
    for (qsizetype i = 0; i < all.size(); ++i) {
        if (all.at(i).table) { table(all.at(i).table); continue; }
        paragraph(all.at(i).block, false);
        if (i + 1 < all.size()) body += "\\par\n";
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
    out += "}\n";
    if (!lists.isEmpty()) {
        QByteArray table, overrides;
        for (qsizetype i = 0; i < lists.size(); ++i) {
            const QTextListFormat f = lists.at(i)->format();
            const int deep = std::clamp(f.indent(), 1, 9), nfc = numberFormat(f.style());
            const QByteArray id = QByteArray::number(i + 1);
            table += "{\\list\\listtemplateid" + id + "\\listhybrid";
            for (int l = 1; l <= deep; ++l) {   // those above it are never used: every list here is one of its own
                const QByteArray left = twips(kIndent * l), kind = QByteArray::number(l == deep ? nfc : 23);
                table += "{\\listlevel\\levelnfc" + kind + "\\levelnfcn" + kind + "\\leveljc0\\leveljcn0\\levelfollow0\\levelstartat" + QByteArray::number(l == deep && nfc != 23 ? f.start() : 1)
                    + "\\levelspace360\\levelindent0{\\leveltext\\leveltemplateid" + QByteArray::number(l);
                if (l < deep || nfc == 23) {
                    const QString m = f.stringProperty(Marker);
                    const QString bullet = l < deep ? QString(QChar(0x2022)) : !m.isEmpty() ? m : QString(QChar(f.style() == QTextListFormat::ListCircle ? 0x25E6 : f.style() == QTextListFormat::ListSquare ? 0x25AA : 0x2022));
                    table += "\\'01" + escaped(bullet) + ";}{\\levelnumbers;}";
                } else {
                    const QString before = f.numberPrefix(), after = f.hasProperty(QTextFormat::ListNumberSuffix) ? f.numberSuffix() : u"."_s;
                    const auto hex = [](qsizetype n) -> QByteArray { return "\\'" + QByteArray::number(n, 16).rightJustified(2, '0'); };
                    table += hex(before.size() + after.size() + 1) + escaped(before) + hex(deep - 1) + escaped(after) + ";}{\\levelnumbers" + hex(before.size() + 1) + ";}";
                }
                table += "\\fi-360\\li" + left + "\\lin" + left + " }";
            }
            table += "{\\listname ;}\\listid" + id + "}\n";
            overrides += "{\\listoverride\\listid" + id + "\\listoverridecount0\\ls" + id + "}";
        }
        out += "{\\*\\listtable" + table + "}\n{\\*\\listoverridetable" + overrides + "}\n";
    }
    return out + body + "}\n";
}

QString outline(const QTextDocument *doc)
{
    QString out;
    const auto paragraph = [&out](const QTextBlock &b) {
        if (b.textList()) out += QChar(0xFDD2) + QString::number(b.textList()->format().indent()) + marker(b) + QChar(0xFDD3);
        out += b.text().remove(QChar(0xFFFC)) + QChar(0x2029);
    };
    for (const Piece &p : pieces(doc)) {
        if (!p.table) { paragraph(p.block); continue; }
        for (int r = 0; r < p.table->rows(); ++r) {
            out += QChar(0xFDD0);
            for (int c = 0; c < p.table->columns();) {
                const QTextTableCell cell = p.table->cellAt(r, c);
                c = cell.column() + cell.columnSpan();
                if (filler(cell)) continue;
                out += cell.row() == r ? u'|' : u'^';
                if (cell.row() == r) for (const Piece &i : pieces(cell)) paragraph(i.block);
            }
            out += QChar(0xFDD1);
        }
    }
    return out;
}

QString plainText(const QTextDocument *doc)
{
    QStringList lines;
    const auto line = [](const QTextBlock &b) -> QString {
        return (b.textList() ? QString(u'\t').repeated(b.textList()->format().indent() - 1) + marker(b) + u' ' : QString()) + b.text().remove(QChar(0xFFFC));
    };
    for (const Piece &p : pieces(doc)) {
        if (!p.table) { lines << line(p.block); continue; }
        for (int r = 0; r < p.table->rows(); ++r) {
            QStringList cells;
            for (int c = 0; c < p.table->columns();) {
                const QTextTableCell cell = p.table->cellAt(r, c);
                c = cell.column() + cell.columnSpan();
                if (filler(cell)) continue;
                QStringList inside;
                if (cell.row() == r) for (const Piece &i : pieces(cell)) inside << line(i.block);
                cells << inside.join(u' ');
            }
            lines << cells.join(u'\t');
        }
    }
    return lines.join(QChar(0x2029));   // as QTextDocument::toRawText has it
}

// Qt hands what a cell looks like on to the text that is typed into it
QTextCharFormat typing(const QTextCharFormat &in)
{
    QTextCharFormat f;
    for (const int p : {int(QTextFormat::FontFamilies), int(QTextFormat::FontPointSize), int(QTextFormat::FontWeight), int(QTextFormat::FontItalic), int(QTextFormat::TextUnderlineStyle),
                        int(QTextFormat::FontUnderline), int(QTextFormat::FontStrikeOut), int(QTextFormat::ForegroundBrush), int(FaceName)})
        if (in.hasProperty(p)) f.setProperty(p, in.property(p));
    return f;
}

QTextTable *insertTable(QTextCursor &cursor, int rows, int columns)
{
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    const QTextCharFormat text = cursor.charFormat();
    if (cursor.block().length() > 1) {                    // the table stands between two paragraphs
        if (!cursor.atBlockStart()) cursor.insertBlock();
        if (cursor.block().length() > 1) { cursor.insertBlock(); cursor.movePosition(QTextCursor::PreviousBlock); }
    }
    cursor.setBlockFormat(QTextBlockFormat());
    QTextTableFormat f = tableLook({});
    f.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    f.setColumnWidthConstraints(QList<QTextLength>(columns, QTextLength(QTextLength::PercentageLength, 100.0 / columns)));
    QTextTable *t = cursor.insertTable(rows, columns, f);
    QByteArray cell = "\\clvertalt";
    for (const char *side : {"\\clbrdrt", "\\clbrdrl", "\\clbrdrb", "\\clbrdrr"}) cell += side + QByteArray("\\brdrs\\brdrw20\\brdrcf#bfbfbf");
    cell += "\\clpadl100\\clpadfl3\\clpadr100\\clpadfr3";
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c) {
            QTextTableCellFormat look = cellLook(cell, "\\trgaph100");
            look.merge(typing(text));
            t->cellAt(r, c).setFormat(look);
        }
    cursor.endEditBlock();
    cursor = t->cellAt(0, 0).firstCursorPosition();
    return t;
}

void dressCells(QTextTable *t)
{
    const auto known = [t](int r, int c) { return r >= 0 && c >= 0 && r < t->rows() && c < t->columns() && t->cellAt(r, c).format().hasProperty(CellWords); };
    for (int r = 0; r < t->rows(); ++r)
        for (int c = 0; c < t->columns(); ++c) {
            if (known(r, c)) continue;
            int from = r - 1;                          // the row above, which is dressed by now; else the next one that is
            if (!known(from, c)) for (from = r + 1; from < t->rows() && !known(from, c); ++from) { }
            const int row = known(from, c) ? from : r;
            int column = c;
            if (row == r) for (column = c - 1; column >= 0 && !known(r, column); --column) { }
            if (!known(row, column)) continue;
            QTextCharFormat f = t->cellAt(row, column).format();
            f.clearProperty(QTextFormat::TableCellRowSpan);
            f.clearProperty(QTextFormat::TableCellColumnSpan);
            f.clearProperty(NoCell);
            t->cellAt(r, c).setFormat(f);
        }
}

void evenColumns(QTextTable *table)
{
    QTextTableFormat f = table->format();
    QList<QTextLength> w = f.columnWidthConstraints();
    if (w.size() != table->columns() || std::any_of(w.begin(), w.end(), [](const QTextLength &l) { return l.type() != QTextLength::PercentageLength; })) return;
    w.fill(QTextLength(QTextLength::PercentageLength, 100.0 / table->columns()));
    f.setColumnWidthConstraints(w);
    table->setFormat(f);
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
