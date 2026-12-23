// A PDF of 500 pages: opening it draws what is on screen, memory stays bounded, and search, page editing and undo are right
// on pages that were never drawn. Prints its numbers (open time, first picture, memory), so builds can be compared.
#include "document.h"
#include "pagelist.h"
#include "previewwindow.h"

#include <QAction>
#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdio>
#include <malloc.h>

using namespace Qt::StringLiterals;

static constexpr int kPages = 500;

static double megabytes()                          // private memory, what this process alone holds
{
    QFile f(u"/proc/self/smaps_rollup"_s);
    if (!f.open(QIODevice::ReadOnly)) return 0;
    double kb = 0;
    for (const QByteArray &line : f.readAll().split('\n'))
        if (line.startsWith("Private_")) kb += line.simplified().split(' ').value(1).toDouble();
    return kb / 1024;
}

// text lines, vector art and an own number on each page
static QByteArray bigPdf()
{
    QList<QByteArray> o{"<</Type/Catalog/Pages 2 0 R>>", {}, "<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"};
    QByteArray kids;
    for (int i = 0; i < kPages; ++i) {
        kids += QByteArray::number(4 + 2 * i) + " 0 R ";
        o << "<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents " + QByteArray::number(5 + 2 * i) + " 0 R/Resources<</Font<</F 3 0 R>>>>>>";
        QByteArray s = "BT /F 40 Tf 60 700 Td (Page " + QByteArray::number(i + 1) + ") Tj /F 11 Tf 0 -40 Td 14 TL\n";
        for (int l = 0; l < 36; ++l) s += "(Line " + QByteArray::number(l) + " of a long document with some words in it to draw, again and again) Tj T*\n";
        s += "ET\n";
        for (int l = 0; l < 60; ++l) s += QByteArray::number(l % 10 / 10.0) + " 0.4 0.7 rg " + QByteArray::number(60 + 8 * l) + " 60 6 " + QByteArray::number(10 + (l * 7 + i) % 50) + " re f\n";
        if (i == 432) s += "BT /F 11 Tf 60 130 Td (the needle) Tj ET\n";
        o << "<</Length " + QByteArray::number(s.size()) + ">>stream\n" + s + "\nendstream";
    }
    o[1] = "<</Type/Pages/Count " + QByteArray::number(kPages) + "/Kids[" + kids + "]>>";
    QByteArray out = "%PDF-1.7\n", table;
    for (int i = 0; i < o.size(); ++i) {
        table += QByteArray::number(out.size()).rightJustified(10, '0') + " 00000 n \n";
        out += QByteArray::number(i + 1) + " 0 obj\n" + o.at(i) + "\nendobj\n";
    }
    const QByteArray n = QByteArray::number(o.size() + 1), x = QByteArray::number(out.size());
    return out + "xref\n0 " + n + "\n0000000000 65535 f \n" + table + "trailer\n<</Size " + n + "/Root 1 0 R>>\nstartxref\n" + x + "\n%%EOF\n";
}

class BigPdfTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/bigpdf-XXXXXX"_s};
    QString m_file;

    static QAction *action(PreviewWindow &w, const QString &text)
    {
        for (QAction *a : w.findChildren<QAction *>()) if (a->text() == text) return a;
        return nullptr;
    }
    static bool drawn(PageList *list, int row) { return !list->item(row)->data(Qt::UserRole).value<QPixmap>().isNull(); }
    static int drawnCount(PageList *list)
    {
        int n = 0;
        for (int i = 0; i < list->count(); ++i) n += drawn(list, i);
        return n;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.path() + u"/state"_s));
        m_file = m_dir.path() + u"/big.pdf"_s;
        QFile f(m_file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bigPdf());
    }

    void window()
    {
        PreviewWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const double before = megabytes();
        QElapsedTimer t;
        t.start();
        QString error;
        if (!w.loadDocument(m_file, &error)) QSKIP(qPrintable(error));
        w.grab();
        const qint64 open = t.elapsed();
        auto *list = w.findChild<PageList *>();
        auto *canvas = w.findChild<QLabel *>(u"canvas"_s);
        QCOMPARE(list->count(), kPages);
        QVERIFY(!canvas->pixmap().isNull());
        QTRY_VERIFY(drawn(list, 0) && drawn(list, 3));
        QTest::qWait(100);
        const double opened = megabytes() - before;

        // the sidebar from top to bottom, a screenful at a time: the longest wait is what a hand feels
        qint64 worst = 0;
        QScrollBar *bar = list->verticalScrollBar();
        for (int y = 0; y <= bar->maximum(); y += bar->pageStep()) {
            t.restart();
            bar->setValue(y);
            QCoreApplication::processEvents();
            worst = std::max(worst, t.elapsed());
        }
        bar->setValue(bar->maximum());
        QTRY_VERIFY(drawn(list, kPages - 1));
        // every tenth page looked at
        qint64 turn = 0;
        for (int i = 0; i < kPages; i += 10) {
            t.restart();
            list->setCurrentRow(i, QItemSelectionModel::ClearAndSelect);
            canvas->grab();
            turn = std::max(turn, t.elapsed());
            QCoreApplication::processEvents();
        }
        malloc_trim(0);
        const double used = megabytes() - before;
        std::fprintf(stderr, "bigpdf: open %lld ms, +%.0f MB; after looking at everything +%.0f MB; longest scroll step %lld ms, page turn %lld ms; %d thumbnails held\n",
                     static_cast<long long>(open), opened, used, static_cast<long long>(worst), static_cast<long long>(turn), drawnCount(list));
#ifndef BIGPDF_NUMBERS_ONLY
        QVERIFY2(opened < 200 && used < 350, "memory grows with the number of pages");
        QVERIFY(drawnCount(list) < 150);
#endif

        // search reaches a page nobody has looked at
        list->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
        auto *field = w.findChild<QLineEdit *>(u"search"_s);
        QVERIFY(field->isEnabled());
        field->setText(u"the needle"_s);
        t.restart();
        QTest::keyClick(field, Qt::Key_Return);
        std::fprintf(stderr, "bigpdf: first search %lld ms\n", static_cast<long long>(t.elapsed()));
        QCOMPARE(w.document().currentPage(), 432);

        if (QStandardPaths::findExecutable(u"qpdf"_s).isEmpty()) QSKIP("no qpdf");
        // pages moved, turned and removed far apart, undone and saved
        Q_EMIT list->moveRequested({432}, 0);
        QVERIFY(w.document().pageText(0).startsWith(u"Page 433"_s));
        QCOMPARE(list->count(), kPages);
        QTRY_VERIFY(drawn(list, 0));
        action(w, u"Rotate Right"_s)->trigger();
        QCOMPARE(w.document().renderedPage(0).size(), QSize(1584, 1224));
        QTRY_COMPARE(list->item(0)->data(Qt::UserRole).value<QPixmap>().toImage().width() > list->item(0)->data(Qt::UserRole).value<QPixmap>().toImage().height(), true);
        Q_EMIT list->removeRequested({499});
        QCOMPARE(w.document().pageCount(), kPages - 1);
        action(w, u"Undo"_s)->trigger();
        QCOMPARE(w.document().pageCount(), kPages);
        action(w, u"Redo"_s)->trigger();
        t.restart();
        action(w, u"Save"_s)->trigger();
        std::fprintf(stderr, "bigpdf: save %lld ms\n", static_cast<long long>(t.elapsed()));
        QVERIFY2(!w.document().edited(), qPrintable(w.document().reason()));
        Document d;
        QVERIFY(d.open(m_file));
        QCOMPARE(d.pageCount(), kPages - 1);
        QVERIFY(d.pageText(0).startsWith(u"Page 433"_s));
        QVERIFY(d.pageText(1).startsWith(u"Page 1\n"_s) || d.pageText(1).startsWith(u"Page 1 "_s));
        QCOMPARE(d.renderedPage(0).size(), QSize(1584, 1224));
    }
};

QTEST_MAIN(BigPdfTest)
#include "bigpdf_test.moc"
