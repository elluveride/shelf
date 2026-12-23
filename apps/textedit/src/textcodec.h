#pragma once
// Bytes <-> text without losing a byte: which encoding, byte order mark and line endings a plain text file uses, and back.
#include <QByteArray>
#include <QList>
#include <QString>

class QTextDocument;

namespace TextCodec
{

enum class Encoding { Utf8, Utf16LE, Utf16BE, Utf32LE, Utf32BE, Windows1252, Latin1 };

// What ends a line. The last three are characters Qt's text documents also break lines at.
enum Eol { LF, CRLF, CR, ParagraphSeparator, Fdd0, Fdd1 };

struct Format {
    Encoding encoding = Encoding::Utf8;
    bool bom = false;
    Eol eol = LF;           // the usual one: new lines get it
};

struct Decoded {
    Format format;
    QString text;                               // every line ending is \n
    QList<std::pair<int, Eol>> otherEols;       // lines that end in something else than format.eol
    bool binary = false;                        // holds NUL bytes: not a text file
};

Decoded decode(const QByteArray &bytes);
QString encodingName(Encoding e);

// The editor's document, with the odd line endings noted in the blocks' user state
void load(QTextDocument *doc, const Decoded &d);
void markLineEndings(QTextDocument *doc, const Decoded &d);
// The file's text again. `lossless` = false when a character doesn't fit the encoding (nothing usable is returned then).
QByteArray encode(const QTextDocument *doc, const Format &format, bool *lossless);

}
