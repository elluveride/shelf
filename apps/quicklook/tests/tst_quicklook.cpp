// Quick Look model: classification, Finder-style metadata text, and the Show/Hide/Toggle/navigation API that
// the D-Bus adaptor forwards to.
#include <QBuffer>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "officereader.h"
#include "previewinfo.h"
#include "quicklook.h"

using namespace Qt::StringLiterals;
using QuickLookInfo::Kind;

#include <archive.h>
#include <archive_entry.h>

using Parts = QList<QPair<QByteArray, QByteArray>>;
static void zip(const QString &path, const Parts &parts, int blank = 0)
{
    archive *a = archive_write_new();
    archive_write_set_format_zip(a);
    if (archive_write_open_filename(a, QFile::encodeName(path).constData()) != ARCHIVE_OK) qFatal("cannot write %s", qPrintable(path));
    const auto put = [&](const QByteArray &name, const QByteArray &data) {
        archive_entry *e = archive_entry_new();
        archive_entry_set_pathname(e, name.constData());
        archive_entry_set_size(e, data.size());
        archive_entry_set_filetype(e, AE_IFREG);
        archive_entry_set_perm(e, 0644);
        archive_write_header(a, e);
        archive_write_data(a, data.constData(), size_t(data.size()));
        archive_entry_free(e);
    };
    for (int i = 0; i < blank; ++i) put("x" + QByteArray::number(i), {});
    for (const auto &[name, data] : parts) put(name, data);
    archive_write_free(a);
}
static const QByteArray W = "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>", WE = "</w:body></w:document>";
static QByteArray para(const QByteArray &text, const QByteArray &props = {}, const QByteArray &run = {})
{
    return "<w:p><w:pPr>" + props + "</w:pPr><w:r><w:rPr>" + run + "</w:rPr><w:t>" + text + "</w:t></w:r></w:p>";
}
static const QByteArray R = " xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"";
static QByteArray rels(const QList<QByteArray> &targets)
{
    QByteArray out = "<Relationships>";
    for (int i = 0; i < targets.size(); ++i) out += "<Relationship Id=\"r" + QByteArray::number(i) + "\" Target=\"" + targets.at(i) + "\"/>";
    return out + "</Relationships>";
}
static QJsonObject office(const QString &path, const Office::Limits &l = {}) { return QJsonDocument::fromJson(Office::read(path, l)).object(); }

class TestQuickLook : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    QString write(const QString &name, const QByteArray &data)
    {
        const QString p = m_dir.filePath(name);
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly))
            qFatal("cannot write %s", qPrintable(p));
        f.write(data);
        return p;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QImage img(64, 32, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(m_dir.filePath(u"photo.png"_s)));
        QVERIFY(img.save(m_dir.filePath(u"photo.jpg"_s)));
        write(u"notes.txt"_s, "hello\nworld\n");
        write(u"main.cpp"_s, "int main() { return 0; }\n");
        write(u"README.md"_s, "# Title\n\nSome *text*.\n");
        write(u"data.json"_s, "{\"a\": 1}\n");
        write(u"script.sh"_s, "#!/bin/sh\necho hi\n");
        write(u"doc.pdf"_s, "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n1 0 obj\n<<>>\nendobj\ntrailer\n<<>>\n%%EOF\n");
        write(u"clip.mp4"_s, QByteArray("\x00\x00\x00\x18" "ftypmp42", 12) + QByteArray(64, '\0'));
        write(u"song.mp3"_s, QByteArray("ID3\x04\x00\x00\x00\x00\x00\x00", 10) + QByteArray(64, '\0'));
        write(u"blob.bin"_s, QByteArray("\x01\x02\x00\x03\xff\xfe", 6) + QByteArray(2000, '\0'));
        write(u"LICENSE"_s, "Permission is hereby granted, free of charge...\n");
        write(u"empty"_s, "");
        QDir(m_dir.path()).mkpath(u"folder/sub"_s);
        write(u"folder/a.txt"_s, "a");
        write(u"folder/b.txt"_s, "b");
    }

    void classify_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<int>("kind");
        QTest::newRow("png") << u"photo.png"_s << int(Kind::Image);
        QTest::newRow("jpg") << u"photo.jpg"_s << int(Kind::Image);
        QTest::newRow("txt") << u"notes.txt"_s << int(Kind::Text);
        QTest::newRow("cpp") << u"main.cpp"_s << int(Kind::Text);
        QTest::newRow("json") << u"data.json"_s << int(Kind::Text);
        QTest::newRow("shell") << u"script.sh"_s << int(Kind::Text);
        QTest::newRow("markdown") << u"README.md"_s << int(Kind::Markdown);
        QTest::newRow("pdf") << u"doc.pdf"_s << int(Kind::Pdf);
        QTest::newRow("video") << u"clip.mp4"_s << int(Kind::Video);
        QTest::newRow("audio") << u"song.mp3"_s << int(Kind::Audio);
        QTest::newRow("binary") << u"blob.bin"_s << int(Kind::Generic);
        QTest::newRow("extensionless text") << u"LICENSE"_s << int(Kind::Text);
        QTest::newRow("empty file") << u"empty"_s << int(Kind::Text);
        QTest::newRow("folder") << u"folder"_s << int(Kind::Folder);
        QTest::newRow("missing") << u"nope.png"_s << int(Kind::Generic);
    }
    void classify()
    {
        QFETCH(QString, name);
        QFETCH(int, kind);
        const auto info = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(name)));
        QCOMPARE(int(info.kind), kind);
        QCOMPARE(info.fileName, name);
        QVERIFY(!info.iconName.isEmpty() || !info.exists);
    }

    void metadata()
    {
        const auto png = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(u"photo.png"_s)));
        QCOMPARE(png.mimeType, u"image/png"_s);
        QVERIFY(png.kindText.startsWith(u"PNG"_s));
        QVERIFY(png.size > 0);
        QVERIFY(QuickLookInfo::detailText(png).contains(u" \u2013 "_s));
        const auto folder = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(u"folder"_s)));
        QCOMPARE(folder.itemCount, 3);
        QCOMPARE(QuickLookInfo::detailText(folder), u"Folder \u2013 3 items"_s);
        QCOMPARE(folder.size, -1);
        const auto txt = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(u"notes.txt"_s)));
        QCOMPARE(QuickLookInfo::sizeText(txt.size), u"12 bytes"_s);
    }

    void toUrl()
    {
        QCOMPARE(QuickLookInfo::toUrl(u"/tmp/a b.png"_s), QUrl::fromLocalFile(u"/tmp/a b.png"_s));
        QCOMPARE(QuickLookInfo::toUrl(u"file:///tmp/x.txt"_s), QUrl(u"file:///tmp/x.txt"_s));
        QVERIFY(QuickLookInfo::toUrl(u"rel/x.txt"_s).isLocalFile());
        QVERIFY(QDir::isAbsolutePath(QuickLookInfo::toUrl(u"rel/x.txt"_s).toLocalFile()));
    }

    void sizeText_data()
    {
        QTest::addColumn<qint64>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("zero") << qint64(0) << u"Zero bytes"_s;
        QTest::newRow("one") << qint64(1) << u"1 byte"_s;
        QTest::newRow("bytes") << qint64(999) << u"999 bytes"_s;
        QTest::newRow("1 KB") << qint64(1000) << u"1 KB"_s;
        QTest::newRow("12 KB") << qint64(12345) << u"12 KB"_s;
        QTest::newRow("999 KB") << qint64(999499) << u"999 KB"_s;
        QTest::newRow("1 MB") << qint64(1000000) << u"1 MB"_s;
        QTest::newRow("1.2 MB") << qint64(1234567) << u"1.2 MB"_s;
        QTest::newRow("45.7 MB") << qint64(45678901) << u"45.7 MB"_s;
        QTest::newRow("3.46 GB") << qint64(3456789012LL) << u"3.46 GB"_s;
        QTest::newRow("2 TB") << qint64(2000000000000LL) << u"2 TB"_s;
        QTest::newRow("unknown") << qint64(-1) << QString();
    }
    void sizeText()
    {
        QFETCH(qint64, bytes);
        QFETCH(QString, text);
        QCOMPARE(QuickLookInfo::sizeText(bytes), text);
    }

    void modifiedText()
    {
        const QDateTime now(QDate(2026, 12, 3), QTime(15, 0));
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(QDate(2026, 12, 3), QTime(8, 5)), now), u"Today at 8:05 AM"_s);
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(QDate(2026, 12, 2), QTime(20, 23)), now), u"Yesterday at 8:23 PM"_s);
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(QDate(2026, 9, 9), QTime(20, 23)), now), u"September 9, 2026 at 8:23 PM"_s);
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(), now), QString());
    }

    void showHideToggle()
    {
        QuickLook ql;
        QSignalSpy vis(&ql, &QuickLook::visibleChanged);
        QSignalSpy cur(&ql, &QuickLook::currentChanged);
        const QStringList files = {m_dir.filePath(u"photo.png"_s), QUrl::fromLocalFile(m_dir.filePath(u"notes.txt"_s)).toString(),
                                   m_dir.filePath(u"README.md"_s)};
        ql.show(files, 1);
        QVERIFY(ql.isVisible());
        QCOMPARE(vis.count(), 1);
        QCOMPARE(ql.count(), 3);
        QCOMPARE(ql.index(), 1);
        QCOMPARE(ql.fileName(), u"notes.txt"_s);
        QCOMPARE(ql.kind(), u"text"_s);
        QCOMPARE(ql.text(), u"hello\nworld\n"_s);
        QCOMPARE(cur.count(), 1);
        ql.show(files, 1);   // same item again: no reload, no extra visibility change
        QCOMPARE(cur.count(), 1);
        QCOMPARE(vis.count(), 1);
        ql.hide();
        QVERIFY(!ql.isVisible());
        ql.toggle(files, 0);
        QVERIFY(ql.isVisible());
        QCOMPARE(ql.kind(), u"image"_s);
        ql.toggle(files, 0);
        QVERIFY(!ql.isVisible());
        QCOMPARE(vis.count(), 4);
        ql.show({}, 0);      // nothing to show = hide
        QVERIFY(!ql.isVisible());
    }

    void navigation()
    {
        QuickLook ql;
        ql.show({m_dir.filePath(u"photo.png"_s), m_dir.filePath(u"main.cpp"_s), m_dir.filePath(u"folder"_s)}, 7);
        QCOMPARE(ql.index(), 2);   // clamped
        QCOMPARE(ql.kind(), u"folder"_s);
        ql.next();                 // stops at the end, like Finder's selection
        QCOMPARE(ql.index(), 2);
        ql.previous();
        QCOMPARE(ql.fileName(), u"main.cpp"_s);
        ql.previous();
        ql.previous();
        QCOMPARE(ql.index(), 0);
        QCOMPARE(ql.kind(), u"image"_s);
        ql.setIndex(-5);
        QCOMPARE(ql.index(), 0);
        ql.show({m_dir.filePath(u"main.cpp"_s)}, -3);
        QCOMPARE(ql.count(), 1);
        QCOMPARE(ql.index(), 0);
        QCOMPARE(ql.kind(), u"text"_s);
    }

    void textLimit()
    {
        const QString big = write(u"big.log"_s, QByteArray(5000, 'x') + "\xc3\xa9" + QByteArray(100, 'y'));
        QuickLook ql;
        ql.setTextLimit(5001);   // cuts inside the 2-byte é: the half sequence is dropped
        ql.show({big}, 0);
        QVERIFY(ql.truncated());
        QCOMPARE(ql.text().size(), 5000);
        ql.setTextLimit(1 << 20);
        ql.show({m_dir.filePath(u"notes.txt"_s), big}, 1);
        QVERIFY(!ql.truncated());
        QVERIFY(ql.text().endsWith(u"y"_s));
        QVERIFY(ql.text().contains(u"\u00e9"_s));
    }

    void officeDocument()
    {
        const QString p = m_dir.filePath(u"Essay.docx"_s);
        const QByteArray styles = "<w:styles xmlns:w=\"w\"><w:style w:styleId=\"H1\"><w:name w:val=\"heading 1\"/></w:style></w:styles>";
        const QByteArray cell = "<w:tc><w:p><w:r><w:t>";
        zip(p, {{"word/styles.xml", styles},
                {"word/document.xml", W + para("Relay &amp; Splits", "<w:pStyle w:val=\"H1\"/>") + para("Bold &lt;script&gt;", {}, "<w:b/><w:i w:val=\"0\"/>")
                     + para("Point", "<w:numPr><w:ilvl w:val=\"1\"/></w:numPr>") + "<w:del><w:r><w:delText>gone</w:delText></w:r></w:del>"
                     + "<w:tbl><w:tr>" + cell + "Leg</w:t></w:r></w:p></w:tc>" + cell + "Time</w:t></w:r></w:p></w:tc></w:tr></w:tbl>" + WE}});
        QCOMPARE(int(QuickLookInfo::inspect(QUrl::fromLocalFile(p)).kind), int(Kind::Office));
        const QJsonObject o = office(p);
        QCOMPARE(o.value(u"format").toString(), u"document"_s);
        const QString html = o.value(u"html").toString();
        QVERIFY(html.contains(u"<h1>Relay &amp; Splits</h1>"_s));
        QVERIFY(html.contains(u"<b>Bold &lt;script&gt;</b>"_s));   // escaped: a file can't bring its own markup
        QVERIFY(html.contains(u"•&nbsp;&nbsp;Point"_s));
        QVERIFY(html.contains(u"<td>Leg</td><td>Time</td></tr>"_s));
        QVERIFY(!html.contains(u"gone"_s) && !html.contains(u"<i>"_s));
        QVERIFY(!o.value(u"truncated").toBool());

        // through the helper process, as the panel does it
        QuickLook ql;
        ql.setHelper(QStringLiteral(SHELF_QUICKLOOK));
        ql.show({p}, 0);
        QCOMPARE(ql.officeState(), u"loading"_s);
        QTRY_COMPARE_WITH_TIMEOUT(ql.officeState(), u"document"_s, 15000);
        QCOMPARE(ql.officeHtml(), html);
        ql.setHelper(u"/nonexistent/helper"_s);
        ql.show({m_dir.filePath(u"notes.txt"_s), p}, 0);
        QCOMPARE(ql.officeState(), QString());
        ql.next();
        QTRY_COMPARE(ql.officeState(), u"error"_s);
    }

    void officeSheets()
    {
        const QString p = m_dir.filePath(u"Splits.xlsx"_s);
        const QByteArray book = "<workbook" + R + "><sheets><sheet name=\"Mile &amp; more\" r:id=\"r0\"/><sheet name=\"Hidden\" state=\"hidden\" r:id=\"r1\"/><sheet name=\"Two\" r:id=\"r1\"/></sheets></workbook>";
        zip(p, {{"xl/workbook.xml", book}, {"xl/_rels/workbook.xml.rels", rels({"worksheets/sheet1.xml", "/xl/worksheets/sheet2.xml"})},
                {"xl/styles.xml", "<styleSheet><numFmts><numFmt numFmtId=\"170\" formatCode=\"yyyy\\-mm\\-dd\"/></numFmts><cellStyleXfs><xf numFmtId=\"9\"/></cellStyleXfs>"
                                  "<cellXfs><xf numFmtId=\"0\"/><xf numFmtId=\"170\"/><xf numFmtId=\"10\"/></cellXfs></styleSheet>"},
                {"xl/worksheets/sheet1.xml", "<worksheet><sheetData><row r=\"1\"><c r=\"A1\" t=\"s\"><v>1</v></c><c r=\"C1\" s=\"1\"><v>46379</v></c></row>"
                                             "<row r=\"3\"><c r=\"B3\" s=\"2\"><v>0.125</v></c><c r=\"C3\" t=\"b\"><v>1</v></c><c r=\"D3\" t=\"inlineStr\"><is><t>in</t></is></c></row></sheetData></worksheet>"},
                {"xl/worksheets/sheet2.xml", "<worksheet><sheetData/></worksheet>"},
                {"xl/sharedStrings.xml", "<sst><si><t>no</t></si><si><r><t>Na</t></r><r><t>me</t></r><rPh><t>phonetic</t></rPh></si></sst>"}});
        QuickLook ql;
        ql.setHelper(QStringLiteral(SHELF_QUICKLOOK));
        ql.show({p}, 0);
        QTRY_COMPARE_WITH_TIMEOUT(ql.officeState(), u"sheets"_s, 15000);
        QCOMPARE(ql.sheetNames(), QStringList({u"Mile & more"_s, u"Two"_s}));
        SheetModel *s = ql.sheet(0);
        const auto at = [s](int r, int c) { return s->data(s->index(r, c), Qt::DisplayRole).toString(); };
        QCOMPARE(at(0, 0), u"Name"_s);
        QCOMPARE(at(0, 2), u"2026-12-23"_s);
        QCOMPARE(at(2, 1), u"12.50%"_s);
        QCOMPARE(at(2, 2), u"TRUE"_s);
        QCOMPARE(at(2, 3), u"in"_s);
        QCOMPARE(at(1, 0), QString());
        QVERIFY(s->data(s->index(2, 1), Qt::UserRole).toBool() && !s->data(s->index(0, 0), Qt::UserRole).toBool());
        QVERIFY(ql.sheet(1) && ql.sheet(1)->rowCount() > 0);
        QVERIFY(!ql.sheet(2) && !ql.sheet(-1));
        QCOMPARE(SheetModel::columnName(0) + SheetModel::columnName(25) + SheetModel::columnName(26) + SheetModel::columnName(702), u"AZAAAAA"_s);
    }

    void officeNumbers_data()
    {
        QTest::addColumn<double>("value");
        QTest::addColumn<int>("id");
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("shown");
        QTest::newRow("general") << 1234.5 << 0 << QString() << u"1234.5"_s;
        QTest::newRow("whole") << 3.0 << 0 << u"General"_s << u"3"_s;
        QTest::newRow("thousands") << 1234567.891 << 4 << QString() << u"1,234,567.89"_s;
        QTest::newRow("money") << 1234.5 << 170 << u"\"$\"#,##0.00"_s << u"$1,234.50"_s;
        QTest::newRow("euro") << 12.0 << 170 << u"#,##0.00\\ [$€-407]"_s << u"12.00 €"_s;
        QTest::newRow("negative in brackets") << -5.0 << 170 << u"0.0_);[Red](0.0)"_s << u"(5.0)"_s;
        QTest::newRow("negative") << -5.25 << 2 << QString() << u"-5.25"_s;
        QTest::newRow("percent") << 0.256 << 9 << QString() << u"26%"_s;
        QTest::newRow("optional digits") << 2.5 << 170 << u"0.0##"_s << u"2.5"_s;
        QTest::newRow("date") << 45292.0 << 14 << QString() << u"1/1/2024"_s;
        QTest::newRow("long date") << 45292.0 << 170 << u"dddd, mmmm d, yyyy"_s << u"Monday, January 1, 2024"_s;
        QTest::newRow("date and time") << 45292.75 << 22 << QString() << u"1/1/2024 18:00"_s;
        QTest::newRow("clock") << 0.5625 << 18 << QString() << u"1:30 PM"_s;
        QTest::newRow("minutes") << 0.0034722222 << 45 << QString() << u"05:00"_s;
        QTest::newRow("hours over a day") << 1.5 << 46 << QString() << u"36:00:00"_s;
        QTest::newRow("a word") << 1.0 << 170 << u"\"yes\";\"no\""_s << u"yes"_s;
        QTest::newRow("a broken code") << 7.0 << 170 << u"[\"\\"_s << QString();
    }
    void officeNumbers()
    {
        QFETCH(double, value);
        QFETCH(int, id);
        QFETCH(QString, code);
        QFETCH(QString, shown);
        QCOMPARE(Office::formatNumber(value, id, code), shown);
    }

    void officeSlides()
    {
        const QString p = m_dir.filePath(u"Talk.pptx"_s);
        const auto slide = [](const QByteArray &title, const QByteArray &body) {
            return "<p:sld xmlns:p=\"p\" xmlns:a=\"a\"><p:sp><p:nvPr><p:ph type=\"title\"/></p:nvPr><a:p><a:r><a:t>" + title + "</a:t></a:r></a:p></p:sp>"
                   "<p:sp><p:nvPr><p:ph idx=\"1\"/></p:nvPr>" + body + "</p:sp></p:sld>";
        };
        zip(p, {{"ppt/presentation.xml", "<p:presentation xmlns:p=\"p\"" + R + "><p:sldIdLst><p:sldId id=\"256\" r:id=\"r1\"/><p:sldId id=\"257\" r:id=\"r0\"/></p:sldIdLst></p:presentation>"},
                {"ppt/_rels/presentation.xml.rels", rels({"slides/slide1.xml", "slides/slide2.xml"})},
                {"ppt/slides/slide1.xml", slide("Second", "<a:p><a:r><a:t>x</a:t></a:r></a:p>")},
                {"ppt/slides/slide2.xml", slide("First", "<a:p><a:r><a:rPr b=\"1\"/><a:t>Warm up</a:t></a:r></a:p><a:p/>")}});
        const QJsonArray slides = office(p).value(u"slides").toArray();
        QCOMPARE(slides.size(), 2);
        QCOMPARE(slides.at(0).toObject().value(u"title").toString(), u"First"_s);
        QCOMPARE(slides.at(0).toObject().value(u"html").toString(), u"<p>•&nbsp;&nbsp;<b>Warm up</b></p>\n"_s);
        QCOMPARE(slides.at(1).toObject().value(u"title").toString(), u"Second"_s);
    }

    // Files made to break a reader: each ends quickly, with a sentence or with what could be read
    void officeHostile()
    {
        const QString p = m_dir.filePath(u"bad.docx"_s);
        const auto error = [&](const Office::Limits &l = {}) { return office(p, l).value(u"error").toString(); };
        QElapsedTimer t;
        t.start();
        write(u"bad.docx"_s, "PK\x03\x04 and nothing more");
        QVERIFY(!error().isEmpty());
        write(u"bad.docx"_s, QByteArray::fromHex("d0cf11e0a1b11ae1") + QByteArray(600, 'x'));
        QVERIFY(error().contains(u"password"_s));
        write(u"bad.docx"_s, "");
        QVERIFY(!error().isEmpty());
        zip(p, {{"hello.txt", "no document"}});
        QVERIFY(!error().isEmpty());
        zip(p, {{"word/document.xml", "not xml at all"}});
        QVERIFY(!error().isEmpty());
        // entities that double and double
        zip(p, {{"word/document.xml", "<!DOCTYPE d [<!ENTITY a \"aaaaaaaaaa\"><!ENTITY b \"&a;&a;&a;&a;&a;&a;&a;&a;&a;&a;\"><!ENTITY c SYSTEM \"file:///etc/passwd\">]>" + W + para("&b;&c;") + WE}});
        QVERIFY(!error().isEmpty());
        // 200 MB of blanks in a few hundred KB
        zip(p, {{"word/document.xml", W + para(QByteArray(200 << 20, ' ')) + WE}});
        QVERIFY(QFileInfo(p).size() < 2 << 20);
        QuickLook ql;
        ql.setHelper(QStringLiteral(SHELF_QUICKLOOK));
        ql.show({p}, 0);
        QTRY_VERIFY_WITH_TIMEOUT(ql.officeState() != u"loading", 20000);
        Office::Limits small;
        small.unpacked = 1 << 20;
        QVERIFY(error(small).contains(u"large"_s));
        // more files than any document has
        small.entries = 100;
        zip(p, {{"word/document.xml", W + WE}}, 200);
        QVERIFY(error(small).contains(u"too many"_s));
        // elements nested without end, inside tables inside tables
        QByteArray deep = W;
        for (int i = 0; i < 100000; ++i) deep += "<w:tbl><w:tr><w:tc>";
        zip(p, {{"word/document.xml", deep}});
        QVERIFY(!error().isEmpty());
        // a long text: its beginning, and that there is more
        small = {};
        small.text = 1000;
        QByteArray book = W;
        for (int i = 0; i < 1000; ++i) book += para("Twenty characters it");
        zip(p, {{"word/document.xml", book + WE}});
        const QJsonObject cut = office(p, small);
        QVERIFY(cut.value(u"truncated").toBool() && cut.value(u"html").toString().contains(u"Twenty"_s) && cut.value(u"html").toString().size() < 4000);
        // broken off in the middle of a table: what is there, properly closed
        zip(p, {{"word/document.xml", W + "<w:tbl><w:tr><w:tc><w:p><w:r><w:t>half</w:t>"}});
        QVERIFY(office(p).value(u"html").toString().contains(u"half</td></tr></table>"_s));
        // small files that would be laid out for minutes: a row of a million cells, wide cells, a look for every letter, a
        // line without an end. The table's grid and the pieces of text stay few
        const auto html = [&] { return office(p).value(u"html").toString(); };
        zip(p, {{"word/document.xml", W + "<w:tbl><w:tr>" + QByteArray("<w:tc></w:tc>").repeated(1000000) + "</w:tr></w:tbl>" + WE}});
        QVERIFY(QFileInfo(p).size() < 200000);
        QCOMPARE(html().count(u"<td"_s), 63);
        zip(p, {{"word/document.xml", W + "<w:tbl>" + QByteArray("<w:tr>" + QByteArray("<w:tc><w:tcPr><w:gridSpan w:val=\"100\"/></w:tcPr></w:tc>").repeated(63) + "</w:tr>").repeated(5000) + "</w:tbl>" + WE}});
        QVERIFY(html().count(u"<tr>"_s) < 400);
        const QByteArray bold = "<w:r><w:rPr><w:b/></w:rPr><w:t>a</w:t></w:r>";
        zip(p, {{"word/document.xml", W + "<w:p>" + QByteArray(bold + "<w:r><w:t>b</w:t></w:r>").repeated(150000) + "</w:p>" + WE}});
        QVERIFY(html().count(u"<b>"_s) < 25000);
        zip(p, {{"word/document.xml", W + "<w:p>" + bold.repeated(25000) + "</w:p>" + WE}});
        QCOMPARE(html(), u"<p><b>"_s + QString(10000, u'a') + u"</b></p>\n<p><b>"_s + QString(10000, u'a') + u"</b></p>\n<p><b>"_s + QString(5000, u'a') + u"</b></p>\n"_s);
        // one long string in every cell of every sheet
        const QString same = m_dir.filePath(u"same.xlsx"_s);
        zip(same, {{"xl/workbook.xml", "<workbook" + R + "><sheets>" + QByteArray("<sheet name=\"a\" r:id=\"r0\"/>").repeated(8) + "</sheets></workbook>"},
                   {"xl/_rels/workbook.xml.rels", rels({"s.xml"})},
                   {"xl/s.xml", "<worksheet>" + QByteArray("<row>" + QByteArray("<c t=\"s\"><v>0</v></c>").repeated(60) + "</row>").repeated(500) + "</worksheet>"},
                   {"xl/sharedStrings.xml", "<sst><si><t>" + QByteArray(500, 'W') + "</t></si></sst>"}});
        QVERIFY(Office::read(same).size() < 4'000'000);
        QVERIFY(office(same).value(u"sheets").toArray().at(7).toObject().value(u"truncated").toBool());
        // a cell a billion rows down and columns to the right
        const QString x = m_dir.filePath(u"bad.xlsx"_s);
        zip(x, {{"xl/workbook.xml", "<workbook" + R + "><sheets><sheet name=\"a\" r:id=\"r0\"/><sheet name=\"b\" r:id=\"r9\"/></sheets></workbook>"},
                {"xl/_rels/workbook.xml.rels", rels({"../../../etc/passwd"})}});
        QCOMPARE(office(x).value(u"sheets").toArray().size(), 1);
        zip(x, {{"xl/workbook.xml", "<workbook" + R + "><sheets><sheet name=\"a\" r:id=\"r0\"/></sheets></workbook>"},
                {"xl/_rels/workbook.xml.rels", rels({"s.xml"})},
                {"xl/s.xml", "<worksheet><row r=\"1\"><c r=\"XFDXFDXFD1\"><v>1</v></c><c r=\"ZZ1\"><v>1</v></c><c t=\"s\"><v>-5</v></c><c r=\"A1\" t=\"s\"><v>99999999999</v></c></row><row r=\"2000000000\"><c r=\"A1\"><v>1</v></c></row></worksheet>"}});
        const QJsonObject sheet = office(x).value(u"sheets").toArray().at(0).toObject();
        QVERIFY(sheet.value(u"rows").toArray().size() <= 1 && sheet.value(u"truncated").toBool());
        // noise in the place of every byte
        QFile f(m_dir.filePath(u"Essay.docx"_s));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray good = f.readAll();
        for (int i = 0; i < good.size(); i += 3) {
            QByteArray b = good;
            b[i] = char(b.at(i) ^ 0x5a);
            write(u"bad.docx"_s, b);
            QVERIFY(!Office::read(p).isEmpty());
        }
        for (int i = 0; i < good.size(); i += 16) {
            write(u"bad.docx"_s, good.left(i));
            QVERIFY(!Office::read(p).isEmpty());
        }
        QVERIFY2(t.elapsed() < 60000, qPrintable(QString::number(t.elapsed())));
    }

    void dbusAdaptor()
    {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            QSKIP("no session bus");
        const QString name = u"org.shelf.QuickLook1.Test%1"_s.arg(QCoreApplication::applicationPid());
        QVERIFY(bus.registerService(name));
        QuickLook ql;
        new QuickLookAdaptor(&ql);
        QVERIFY(bus.registerObject(u"/QuickLook"_s, &ql));
        QDBusInterface iface(name, u"/QuickLook"_s, u"org.shelf.QuickLook1"_s, bus);
        QVERIFY(iface.isValid());
        QSignalSpy vis(&ql, &QuickLook::visibleChanged);
        const QStringList files = {m_dir.filePath(u"photo.png"_s), m_dir.filePath(u"notes.txt"_s)};
        // call asynchronously and spin the loop: the service is in this process
        iface.asyncCall(u"Show"_s, files, 1);
        QTRY_VERIFY(ql.isVisible());
        QCOMPARE(ql.fileName(), u"notes.txt"_s);
        QTRY_COMPARE(iface.property("Visible").toBool(), true);
        QCOMPARE(iface.property("CurrentIndex").toInt(), 1);
        QVERIFY(iface.property("CurrentUri").toString().endsWith(u"notes.txt"_s));
        iface.asyncCall(u"Toggle"_s, files, 0);
        QTRY_VERIFY(!ql.isVisible());
        iface.asyncCall(u"Toggle"_s, files, 0);
        QTRY_VERIFY(ql.isVisible());
        QCOMPARE(ql.kind(), u"image"_s);
        iface.asyncCall(u"Hide"_s);
        QTRY_VERIFY(!ql.isVisible());
        bus.unregisterObject(u"/QuickLook"_s);
        bus.unregisterService(name);
    }
};

QTEST_MAIN(TestQuickLook)
#include "tst_quicklook.moc"
