// Word, Excel and PowerPoint files (docx, xlsx, pptx) as something to read: text with its headings, lists and tables, sheets of
// cells, slides with their text. No layout engine and no LibreOffice; pictures, charts and exact positions are left out.
//
// These files come from anywhere, so nothing here trusts them. They are read in a process of its own (runOfficeHelper:
// `shelf-quicklook --office FILE`, bounded memory and processor time, JSON on stdout), entries are read as a stream and only
// as far as the preview needs, and every count has a limit. Links, macros, external data and embedded objects are not
// followed; a document type declaration (entity tricks) ends the reading.
#pragma once

#include <QByteArray>
#include <QString>

namespace Office
{

struct Limits {
    int entries = 20000;               // files in the zip
    qint64 unpacked = 256 << 20;       // bytes unpacked over the whole reading
    qint64 text = 400000;              // characters shown
    int blocks = 6000;                 // paragraphs and table rows
    int cells = 12000;                 // of tables, a wide one counted by the columns it spans
    int sheets = 30, rows = 500, columns = 60, cellText = 500;
    int slides = 200;
};

// {"format": "document", "html", "truncated"}
// {"format": "sheets", "sheets": [{"name", "columns", "rows": [["a", ...], ...], "numbers": [[col, ...], ...], "truncated"}], "truncated"}
// {"format": "slides", "slides": [{"title", "html"}], "truncated"}
// {"error": "a sentence"}
QByteArray read(const QString &path, const Limits &limits = {});

int runHelper(const QString &path);    // the process: limits itself, prints read()

// an Excel number the way its format shows it; empty format = General
QString formatNumber(double value, int formatId, const QString &formatCode, bool date1904 = false);

} // namespace Office
