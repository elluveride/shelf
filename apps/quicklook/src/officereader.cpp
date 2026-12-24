#include "officereader.h"

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <new>
#include <sys/resource.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace Office
{
namespace
{

struct Failure {
    QString reason;
};

const QString kDamaged = u"It may be damaged or use a format that Quick Look doesn’t recognize."_s;

// The zip, read from the start for every entry asked for. Unpacked bytes are counted over all of them.
class Package
{
public:
    Package(const QString &path, const Limits &limits) : m_path(QFile::encodeName(path)), m_limits(limits) {}

    // Hands the entry to `sink` in pieces until it returns false. False = no such entry.
    bool stream(const QString &name, const std::function<bool(const QByteArray &)> &sink)
    {
        archive *a = archive_read_new();
        const std::unique_ptr<archive, void (*)(archive *)> hold(a, [](archive *x) { archive_read_free(x); });
        archive_read_support_format_zip(a);
        if (archive_read_open_filename(a, m_path.constData(), 1 << 16) != ARCHIVE_OK) throw Failure{kDamaged};
        archive_entry *e = nullptr;
        for (int n = 0;; ++n) {
            const int r = archive_read_next_header(a, &e);
            if (r == ARCHIVE_EOF) return false;
            if (r != ARCHIVE_OK && r != ARCHIVE_WARN) throw Failure{kDamaged};
            if (n >= m_limits.entries) throw Failure{u"It holds too many files to be previewed."_s};
            const char *raw = archive_entry_pathname_utf8(e);
            if (!raw) raw = archive_entry_pathname(e);
            QString entry = QString::fromUtf8(raw);
            if (entry.startsWith(u'/')) entry.remove(0, 1);
            if (entry.compare(name, Qt::CaseInsensitive) != 0) continue;
            if (archive_entry_is_encrypted(e)) throw Failure{u"It’s protected with a password."_s};
            QByteArray buffer(1 << 16, Qt::Uninitialized);
            for (;;) {
                const la_ssize_t got = archive_read_data(a, buffer.data(), size_t(buffer.size()));
                if (got == 0) return true;
                if (got < 0) throw Failure{kDamaged};
                m_unpacked += got;
                if (m_unpacked > m_limits.unpacked) throw Failure{u"It’s too large to be previewed."_s};
                if (!sink(QByteArray::fromRawData(buffer.constData(), got))) return true;
            }
        }
    }

    // Reads the entry as XML. `handle` gets every start element, end element and text; it returns false to stop.
    // Truncated or broken XML ends quietly after what could be read when `lenient`.
    bool xml(const QString &name, const std::function<bool(QXmlStreamReader &)> &handle, bool lenient = true)
    {
        QXmlStreamReader x;
        x.setEntityExpansionLimit(64);
        bool stopped = false, any = false;
        const auto pump = [&] {
            while (!x.atEnd()) {
                const auto token = x.readNext();
                if (token == QXmlStreamReader::DTD || token == QXmlStreamReader::EntityReference) throw Failure{kDamaged};
                if (token == QXmlStreamReader::Invalid) break;
                if (token == QXmlStreamReader::StartElement) {
                    any = true;
                    if (++m_depth > 400) throw Failure{kDamaged};
                } else if (token == QXmlStreamReader::EndElement) --m_depth;
                if (!handle(x)) { stopped = true; return false; }
            }
            return x.error() == QXmlStreamReader::NoError || x.error() == QXmlStreamReader::PrematureEndOfDocumentError;
        };
        m_depth = 0;
        const bool found = stream(name, [&](const QByteArray &piece) { x.addData(QByteArray(piece.constData(), piece.size())); return pump(); });
        if (!found) return false;
        if (!stopped && x.error() != QXmlStreamReader::NoError && (!lenient || !any)) throw Failure{kDamaged};
        return true;
    }

    // relationship id -> entry, of the part `part` ("xl/workbook.xml")
    QHash<QString, QString> relations(const QString &part)
    {
        QHash<QString, QString> out;
        const QString dir = part.left(part.lastIndexOf(u'/') + 1);
        xml(dir + u"_rels/"_s + part.mid(dir.size()) + u".rels"_s, [&](QXmlStreamReader &x) {
            if (x.isStartElement() && x.name() == u"Relationship" && x.attributes().value("TargetMode"_L1) != u"External") {
                QString target = x.attributes().value("Target"_L1).toString();
                target = target.startsWith(u'/') ? target.mid(1) : dir + target;
                QStringList clean;                      // "ppt/slides/../media/x"
                for (const QString &s : target.split(u'/', Qt::SkipEmptyParts)) {
                    if (s == u"..") { if (!clean.isEmpty()) clean.removeLast(); }
                    else if (s != u".") clean.append(s);
                }
                out.insert(x.attributes().value("Id"_L1).toString(), clean.join(u'/'));
            }
            return out.size() < 5000;
        });
        return out;
    }

private:
    QByteArray m_path;
    const Limits &m_limits;
    qint64 m_unpacked = 0;
    int m_depth = 0;
};

QString attribute(const QXmlStreamReader &x, QLatin1StringView name)   // whatever its namespace prefix is
{
    for (const QXmlStreamAttribute &a : x.attributes())
        if (a.name() == name) return a.value().toString();
    return {};
}

bool isOn(const QXmlStreamReader &x)   // <w:b/> and <w:b w:val="1"/>, not <w:b w:val="0"/>
{
    const QString v = attribute(x, "val"_L1);
    return v != u"0" && v != u"false" && v != u"none" && v != u"off";
}

// Paragraphs and tables as HTML that holds nothing but what is written here: every text is escaped, no attribute takes one
class Html
{
public:
    explicit Html(const Limits &l) : m_limits(l) {}
    QString out;
    bool full = false;

    bool text(const QString &s, bool bold, bool italic, bool underline, bool strike)
    {
        m_chars += s.size();
        if (m_chars > m_limits.text) { full = true; return false; }
        // Tags only where the look changes, and each change counts as text: Word splits a line into many runs, and laying
        // out hundreds of thousands of pieces would hold up Quick Look itself for half a minute.
        if (const int look = bold | italic << 1 | underline << 2 | strike << 3; look != m_look) {
            setLook(look);
            m_chars += 10;
        }
        for (qsizetype at = 0; at < s.size();) {
            // one endless line takes many times longer to lay out than the same text in pieces
            if (m_length >= kLine && !m_cells) {
                const int now = m_look;
                setLook(0);
                out += u"<p>"_s + std::exchange(m_paragraph, {}) + u"</p>\n"_s;
                setLook(now);
                m_length = 0;
                if (++m_blocks > m_limits.blocks) { full = true; return false; }
            }
            const QString piece = s.mid(at, m_cells ? s.size() : kLine - m_length);
            m_paragraph += piece.toHtmlEscaped().replace(u'\n', u"<br/>"_s).replace(u'\t', u"&nbsp;&nbsp;&nbsp;&nbsp;"_s);
            m_length += int(piece.size());
            at += piece.size();
        }
        return true;
    }
    // tag: "p", "h1".."h4", "title", "li"
    void endParagraph(QString tag, int indent = 0)
    {
        setLook(0);
        m_length = 0;
        if (++m_blocks > m_limits.blocks) full = true;
        if (tag == u"li") {
            m_paragraph = QString(4 * std::clamp(indent, 0, 8), QChar(0xa0)) + u"•&nbsp;&nbsp;"_s + m_paragraph;
            tag = u"p"_s;
        }
        if (tag == u"title") tag = u"h1"_s;
        if (m_cells) {   // inside a table cell paragraphs are lines
            if (!m_cell.isEmpty() && !m_paragraph.isEmpty()) m_cell += u"<br/>"_s;
            m_cell += tag.startsWith(u'h') ? u"<b>"_s + m_paragraph + u"</b>"_s : m_paragraph;
        } else out += u'<' + tag + u'>' + (m_paragraph.isEmpty() ? u"&nbsp;"_s : m_paragraph) + u"</"_s + tag + u">\n"_s;
        m_paragraph.clear();
    }
    void beginTable()
    {
        if (++m_tables == 1) out += u"<table border=\"1\" cellspacing=\"0\" cellpadding=\"5\" style=\"border-collapse: collapse\">\n"_s;
    }
    void endTable() { if (m_tables > 0 && --m_tables == 0) out += u"</table><p></p>\n"_s; }
    void beginRow() { if (m_tables == 1) { out += u"<tr>"_s; m_columns = 0; } }
    void endRow() { if (m_tables == 1) out += u"</tr>\n"_s; if (++m_blocks > m_limits.blocks) full = true; }
    void beginCell() { if (++m_cells == 1) { m_cell.clear(); m_span = 1; } }   // a table in a cell: its text stays in that cell
    void span(int n) { if (m_cells == 1) m_span = std::clamp(n, 1, kColumns); }
    void endCell()
    {
        if (m_cells > 0 && --m_cells == 0) {
            // no wider than Word makes them; the table's grid is what costs time, however little is in it
            m_span = std::min(m_span, kColumns - m_columns);
            m_total += std::max(1, m_span);
            if (m_total > m_limits.cells) full = true;
            if (m_span < 1) return;
            m_columns += m_span;
            out += (m_span > 1 ? u"<td colspan=\"%1\">"_s.arg(m_span) : u"<td>"_s) + (m_cell.isEmpty() ? u"&nbsp;"_s : m_cell) + u"</td>"_s;
        }
    }
    // after a limit or broken XML: what is open gets closed
    void close()
    {
        if (!m_paragraph.isEmpty()) endParagraph(u"p"_s);
        if (m_cells) { m_cells = 1; endCell(); out += u"</tr>"_s; }
        if (m_tables) { m_tables = 1; endTable(); }
    }

private:
    void setLook(int look)
    {
        static constexpr const char *tags[] = {"b", "i", "u", "s"};
        for (int i = 3; i >= 0; --i) if (m_look >> i & 1) m_paragraph += u"</"_s + QLatin1StringView(tags[i]) + u'>';
        for (int i = 0; i < 4; ++i) if (look >> i & 1) m_paragraph += u'<' + QLatin1StringView(tags[i]) + u'>';
        m_look = look;
    }
    static constexpr int kColumns = 63, kLine = 10000;
    const Limits &m_limits;
    QString m_paragraph, m_cell;
    int m_look = 0, m_length = 0, m_columns = 0, m_total = 0;
    qint64 m_chars = 0;
    int m_blocks = 0, m_tables = 0, m_cells = 0, m_span = 1;
};

// ---------------------------------------------------------------- Word
QJsonObject readDocument(Package &zip, const Limits &limits)
{
    QHash<QString, QString> kind;   // style id -> tag
    zip.xml(u"word/styles.xml"_s, [&, id = QString()](QXmlStreamReader &x) mutable {
        if (!x.isStartElement()) return true;
        if (x.name() == u"style") id = attribute(x, "styleId"_L1);
        else if (x.name() == u"name" && !id.isEmpty()) {
            const QString n = attribute(x, "val"_L1).toLower();
            if (n == u"title") kind.insert(id, u"title"_s);
            else if (n.startsWith(u"heading ")) kind.insert(id, u'h' + QString::number(std::clamp(n.mid(8).toInt(), 1, 4)));
            else if (n.startsWith(u"list ")) kind.insert(id, u"li"_s);
        }
        return kind.size() < 5000;
    });
    Html html(limits);
    QString tag = u"p"_s;
    int indent = 0, skip = 0;
    bool bold = false, italic = false, underline = false, strike = false, inText = false, inRun = false;
    bool body = false;
    const bool found = zip.xml(u"word/document.xml"_s, [&](QXmlStreamReader &x) {
        const auto n = x.name();
        if (x.isStartElement()) {
            // the old form of a drawing beside the new one, and text that was deleted while changes were tracked
            if (skip || n == u"Fallback" || n == u"del" || n == u"moveFrom") { ++skip; return true; }
            if (n == u"body") body = true;
            else if (n == u"p") { tag = u"p"_s; indent = 0; }
            else if (n == u"pStyle") tag = kind.value(attribute(x, "val"_L1), tag);
            else if (n == u"numPr") { if (tag == u"p") tag = u"li"_s; }
            else if (n == u"ilvl") indent = attribute(x, "val"_L1).toInt();
            else if (n == u"r") { inRun = true; bold = italic = underline = strike = false; }
            else if (inRun && n == u"b") bold = isOn(x);
            else if (inRun && n == u"i") italic = isOn(x);
            else if (inRun && n == u"u") underline = isOn(x);
            else if (inRun && n == u"strike") strike = isOn(x);
            else if (n == u"t") inText = true;
            else if (inRun && n == u"tab") html.text(u"\t"_s, false, false, false, false);
            else if (n == u"br" || n == u"cr") html.text(u"\n"_s, false, false, false, false);
            else if (n == u"noBreakHyphen") html.text(u"-"_s, bold, italic, underline, strike);
            else if (n == u"tbl") html.beginTable();
            else if (n == u"tr") html.beginRow();
            else if (n == u"tc") html.beginCell();
            else if (n == u"gridSpan") html.span(attribute(x, "val"_L1).toInt());
        } else if (x.isEndElement()) {
            if (skip) { --skip; return true; }
            if (n == u"t") inText = false;
            else if (n == u"r") inRun = false;
            else if (n == u"p") html.endParagraph(tag, indent);
            else if (n == u"tc") html.endCell();
            else if (n == u"tr") html.endRow();
            else if (n == u"tbl") html.endTable();
        } else if (x.isCharacters() && inText && !skip) html.text(x.text().toString(), bold, italic, underline, strike);
        return !html.full;
    });
    if (!found || !body) throw Failure{kDamaged};
    html.close();
    return {{u"format"_s, u"document"_s}, {u"html"_s, html.out}, {u"truncated"_s, html.full}};
}

// ---------------------------------------------------------------- PowerPoint
QJsonObject readSlides(Package &zip, const Limits &limits)
{
    const auto parts = zip.relations(u"ppt/presentation.xml"_s);
    QStringList order;
    bool cut = false;
    if (!zip.xml(u"ppt/presentation.xml"_s, [&](QXmlStreamReader &x) {
            if (x.isStartElement() && x.name() == u"sldId") {
                // r:id beside the plain id
                const QString part = parts.value(x.attributes().value(u"http://schemas.openxmlformats.org/officeDocument/2006/relationships"_s, u"id"_s).toString());
                if (order.size() >= limits.slides) { cut = true; return false; }
                if (!part.isEmpty()) order.append(part);
            }
            return true;
        })) throw Failure{kDamaged};
    QJsonArray slides;
    qint64 used = 0;
    for (const QString &part : std::as_const(order)) {
        Limits left = limits;
        left.text = limits.text - used;
        Html html(left);
        QString title, line;
        bool isTitle = false, inText = false, bold = false, italic = false, inRun = false, bullets = false;
        int indent = 0, skip = 0;
        const bool found = zip.xml(part, [&](QXmlStreamReader &x) {
            const auto n = x.name();
            if (x.isStartElement()) {
                if (skip || n == u"Fallback") { ++skip; return true; }
                if (n == u"sp") { isTitle = false; bullets = false; }
                else if (n == u"ph") {
                    const QString type = attribute(x, "type"_L1);
                    isTitle = (type == u"title" || type == u"ctrTitle") && title.isEmpty();
                    bullets = type.isEmpty() || type == u"body";
                    if (type == u"sldNum" || type == u"dt" || type == u"ftr") bullets = false;
                }
                else if (n == u"p") { indent = 0; line.clear(); }
                else if (n == u"pPr") indent = attribute(x, "lvl"_L1).toInt();
                else if (n == u"r" || n == u"fld") { inRun = true; bold = italic = false; }
                else if (inRun && n == u"rPr") { bold = attribute(x, "b"_L1) == u"1"; italic = attribute(x, "i"_L1) == u"1"; }
                else if (n == u"t") inText = true;
                else if (n == u"br") { if (isTitle) title += u' '; else html.text(u"\n"_s, false, false, false, false); }
                else if (n == u"tbl") html.beginTable();
                else if (n == u"tr") html.beginRow();
                else if (n == u"tc") { html.beginCell(); html.span(attribute(x, "gridSpan"_L1).toInt()); }
            } else if (x.isEndElement()) {
                if (skip) { --skip; return true; }
                if (n == u"t") inText = false;
                else if (n == u"r" || n == u"fld") inRun = false;
                else if (n == u"p") { if (isTitle) title += u' '; else if (!line.isEmpty()) html.endParagraph(bullets ? u"li"_s : u"p"_s, indent); }
                else if (n == u"sp") isTitle = false;
                else if (n == u"tc") html.endCell();
                else if (n == u"tr") html.endRow();
                else if (n == u"tbl") html.endTable();
            } else if (x.isCharacters() && inText && !skip) {
                const QString s = x.text().toString();
                used += s.size();
                if (isTitle) title += s;
                else { line += s; html.text(s, bold, italic, false, false); }
            }
            return !html.full && title.size() < 2000;
        });
        if (!found) continue;
        html.close();
        slides.append(QJsonObject{{u"title"_s, title.simplified()}, {u"html"_s, html.out}});
        if (html.full || used >= limits.text) { cut = true; break; }
    }
    if (slides.isEmpty() && !order.isEmpty()) throw Failure{kDamaged};
    return {{u"format"_s, u"slides"_s}, {u"slides"_s, slides}, {u"truncated"_s, cut}};
}

// ---------------------------------------------------------------- Excel
int columnOf(QStringView ref)   // "BC12" -> 54
{
    int c = 0;
    for (const QChar ch : ref) {
        const char16_t u = ch.toUpper().unicode();
        if (u < u'A' || u > u'Z') break;
        c = c * 26 + (u - u'A' + 1);
        if (c > 20000) return -1;
    }
    return c - 1;
}

struct Cell {
    QString text;
    int shared = -1;
    bool number = false;
};

QJsonObject readSheets(Package &zip, const Limits &limits)
{
    const auto parts = zip.relations(u"xl/workbook.xml"_s);
    QList<QPair<QString, QString>> sheets;   // name, entry
    bool date1904 = false, cut = false;
    if (!zip.xml(u"xl/workbook.xml"_s, [&](QXmlStreamReader &x) {
            if (!x.isStartElement()) return true;
            if (x.name() == u"workbookPr") date1904 = x.attributes().hasAttribute("date1904"_L1) && x.attributes().value("date1904"_L1) != u"0" && x.attributes().value("date1904"_L1) != u"false";
            else if (x.name() == u"sheet" && x.attributes().value("state"_L1) != u"veryHidden" && x.attributes().value("state"_L1) != u"hidden") {
                if (sheets.size() >= limits.sheets) { cut = true; return false; }
                const QString part = parts.value(x.attributes().value(u"http://schemas.openxmlformats.org/officeDocument/2006/relationships"_s, u"id"_s).toString());
                if (!part.isEmpty()) sheets.append({x.attributes().value("name"_L1).toString().left(100), part});
            }
            return true;
        })) throw Failure{kDamaged};

    QHash<int, QString> codes;       // number format id -> code
    QList<int> styles;               // cell style -> number format id
    zip.xml(u"xl/styles.xml"_s, [&, inside = false](QXmlStreamReader &x) mutable {
        if (x.name() == u"cellXfs") inside = x.isStartElement();
        if (!x.isStartElement()) return true;
        if (x.name() == u"numFmt") codes.insert(x.attributes().value("numFmtId"_L1).toInt(), x.attributes().value("formatCode"_L1).toString().left(200));
        else if (inside && x.name() == u"xf") styles.append(x.attributes().value("numFmtId"_L1).toInt());
        return styles.size() < 70000 && codes.size() < 5000;
    });

    struct Sheet { QList<QList<Cell>> rows; int columns = 0; bool cut = false; };
    QList<Sheet> all;
    QSet<int> wanted;
    qint64 chars = 0;
    for (const auto &[name, part] : std::as_const(sheets)) {
        Sheet sheet;
        int row = -1, column = -1, style = 0;
        QString type, value;
        bool inValue = false;
        int skip = 0;
        const bool found = zip.xml(part, [&](QXmlStreamReader &x) {
            const auto n = x.name();
            if (skip || (x.isStartElement() && n == u"rPh")) {     // how the text is pronounced
                skip += x.isStartElement() - x.isEndElement();
                return true;
            }
            if (x.isStartElement()) {
                if (n == u"row") {
                    bool ok = false;
                    const int r = x.attributes().value("r"_L1).toInt(&ok) - 1;
                    row = ok && r > row ? r : row + 1;
                    column = -1;
                    if (row >= limits.rows) { sheet.cut = true; return false; }
                } else if (n == u"c") {
                    const auto ref = x.attributes().value("r"_L1);
                    column = ref.isEmpty() ? column + 1 : columnOf(ref);
                    type = x.attributes().value("t"_L1).toString();
                    style = x.attributes().value("s"_L1).toInt();
                    value.clear();
                } else if (n == u"v" || n == u"t") inValue = true;
            } else if (x.isEndElement()) {
                if (n == u"v" || n == u"t") inValue = false;
                else if (n == u"c" && !value.isEmpty() && row >= 0 && column >= 0) {
                    if (column >= limits.columns) { sheet.cut = true; return true; }
                    Cell c;
                    if (type == u"s") {
                        c.shared = value.toInt();
                        wanted.insert(c.shared);
                    } else if (type == u"b") c.text = value == u"1" ? u"TRUE"_s : u"FALSE"_s;
                    else if (type.isEmpty() || type == u"n") {
                        bool ok = false;
                        const double d = value.toDouble(&ok);
                        const int id = styles.value(style, 0);
                        c.text = ok ? formatNumber(d, id, codes.value(id), date1904) : value;
                        c.number = ok;
                    } else c.text = value;   // str, inlineStr, e, d
                    chars += c.text.size();
                    while (sheet.rows.size() <= row) sheet.rows.append(QList<Cell>());
                    auto &cells = sheet.rows[row];
                    while (cells.size() <= column) cells.append(Cell());
                    cells[column] = c;
                    sheet.columns = std::max(sheet.columns, column + 1);
                    if (chars > 4 * limits.text) { sheet.cut = true; return false; }
                }
            } else if (x.isCharacters() && inValue && value.size() < limits.cellText) value += x.text().left(limits.cellText);
            return true;
        });
        if (found) all.append(sheet);
        else all.append(Sheet());
    }

    QHash<int, QString> shared;
    if (!wanted.isEmpty())
        zip.xml(u"xl/sharedStrings.xml"_s, [&, index = -1, skip = 0, inText = false, text = QString()](QXmlStreamReader &x) mutable {
            const auto n = x.name();
            if (skip || (x.isStartElement() && n == u"rPh")) {
                skip += x.isStartElement() - x.isEndElement();
                return true;
            }
            if (x.isStartElement()) {
                if (n == u"si") { ++index; text.clear(); }
                else if (n == u"t") inText = true;
            } else if (x.isEndElement()) {
                if (n == u"t") inText = false;
                else if (n == u"si" && wanted.contains(index)) shared.insert(index, text);
            } else if (x.isCharacters() && inText && text.size() < limits.cellText && wanted.contains(index)) text += x.text().left(limits.cellText);
            return shared.size() < wanted.size();
        });

    QJsonArray out;
    for (int i = 0; i < all.size(); ++i) {
        QJsonArray rows, numbers;
        for (const auto &cells : std::as_const(all.at(i).rows)) {
            if (chars > 4 * limits.text) { all[i].cut = true; break; }   // one long string can stand in every cell
            QJsonArray row, right;
            for (int c = 0; c < cells.size(); ++c) {
                const Cell &cell = cells.at(c);
                const QString text = cell.shared >= 0 ? shared.value(cell.shared) : cell.text;
                if (cell.shared >= 0) chars += text.size();
                row.append(text);
                if (cell.number) right.append(c);
            }
            rows.append(row);
            numbers.append(right);
        }
        out.append(QJsonObject{{u"name"_s, sheets.at(i).first}, {u"columns"_s, all.at(i).columns}, {u"rows"_s, rows},
                               {u"numbers"_s, numbers}, {u"truncated"_s, all.at(i).cut}});
    }
    if (out.isEmpty()) throw Failure{kDamaged};
    return {{u"format"_s, u"sheets"_s}, {u"sheets"_s, out}, {u"truncated"_s, cut}};
}

} // namespace

// ---------------------------------------------------------------- numbers
QString formatNumber(double v, int id, const QString &custom, bool date1904)
{
    static const QHash<int, QString> builtin{
        {1, u"0"_s}, {2, u"0.00"_s}, {3, u"#,##0"_s}, {4, u"#,##0.00"_s}, {5, u"$#,##0"_s}, {6, u"$#,##0"_s}, {7, u"$#,##0.00"_s}, {8, u"$#,##0.00"_s},
        {9, u"0%"_s}, {10, u"0.00%"_s}, {11, u"0.00E+00"_s}, {14, u"m/d/yyyy"_s}, {15, u"d-mmm-yy"_s}, {16, u"d-mmm"_s}, {17, u"mmm-yy"_s},
        {18, u"h:mm AM/PM"_s}, {19, u"h:mm:ss AM/PM"_s}, {20, u"h:mm"_s}, {21, u"h:mm:ss"_s}, {22, u"m/d/yyyy h:mm"_s}, {37, u"#,##0"_s}, {38, u"#,##0"_s},
        {39, u"#,##0.00"_s}, {40, u"#,##0.00"_s}, {41, u"#,##0"_s}, {42, u"$#,##0"_s}, {43, u"#,##0.00"_s}, {44, u"$#,##0.00"_s}, {45, u"mm:ss"_s},
        {46, u"[h]:mm:ss"_s}, {47, u"mm:ss"_s}, {48, u"0.0E+0"_s}};
    const QString code = custom.isEmpty() ? builtin.value(id) : custom;
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    const auto general = [&] {
        if (!std::isfinite(v)) return u"#NUM!"_s;
        if (v == std::floor(v) && std::abs(v) < 1e15) return QString::number(v, 'f', 0);
        return QString::number(v, 'g', 11);
    };
    if (code.isEmpty() || code.compare(u"General", Qt::CaseInsensitive) == 0 || code == u"@" || !std::isfinite(v)) return general();

    // the section for this sign: "positive;negative;zero"
    QStringList sections{QString()};
    bool quoted = false;
    for (int i = 0; i < code.size(); ++i) {
        const QChar c = code.at(i);
        if (c == u'"') quoted = !quoted;
        if (c == u'\\' && i + 1 < code.size()) { sections.last() += c; sections.last() += code.at(++i); continue; }
        if (c == u';' && !quoted) sections.append(QString());
        else sections.last() += c;
    }
    const bool own = v < 0 && sections.size() > 1;
    const QString section = own ? sections.at(1) : v == 0 && sections.size() > 2 ? sections.at(2) : sections.at(0);
    // literals out, the pattern's letters in; a run of digits placeholders becomes one mark
    struct Piece { bool literal; QString s; };
    QList<Piece> pieces;
    const auto put = [&](bool literal, const QString &s) {
        if (!pieces.isEmpty() && pieces.last().literal == literal) pieces.last().s += s;
        else pieces.append({literal, s});
    };
    for (int i = 0; i < section.size(); ++i) {
        const QChar c = section.at(i);
        if (c == u'"') { const int end = section.indexOf(u'"', i + 1); put(true, section.mid(i + 1, (end < 0 ? section.size() : end) - i - 1)); i = end < 0 ? section.size() : end; }
        else if (c == u'\\') { if (i + 1 < section.size()) put(true, section.at(++i)); }
        else if (c == u'_') { ++i; }                                // room as wide as the next character
        else if (c == u'*') { ++i; }                                // filled up with the next character
        else if (c == u'[') {
            const int end = section.indexOf(u']', i);
            const QString in = end < 0 ? QString() : section.mid(i + 1, end - i - 1);
            if (in.startsWith(u'$')) put(true, in.mid(1).section(u'-', 0, 0));   // [$€-407]
            else if (in.compare(u"h", Qt::CaseInsensitive) == 0 || in.compare(u"hh", Qt::CaseInsensitive) == 0) put(false, u"H"_s);   // hours beyond a day
            i = end < 0 ? section.size() : end;                     // colours and conditions
        }
        else if (u"$€£¥ -+()/:"_s.contains(c)) put(!u"/: -+"_s.contains(c), c);
        else put(false, c);
    }
    QString pattern;
    for (const Piece &p : std::as_const(pieces)) if (!p.literal) pattern += p.s;
    static const QRegularExpression dates(u"[ymdhsYMDHS]"_s);
    const bool number = pattern.contains(u'0') || pattern.contains(u'#') || pattern.contains(u'?');
    if (!number && pattern.contains(dates)) {
        // day 60 is the 29 February 1900 that never was; before it the count is off by one
        const double serial = date1904 ? v + 1462 : v < 60 ? v + 1 : v;
        if (serial < 0 || serial > 2958466) return general();
        const qint64 ms = qint64(std::llround((serial - std::floor(serial)) * 86400000.0 / 1000) * 1000);
        const QDateTime when = QDateTime(QDate(1899, 12, 30).addDays(qint64(std::floor(serial))), QTime(0, 0), QTimeZone::UTC).addMSecs(ms);
        const bool half = pattern.contains(u"am/pm"_s, Qt::CaseInsensitive);
        QString out;
        QChar before;                                               // the last letter group: "m" after hours means minutes
        for (const Piece &p : std::as_const(pieces)) {
            if (p.literal) { out += p.s; continue; }
            for (int i = 0; i < p.s.size();) {
                if (p.s.mid(i, 5).compare(u"am/pm", Qt::CaseInsensitive) == 0) { out += when.time().hour() < 12 ? u"AM"_s : u"PM"_s; i += 5; continue; }
                const QChar c = p.s.at(i).toLower();
                int n = 1;
                while (i + n < p.s.size() && p.s.at(i + n).toLower() == c) ++n;
                const bool elapsed = p.s.at(i) == u'H' && section.contains(u'[');
                i += n;
                const auto pad = [](int x, int width) { return QString::number(x).rightJustified(width, u'0'); };
                // "m" before seconds: minutes too
                const bool minutes = c == u'm' && n <= 2 && (before == u'h' || (i + 1 < p.s.size() && p.s.at(i) == u':' && p.s.at(i + 1).toLower() == u's'));
                if (c == u'y') out += n > 2 ? QString::number(when.date().year()) : pad(when.date().year() % 100, 2);
                else if (minutes) out += pad(when.time().minute(), n);
                else if (c == u'm') out += n > 3 ? en.monthName(when.date().month()) : n == 3 ? en.monthName(when.date().month(), QLocale::ShortFormat) : pad(when.date().month(), n);
                else if (c == u'd') out += n > 3 ? en.dayName(when.date().dayOfWeek()) : n == 3 ? en.dayName(when.date().dayOfWeek(), QLocale::ShortFormat) : pad(when.date().day(), n);
                else if (elapsed) out += QString::number(qint64(std::floor(v * 24 + 1e-9)));
                else if (c == u'h') { const int h = when.time().hour(); out += pad(half ? (h % 12 ? h % 12 : 12) : h, n); }
                else if (c == u's') out += pad(when.time().second(), n);
                else if (c == u'@') {}
                else out += QString(n, c);
                if (c.isLetter()) before = c;
            }
        }
        return out.trimmed();
    }
    if (!number) {                                                  // only words: "yes";"no";"-"
        QString out;
        for (const Piece &p : std::as_const(pieces)) out += p.s == u"General" ? general() : p.s;
        return out.trimmed();
    }
    const int percent = int(pattern.count(u'%'));
    const int point = int(pattern.indexOf(u'.'));
    int decimals = 0, least = 0;
    for (int i = point + 1; point >= 0 && i < pattern.size() && u"0#?"_s.contains(pattern.at(i)); ++i) { ++decimals; if (pattern.at(i) == u'0') least = decimals; }
    decimals = std::min(decimals, 15);
    double shown = std::abs(v) * std::pow(100.0, percent);
    QString digits;
    if (pattern.contains(u"e+"_s, Qt::CaseInsensitive) || pattern.contains(u"e-"_s, Qt::CaseInsensitive)) digits = QString::number(shown, 'E', decimals);
    else if (pattern.contains(u"?/"_s) || pattern.contains(u"#/"_s)) return general();   // fractions
    else {
        // thousands: a comma between digits; one at the end divides by a thousand
        static const QRegularExpression grouped(u"[0#?],[0#?]"_s), scaled(u"[0#?](,+)(?![0#?,])"_s);
        if (const auto m = scaled.match(pattern); m.hasMatch()) shown /= std::pow(1000.0, double(m.capturedLength(1)));
        digits = pattern.contains(grouped) ? en.toString(shown, 'f', decimals) : QString::number(shown, 'f', decimals);
        for (int d = decimals; d > least && digits.endsWith(u'0'); --d) digits.chop(1);
        if (digits.endsWith(u'.')) digits.chop(1);
    }
    QString out;
    bool placed = false;
    for (const Piece &p : std::as_const(pieces)) {
        if (p.literal) { out += p.s; continue; }
        QString rest;
        for (const QChar c : p.s) {
            if (u"0#?.,Ee+"_s.contains(c)) { if (!placed) { rest += digits; placed = true; } }
            else rest += c;
        }
        out += rest;
    }
    // rounded to nothing, a small negative number has no sign
    if (v < 0 && !own && digits.contains(QRegularExpression(u"[1-9]"_s))) out.prepend(u'-');
    return out.trimmed();
}

// ---------------------------------------------------------------- the entry point
QByteArray read(const QString &path, const Limits &limits)
{
    QJsonObject result;
    try {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) throw Failure{f.errorString()};
        const QByteArray head = f.read(8);
        f.close();
        if (head == QByteArray::fromHex("d0cf11e0a1b11ae1")) throw Failure{u"It’s protected with a password or saved in an older format."_s};
        if (!head.startsWith("PK")) throw Failure{kDamaged};
        Package zip(path, limits);
        // the kind by what is inside, not by the file's name
        const auto has = [&](const QString &name) { return zip.stream(name, [](const QByteArray &) { return false; }); };
        if (has(u"word/document.xml"_s)) result = readDocument(zip, limits);
        else if (has(u"xl/workbook.xml"_s)) result = readSheets(zip, limits);
        else if (has(u"ppt/presentation.xml"_s)) result = readSlides(zip, limits);
        else throw Failure{kDamaged};
    } catch (const Failure &e) {
        result = {{u"error"_s, e.reason}};
    } catch (const std::bad_alloc &) {
        result = {{u"error"_s, u"It’s too large to be previewed."_s}};
    }
    return QJsonDocument(result).toJson(QJsonDocument::Compact);
}

int runHelper(const QString &path)
{
    const auto limit = [](int what, rlim_t value) {
        const rlimit r{value, value};
        ::setrlimit(__rlimit_resource(what), &r);
    };
    limit(RLIMIT_AS, rlim_t(1) << 30);
    limit(RLIMIT_CPU, 10);
    limit(RLIMIT_CORE, 0);
    limit(RLIMIT_FSIZE, rlim_t(64) << 20);         // stdout may be a file; nothing else is written
    const QByteArray out = read(path);
    return std::fwrite(out.constData(), 1, size_t(out.size()), stdout) == size_t(out.size()) && std::fflush(stdout) == 0 ? 0 : 1;
}

} // namespace Office
