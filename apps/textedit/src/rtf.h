#pragma once
// Rich text files: the part of RTF TextEdit's own editor can show (font, size, bold, italic, underline, strikethrough,
// colours, super/subscript, links, alignment, indents, spacing) and pictures. Qt reads and writes HTML and ODF, not RTF.
//
// Pictures: the file's own group ({\\pict ...}, with Word's wrapper and its fallback) is kept byte for byte and written back
// as it was, whatever this editor makes of it on the screen, so saving can't make a picture worse. In the text it is an
// image whose name leads to those bytes.
#include <QByteArray>
#include <QImage>
#include <QStringList>
#include <QTextCharFormat>

class QTextDocument;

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
// the names of the pictures in a document, in order: equal lists = equal pictures (the name is a hash of the bytes)
QStringList pictures(const QTextDocument *doc);

}
