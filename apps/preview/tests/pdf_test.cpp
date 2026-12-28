// Changing PDFs without losing any: page order, deletion, rotation, Markup, forms, passwords, and everything that goes wrong
// in between. The reference is always the file on disk, opened again.
#include "document.h"

#include <QDir>
#include <QFile>
#include <QImageWriter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <sys/stat.h>

using namespace Qt::StringLiterals;
using Saved = Document::Saved;

static QByteArray stream(const QByteArray &s) { return "<</Length " + QByteArray::number(s.size()) + ">>stream\n" + s + "\nendstream"; }
static QByteArray makePdf(const QList<QByteArray> &objects)
{
    QByteArray out = "%PDF-1.7\n", table;
    for (int i = 0; i < objects.size(); ++i) {
        table += QByteArray::number(out.size()).rightJustified(10, '0') + " 00000 n \n";
        out += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
    }
    const QByteArray n = QByteArray::number(objects.size() + 1), x = QByteArray::number(out.size());
    return out + "xref\n0 " + n + "\n0000000000 65535 f \n" + table + "trailer\n<</Size " + n + "/Root 1 0 R>>\nstartxref\n" + x + "\n%%EOF\n";
}
// four pages, the third turned by the file itself, with an outline
static QByteArray fourPages()
{
    QList<QByteArray> o{"<</Type/Catalog/Pages 2 0 R/Outlines 12 0 R>>", "<</Type/Pages/Count 4/Kids[4 0 R 6 0 R 8 0 R 10 0 R]>>", "<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"};
    for (int i = 0; i < 4; ++i) {
        o << QByteArray("<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 400]") + (i == 2 ? "/Rotate 90" : "") + "/Contents " + QByteArray::number(5 + 2 * i) + " 0 R/Resources<</Font<</F 3 0 R>>>>>>";
        o << stream("BT /F 40 Tf 40 300 Td (Page " + QByteArray::number(i + 1) + ") Tj ET 1 0 0 rg 0 0 50 50 re f");
    }
    o << "<</Type/Outlines/First 13 0 R/Last 13 0 R/Count 1>>" << "<</Title(Third)/Parent 12 0 R/Dest[8 0 R/Fit]>>";
    return makePdf(o);
}
static QByteArray formPdf()
{
    const QByteArray w = "<</Type/Annot/Subtype/Widget/F 4/P 3 0 R/MK<</BC[0 0 0]>>";
    return makePdf({"<</Type/Catalog/Pages 2 0 R/AcroForm<</Fields[6 0 R 7 0 R 8 0 R]/DR<</Font<</Helv 4 0 R/ZaDb 9 0 R>>>>/DA(/Helv 12 Tf 0 g)>>>>",
                    "<</Type/Pages/Count 2/Kids[3 0 R 10 0 R]>>",
                    "<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 400]/Contents 5 0 R/Resources<</Font<</F 4 0 R>>>>/Annots[6 0 R 7 0 R 8 0 R]>>",
                    "<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>", stream("BT /F 14 Tf 20 360 Td (Name) Tj ET"),
                    w + "/FT/Tx/T(name)/Rect[80 350 280 372]/DA(/Helv 12 Tf 0 g)>>",
                    w + "/FT/Btn/T(ok)/Rect[80 310 100 330]/DA(/ZaDb 12 Tf 0 g)/AS/Off/V/Off/AP<</N<</Yes 11 0 R/Off 12 0 R>>>>>>",
                    w + "/FT/Ch/Ff 131072/T(size)/Rect[80 270 180 292]/DA(/Helv 12 Tf 0 g)/Opt[(Small)(Medium)(Large)]/V(Small)>>",
                    "<</Type/Font/Subtype/Type1/BaseFont/ZapfDingbats>>", "<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 400]/Resources<<>>>>",
                    "<</Type/XObject/Subtype/Form/BBox[0 0 20 20]/Resources<</Font<</ZaDb 9 0 R>>>>/Length 36>>stream\nq BT /ZaDb 16 Tf 3 4 Td (4) Tj ET Q\nendstream",
                    "<</Type/XObject/Subtype/Form/BBox[0 0 20 20]/Length 0>>stream\n\nendstream"});
}

class PdfTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/preview-XXXXXX"_s};
    QByteArray m_path = qgetenv("PATH");
    int m_n = 0;

    QString file(const QByteArray &bytes, const QString &name = u"doc.pdf"_s)
    {
        const QString d = m_dir.path() + u'/' + QString::number(++m_n);
        QDir().mkpath(d);
        QFile f(d + u'/' + name);
        if (f.open(QIODevice::WriteOnly)) f.write(bytes);
        return f.fileName();
    }
    static QByteArray get(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<unreadable>"); }
    static QStringList texts(const Document &d)
    {
        QStringList l;
        for (int i = 0; i < d.pageCount(); ++i) l << d.pageText(i).trimmed();
        return l;
    }
    QString encrypted(const QByteArray &bytes, const QStringList &extra = {})
    {
        const QString in = file(bytes), out = QFileInfo(in).path() + u"/secret.pdf"_s;
        QProcess::execute(u"qpdf"_s, QStringList{u"--encrypt"_s, u"--user-password=Zugspitze"_s, u"--owner-password=boss"_s, u"--bits=256"_s} + extra + QStringList{u"--"_s, in, out});
        return out;
    }
    // a `qpdf` that does `script` ("$REAL" is the real one)
    void fakeQpdf(const QByteArray &script)
    {
        const QString real = QStandardPaths::findExecutable(u"qpdf"_s);
        const QString f = file("#!/bin/sh\nREAL='" + real.toUtf8() + "'\n" + script + "\n", u"qpdf"_s);
        ::chmod(QFile::encodeName(f).constData(), 0755);
        qputenv("PATH", QByteArray(QFile::encodeName(QFileInfo(f).path()) + ':' + m_path));
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.path() + u"/state"_s));
        Document d;
        QString error;
        if (!d.open(file(fourPages()), &error)) QSKIP(qPrintable(error));
        if (QStandardPaths::findExecutable(u"qpdf"_s).isEmpty()) QSKIP("no qpdf");
    }
    void cleanup() { qputenv("PATH", m_path); }

    void arrange()
    {
        const QString p = file(fourPages());
        ::chmod(QFile::encodeName(p).constData(), 0640);
        Document d;
        QVERIFY(d.open(p));
        QCOMPARE(texts(d), QStringList({u"Page 1"_s, u"Page 2"_s, u"Page 3"_s, u"Page 4"_s}));
        QVERIFY(!d.edited());
        QVERIFY(!d.movePages({1}, 1) && !d.movePages({1}, 2));   // dropped where it was
        QVERIFY(!d.edited());
        QVERIFY(d.movePages({3}, 0));                            // 4 1 2 3
        QVERIFY(d.removePages({2}));                             // 4 1 3
        d.rotatePages({0}, 90);
        d.rotatePages({2}, -90);                                 // the one the file turns itself
        const QStringList want{u"Page 4"_s, u"Page 1"_s, u"Page 3"_s};
        QCOMPARE(texts(d), want);
        QVERIFY(!d.removePages({0, 1, 2}));                      // never all of them
        QCOMPARE(get(p), fourPages());                           // nothing written yet
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        QVERIFY(!d.edited());
        Document again;
        QVERIFY(again.open(p));
        QCOMPARE(texts(again), want);
        QCOMPARE(again.renderedPage(0).size(), QSize(800, 600));
        QCOMPARE(again.renderedPage(1).size(), QSize(600, 800));
        QCOMPARE(again.renderedPage(2).size(), QSize(600, 800));
        QVERIFY(get(p).contains("/Outlines"));
        struct stat st;
        QVERIFY(::stat(QFile::encodeName(p).constData(), &st) == 0);
        QCOMPARE(st.st_mode & 0777, 0640u);
        // on from here: the second save must not turn or drop anything twice
        d.rotatePages({1}, 180);
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        QVERIFY(again.open(p));
        QCOMPARE(texts(again), want);
        QCOMPARE(again.renderedPage(0).size(), QSize(800, 600));
        // undo reaches back over a save, and that can be saved too
        while (d.canUndo()) d.undo();
        QVERIFY(d.edited());
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), fourPages());                           // byte for byte
    }
    void insertPages()
    {
        const QString p = file(fourPages()), other = file(formPdf(), u"form.pdf"_s);
        const QByteArray otherBytes = get(other);
        Document d;
        QVERIFY(d.open(p));
        const auto in = d.insertFile(other, 1);
        QVERIFY2(in.count == 2, qPrintable(in.reason));
        QCOMPARE(d.currentPage(), 1);
        QStringList now = texts(d);
        QVERIFY(now.at(1).startsWith(u"Name"_s));
        now.removeAt(1);
        QCOMPARE(now, QStringList({u"Page 1"_s, QString(), u"Page 2"_s, u"Page 3"_s, u"Page 4"_s}));
        QVERIFY(d.edited());
        QCOMPARE(get(p), fourPages());                           // nothing written yet
        // the inserted form can be filled in, and undo goes back through all of it
        QCOMPARE(d.fields(1).size(), 3);
        QVERIFY(d.setField(1, 0, u"Tanner"_s));
        QCOMPARE(d.insertFile(other, 6).count, 2);               // what was typed survives the next insertion
        QCOMPARE(d.fields(1).at(0).value, u"Tanner"_s);
        QCOMPARE(d.fields(6).at(0).value, QString());
        d.undo();
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        Document again;
        QVERIFY(again.open(p));
        QCOMPARE(again.pageCount(), 6);
        QCOMPARE(again.fields(1).at(0).value, u"Tanner"_s);
        QCOMPARE(again.pageText(3).trimmed(), u"Page 2"_s);
        QVERIFY(get(p).contains("/Outlines"));
        while (d.canUndo()) d.undo();
        QCOMPARE(texts(d), QStringList({u"Page 1"_s, u"Page 2"_s, u"Page 3"_s, u"Page 4"_s}));
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(get(p), fourPages());                           // byte for byte
        while (d.canRedo()) d.redo();
        QCOMPARE(d.pageCount(), 8);
        // two files as one step
        while (d.canUndo()) d.undo();
        QCOMPARE(d.insertFile(other, 0).count, 2);
        QCOMPARE(d.insertFile(p, 2, {}, true).count, 4);         // the document's own file, too
        QCOMPARE(d.pageCount(), 10);
        d.undo();
        QCOMPARE(d.pageCount(), 4);
        QVERIFY(!d.canUndo());
        QCOMPARE(get(other), otherBytes);
    }
    void insertPicture()
    {
        QImage im(1200, 600, QImage::Format_ARGB32);
        im.fill(Qt::blue);
        im.setDotsPerMeterX(2835);
        im.setDotsPerMeterY(2835);
        const QString pic = m_dir.path() + u"/photo.png"_s;
        QVERIFY(im.save(pic));
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        const auto in = d.insertFile(pic, 4);
        QVERIFY2(in.count == 1, qPrintable(in.reason));
        QCOMPARE(d.pageSize(4), QSize(600, 300));                // as wide as the page before it, 300 points
        QVERIFY(d.renderedPage(4).pixelColor(300, 150).blue() > 240);
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        Document again;
        QVERIFY(again.open(p));
        QCOMPARE(again.pageCount(), 5);
        Document picture;
        QVERIFY(picture.open(pic));
        QVERIFY(!picture.insertFile(p, 0).reason.isEmpty());     // a picture has no pages
    }
    void insertRefused()
    {
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        const auto unchanged = [&] { return d.pageCount() == 4 && !d.edited() && !d.canUndo() && get(p) == fourPages(); };
        for (const QByteArray &bad : {QByteArray(), QByteArray("%PDF-1.7 nonsense"), QByteArray("hello"), fourPages().first(200)}) {
            const auto in = d.insertFile(file(bad), 1);
            QVERIFY(in.count == 0 && !in.needsPassword);
            QVERIFY2(in.reason.contains(u"damaged"_s), qPrintable(in.reason));
            QVERIFY(unchanged());
        }
        QVERIFY(d.insertFile(m_dir.path() + u"/none.pdf"_s, 1).reason.contains(u"damaged"_s));
        // encrypted: asks, says when the password is wrong, and the document stays without one
        const QString secret = encrypted(formPdf());
        auto in = d.insertFile(secret, 1);
        QVERIFY(in.needsPassword && in.reason.contains(u"protected"_s) && unchanged());
        in = d.insertFile(secret, 1, u"nope"_s);
        QVERIFY(in.needsPassword && in.reason.contains(u"incorrect"_s) && unchanged());
        in = d.insertFile(secret, 1, u"Zugspitze"_s);
        QVERIFY2(in.count == 2, qPrintable(in.reason));
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        Document again;
        QVERIFY(again.open(p));                                  // no password
        QCOMPARE(again.pageCount(), 6);
        // the other way round the document stays encrypted
        Document e;
        QVERIFY(e.open(secret, nullptr, u"Zugspitze"_s));
        QCOMPARE(e.insertFile(file(fourPages()), 0).count, 4);
        QVERIFY2(e.save() == Saved::Ok, qPrintable(e.reason()));
        QVERIFY(!again.open(secret));
        QVERIFY(again.needsPassword());
        // its author allows no copies
        const QString closed = encrypted(formPdf(), {u"--extract=n"_s, u"--modify=none"_s});
        QVERIFY(d.insertFile(closed, 0, u"Zugspitze"_s).reason.contains(u"author"_s));
    }
    void insertFails()
    {
        const QString p = file(fourPages()), other = file(formPdf());
        Document d;
        QVERIFY(d.open(p));
        for (const char *script : {"exit 2", "for o; do :; done; echo broken > \"$o\"", "for o; do :; done; cp \"$2\" \"$o\""}) {
            fakeQpdf(script);
            const auto in = d.insertFile(other, 1);
            QVERIFY2(in.count == 0 && in.reason.contains(u"unchanged"_s), qPrintable(in.reason));
            QVERIFY(d.pageCount() == 4 && !d.edited() && !d.canUndo());
        }
        qputenv("PATH", m_path);
        QCOMPARE(d.insertFile(other, 1).count, 2);
        fakeQpdf("exit 2");                                      // and then the save: the file stays as it was
        QCOMPARE(d.save(), Saved::Failed);
        QCOMPARE(get(p), fourPages());
        QVERIFY(d.edited());
        QCOMPARE(d.pageCount(), 6);
        qputenv("PATH", m_path);
        QCOMPARE(d.save(), Saved::Ok);
    }
    void undoRedo()
    {
        Document d;
        QVERIFY(d.open(file(fourPages())));
        QVERIFY(d.removePages({0, 1}));
        d.undo();
        QCOMPARE(d.pageCount(), 4);
        QVERIFY(!d.edited());
        d.redo();
        QCOMPARE(texts(d), QStringList({u"Page 3"_s, u"Page 4"_s}));
        QVERIFY(d.edited());
        d.undo();
        QVERIFY(d.movePages({0, 2}, 4));
        QVERIFY(!d.canRedo());
        QCOMPARE(texts(d), QStringList({u"Page 2"_s, u"Page 4"_s, u"Page 1"_s, u"Page 3"_s}));
    }
    void markupOnTurnedPages()
    {
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        for (int page : {0, 2, 3}) {
            d.setCurrentPage(page);
            if (page == 3) d.rotate(90);
            Annotation a;
            a.start = QPointF(400, 100);
            a.end = QPointF(550, 200);
            a.stroke = a.fill = Qt::blue;
            d.addAnnotation(a);
        }
        QVERIFY(d.movePages({3}, 0));
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        Document again;
        QVERIFY(again.open(p));
        QCOMPARE(texts(again), QStringList({u"Page 4"_s, u"Page 1"_s, u"Page 2"_s, u"Page 3"_s}));   // still text
        for (int page : {0, 1, 3}) QCOMPARE(again.renderedPage(page).pixelColor(475, 150), QColor(Qt::blue));
        QCOMPARE(again.renderedPage(2).pixelColor(475, 150), QColor(Qt::white));
        d.setCurrentPage(1);                                     // still an object in the open window, and not drawn twice
        QVERIFY(d.removeAnnotation(0));
        QCOMPARE(d.save(), Saved::Ok);
        QVERIFY(again.open(p));
        QCOMPARE(again.renderedPage(1).pixelColor(475, 150), QColor(Qt::white));
    }
    void password()
    {
        const QString p = encrypted(fourPages());
        Document d;
        QString error;
        QVERIFY(!d.open(p, &error));
        QVERIFY(d.needsPassword());
        QVERIFY(!d.open(p, &error, u"wrong"_s));
        QVERIFY(d.needsPassword());
        QVERIFY(error.contains(u"incorrect"_s));
        QVERIFY(d.open(p, &error, u"Zugspitze"_s));
        QVERIFY(!d.needsPassword());
        QCOMPARE(d.pageCount(), 4);
        // saving: still encrypted, and the password was on no command line and in no file
        const QString seen = m_dir.path() + u"/seen"_s;
        fakeQpdf("{ echo \"$@\"; tr '\\0' '\\n' < /proc/$$/environ; for f in \"$@\"; do [ -f \"$f\" ] && cat \"$f\"; done; } > '" + seen.toUtf8() + "'\nexec \"$REAL\" \"$@\"");
        QVERIFY(d.movePages({0}, 4));
        QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
        QVERIFY(QFileInfo(seen).size() > 0);
        QVERIFY(!get(seen).contains("Zugspitze"));
        Document again;
        QVERIFY(!again.open(p));
        QVERIFY(again.needsPassword());
        QVERIFY(again.open(p, nullptr, u"Zugspitze"_s));
        QCOMPARE(texts(again).last(), u"Page 1"_s);
    }
    void authorForbidsChanges()
    {
        const QString p = encrypted(fourPages(), {u"--modify=none"_s});
        Document d;
        QVERIFY(d.open(p, nullptr, u"Zugspitze"_s));
        QVERIFY(!d.pagesLocked().isEmpty());
        QVERIFY(!d.movePages({0}, 4) && !d.removePages({0}));
        QVERIFY(d.open(p, nullptr, u"boss"_s));                  // the owner may
        QVERIFY2(d.pagesLocked().isEmpty(), qPrintable(d.pagesLocked()));
    }
    void form_data()
    {
        QTest::addColumn<bool>("secret");
        QTest::newRow("open") << false;
        QTest::newRow("with a password") << true;
    }
    void form()
    {
        QFETCH(bool, secret);
        const QString p = secret ? encrypted(formPdf()) : file(formPdf()), key = secret ? u"Zugspitze"_s : QString();
        Document d;
        QVERIFY(d.open(p, nullptr, key));
        auto f = d.fields(0);
        QCOMPARE(f.size(), 3);
        QCOMPARE(f.at(0).kind, Document::Field::Text);
        QCOMPARE(f.at(1).kind, Document::Field::Check);
        QCOMPARE(f.at(2).choices, QStringList({u"Small"_s, u"Medium"_s, u"Large"_s}));
        QCOMPARE(f.at(0).rect.toRect(), QRect(160, 56, 400, 44));
        const QImage empty = d.renderedPage(0);
        QVERIFY(d.setField(0, 0, u"Tanner C\u00f4t\u00e9"_s));
        QVERIFY(d.renderedPage(0) != empty);
        QVERIFY(d.setField(0, 1, u"1"_s));
        QVERIFY(d.setField(0, 2, u"Large"_s));
        d.undo();
        QCOMPARE(d.fields(0).at(2).value, u"Small"_s);
        d.redo();
        QCOMPARE(d.fields(0).at(2).value, u"Large"_s);
        for (const bool arranged : {false, true}) {
            if (arranged) {
                d.rotatePages({0}, 90);
                QCOMPARE(d.fields(0).at(0).rect.toRect(), QRect(800 - 56 - 44, 160, 44, 400));
                QVERIFY(d.movePages({0}, 2));
            }
            QVERIFY2(d.save() == Saved::Ok, qPrintable(d.reason()));
            Document again;
            QVERIFY(again.open(p, nullptr, key));
            f = again.fields(arranged ? 1 : 0);
            QCOMPARE(f.size(), 3);
            QCOMPARE(f.at(0).value, u"Tanner C\u00f4t\u00e9"_s);
            QCOMPARE(f.at(1).value, u"1"_s);
            QCOMPARE(f.at(2).value, u"Large"_s);
            QVERIFY(again.pageText(arranged ? 1 : 0).contains(u"Tanner"_s));
            QCOMPARE(QProcess::execute(u"qpdf"_s, {u"--password="_s + key, u"--check"_s, p}), 0);
        }
    }

    // ---- what goes wrong
    // what goes to the printer: the PDF as it looks here, open to a service that has no password; the file isn't touched
    void printing()
    {
        for (const bool secret : {false, true}) {
            const QString p = secret ? encrypted(formPdf()) : file(formPdf()), out = p + u".print.pdf"_s;
            const QByteArray before = get(p);
            Document d;
            QVERIFY(d.open(p, nullptr, secret ? u"Zugspitze"_s : QString()));
            QVERIFY(d.mayPrint() && d.printsAsItIs());
            PdfWorker::Drawing how;
            QVERIFY(d.drawnByFile(0, &how));
            QVERIFY(d.setField(0, 0, u"Filled in"_s));
            QVERIFY(!d.drawnByFile(0, &how));     // the worker's own copy of the PDF doesn't know that
            d.rotatePages({0}, 90);
            QString error;
            QVERIFY2(d.printable(out, &error), qPrintable(error));
            QVERIFY(d.edited());
            QCOMPARE(get(p), before);
            Document sent;
            QVERIFY2(sent.open(out, &error), qPrintable(error));     // without the password
            QCOMPARE(sent.fields(0).at(0).value, u"Filled in"_s);
            QCOMPARE(sent.pageSize(0), d.pageSize(0));
            QVERIFY(!d.printable(u"/nonexistent/x.pdf"_s, &error) && !error.isEmpty());
            QVERIFY(d.cropCurrentPage(QRect(0, 0, 100, 100)));
            QVERIFY(!d.printsAsItIs());           // then the pictures are printed
        }
    }

    void brokenTool_data()
    {
        QTest::addColumn<QByteArray>("script");
        const QByteArray out = "for last; do :; done\n";
        QTest::newRow("fails") << QByteArray("exit 2");
        QTest::newRow("dies") << QByteArray("kill -9 $$");
        QTest::newRow("writes nothing") << QByteArray("exit 0");
        QTest::newRow("writes rubbish") << QByteArray(out + "echo hello > \"$last\"");
        QTest::newRow("cut off") << QByteArray(out + "\"$REAL\" \"$@\"; head -c 700 \"$last\" > \"$last.x\"; mv \"$last.x\" \"$last\"");
        QTest::newRow("wrong pages") << QByteArray(out + "cat > /dev/null; cp \"$2\" \"$last\"");
    }
    void brokenTool()
    {
        QFETCH(QByteArray, script);
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        d.rotatePages({1}, 180);
        QVERIFY(d.movePages({3}, 0));
        fakeQpdf(script);
        QCOMPARE(d.save(), Saved::Failed);
        QVERIFY(!d.reason().isEmpty());
        QVERIFY(d.edited());
        QCOMPARE(get(p), fourPages());
        QCOMPARE(QDir(QFileInfo(p).path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
        qputenv("PATH", m_path);
        QCOMPARE(d.save(), Saved::Ok);
    }
    void changedByAnother()
    {
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        QVERIFY(d.removePages({0}));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(formPdf());
        f.close();
        QCOMPARE(d.save(), Saved::Conflict);
        QCOMPARE(get(p), formPdf());
        QVERIFY(d.edited());
        QCOMPARE(d.save(true), Saved::Ok);
        Document again;
        QVERIFY(again.open(p));
        QCOMPARE(again.pageCount(), 3);
    }
    void readOnly()
    {
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        QVERIFY(d.removePages({0}));
        ::chmod(QFile::encodeName(p).constData(), 0444);
        QCOMPARE(d.save(), Saved::Failed);
        QCOMPARE(get(p), fourPages());
        const QString other = QFileInfo(p).path() + u"/other.pdf"_s;
        QCOMPARE(d.saveTo(other), Saved::Ok);
        QCOMPARE(d.path(), other);
        QVERIFY(!d.edited());
    }
    void croppedPagesAreExportOnly()
    {
        const QString p = file(fourPages());
        Document d;
        QVERIFY(d.open(p));
        QVERIFY(d.cropCurrentPage(QRect(0, 0, 100, 100)));
        QVERIFY(!d.cantSave().isEmpty());
        QCOMPARE(d.save(), Saved::Failed);
        QCOMPARE(get(p), fourPages());
    }

    // ---- pictures
    void markupIntoAPicture()
    {
        QImage im(200, 100, QImage::Format_RGB32);
        im.fill(Qt::white);
        const QString p = file({}, u"Screenshot.png"_s), l = p + u".link"_s;
        QVERIFY(im.save(p, "PNG"));
        QVERIFY(QFile::link(p, l));
        Document d;
        QVERIFY(d.open(l));
        Annotation a;
        a.start = QPointF(20, 20);
        a.end = QPointF(80, 80);
        a.fill = Qt::red;
        d.addAnnotation(a);
        QVERIFY(d.edited());
        QCOMPARE(d.save(), Saved::Ok);
        QVERIFY(QFileInfo(l).isSymLink());
        QCOMPARE(QImage(p).pixelColor(50, 50), QColor(Qt::red));
        QCOMPARE(QImage(p).size(), im.size());
        QVERIFY(d.removeAnnotation(0));
        QCOMPARE(d.save(), Saved::Ok);
        QCOMPARE(QImage(p).pixelColor(50, 50), QColor(Qt::white));
    }
    void animationsStayWhole()
    {
        // two 1x1 frames
        const QByteArray gif = QByteArray::fromHex("47494638396101000100800000ffffff00000021f90400000000002c00000000010001000002024401"
                                                   "0021f90400000000002c000000000100010000020244010 03b"_ba.replace(" ", ""));
        const QString p = file(gif, u"a.gif"_s);
        Document d;
        if (!d.open(p)) QSKIP("no GIF plugin");
        d.rotate(90);
        QVERIFY(!d.cantSave().isEmpty());
        QCOMPARE(d.save(), Saved::Failed);
        QCOMPARE(get(p), gif);
    }
};

QTEST_MAIN(PdfTest)
#include "pdf_test.moc"
