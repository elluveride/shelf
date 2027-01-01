#pragma once
// Rich text files: the part of RTF TextEdit's own editor can show (font, size, bold, italic, underline, strikethrough,
// colours, super/subscript, links, alignment, indents, spacing, tab stops), faces of a font (Light, Medium ...), lists, tables and
// pictures. Qt reads and writes HTML and ODF, not RTF.
//
// Tables are Qt's own. What Qt can't show of a cell (its borders one by one, paddings, shading patterns, row heights) is kept as the
// file's own words on the cell's format and written back. A table that can't be kept whole (in another one, or with cells that don't
// add up) is shown as text and counts as lost. Qt puts an empty paragraph before every table and hides it: it isn't in the file.
//
// Pictures: the file's own group ({\\pict ...}, with Word's wrapper and its fallback) is kept byte for byte and written back
// as it was, whatever this editor makes of it on the screen, so saving can't make a picture worse. In the text it is an
// image whose name leads to those bytes.
#include <QByteArray>
#include <QImage>
#include <QStringList>
#include <QTextCharFormat>

class QTextDocument;
class QTextTable;
class QTextCursor;

namespace Rtf
{

bool isRtf(const QByteArray &bytes);

struct Read {
    bool ok = false;
    // What the file has and this editor can't keep ("pictures", "tables"): saving over it would lose that, so the
    // window never does it by itself.
    QStringList lost;
};

// Sizes: 1 RTF point is 1 logical pixel, like everywhere in Shelf; `pointScale` = Qt points per RTF point.
Read read(const QByteArray &bytes, QTextDocument *doc, qreal pointScale);
QByteArray write(const QTextDocument *doc, qreal pointScale);

// A picture file for a document: PNG and JPEG go in as they are, anything else Qt reads as PNG. Invalid = not a picture.
// `widest`: shown no wider than that (points); the picture itself keeps all its pixels.
QTextImageFormat picture(const QByteArray &file, qreal widest);
QTextImageFormat picture(const QImage &image, qreal widest);
// Text, cells and lists of a document as one string: equal = nothing of them was lost on the way through a file
QString outline(const QTextDocument *doc);
// Without any style: cells with a tab between them, rows as lines, lists with their markers
QString plainText(const QTextDocument *doc);

constexpr qreal kIndent = 36;      // one level of a list, points
enum Property {                    // on Qt's formats
    CellWords = QTextFormat::UserProperty + 21,   // the file's words for a cell, colours as #rrggbb
    RowWords,                      // the same for its row, on every cell of it
    NoCell,                        // fills a row that is shorter than the others
    TableLeft,                     // twips
    FaceName,                      // the font's name in the file ("Helvetica-Light")
    Marker,                        // of a list: a bullet Qt has no style for
    ListFirst                      // the first line's indent of a list's paragraph, twips
};

struct Face { QString family; int weight = 400; bool italic = false; };
Face face(const QString &name);    // "Inter-LightItalic" -> Inter, 300, true

// An empty table in place of the selection, the cursor in its first cell
QTextTable *insertTable(QTextCursor &cursor, int rows, int columns);
QTextCharFormat typing(const QTextCharFormat &cell);   // the look of text in a cell with that format
void evenColumns(QTextTable *table);   // after columns came or went
void dressCells(QTextTable *table);    // after rows or columns came: the new cells look like their neighbours
// the names of the pictures in a document, in order: equal lists = equal pictures (the name is a hash of the bytes)
QStringList pictures(const QTextDocument *doc);

}
