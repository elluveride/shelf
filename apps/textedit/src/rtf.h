#pragma once
// Rich text files: the part of RTF TextEdit's own editor can show (font, size, bold, italic, underline, strikethrough,
// colours, super/subscript, links, alignment, indents, spacing). Qt reads and writes HTML and ODF, not RTF.
#include <QByteArray>
#include <QStringList>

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

}
