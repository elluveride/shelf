// Pages moved, deleted, turned, drawn on, undone, looked at and saved in any order: what is shown and what is in the file
// always is what a simple list of pages says it must be.
#include "document.h"

#include <QPainter>
#include <QPdfWriter>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace Qt::StringLiterals;

struct Sheet {
    int id, turned = 0, notes = 0;
    bool operator==(const Sheet &) const = default;
};
using Sheets = QList<Sheet>;

class PageMixTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/pagemix-XXXXXX"_s};

    // each page has a colour and a width of its own
    static QColor colour(int id) { return QColor::fromHsv(id * 40, 255, 200); }
    static int points(int id) { return 200 + 20 * id; }
    QString pdf(int pages, int from = 0)
    {
        const QString path = m_dir.filePath(from ? u"other.pdf"_s : u"mix.pdf"_s);
        QPdfWriter w(path);
        w.setPageMargins({});
        w.setResolution(72);
        for (int i = 0; i < pages; ++i) {
            w.setPageSize(QPageSize(QSizeF(points(from + i), 500), QPageSize::Point, {}, QPageSize::ExactMatch));
            static QPainter p;
            if (i == 0) p.begin(&w); else w.newPage();
            p.fillRect(0, 0, 1000, 1000, colour(from + i));
            if (i == pages - 1) p.end();
        }
        return path;
    }
    static QByteArray read(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
    static QString differs(const Document &d, const Sheets &want, bool look, bool flat)
    {
        if (d.pageCount() != want.size()) return u"%1 pages, not %2"_s.arg(d.pageCount()).arg(want.size());
        for (int i = 0; i < want.size(); ++i) {
            const Sheet &s = want.at(i);
            const QSize size = d.pageSize(i);
            const int width = qRound((s.turned % 180 ? size.height() : size.width()) * 500.0 / (s.turned % 180 ? size.width() : size.height()));
            if (qAbs(width - points(s.id)) > 2) return u"page %1 is %2 wide, not %3"_s.arg(i).arg(width).arg(points(s.id));
            if (!flat && d.annotations(i).size() != s.notes) return u"page %1 has %2 notes, not %3"_s.arg(i).arg(d.annotations(i).size()).arg(s.notes);
            if (!look) continue;
            const QImage image = d.renderedPage(i);
            if (image.size() != size) return u"page %1's picture has another size"_s.arg(i);
            const QColor c = image.pixelColor(image.width() - 9, image.height() - 9), w = colour(s.id);
            if (qAbs(c.red() - w.red()) + qAbs(c.green() - w.green()) + qAbs(c.blue() - w.blue()) > 24) return u"page %1 shows another page"_s.arg(i);
        }
        return {};
    }

private Q_SLOTS:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void anyOrder_data()
    {
        QTest::addColumn<int>("seed");
        for (int i = 1; i <= 12; ++i) QTest::addRow("%d", i) << i;
    }
    void anyOrder()
    {
        if (QStandardPaths::findExecutable(u"qpdf"_s).isEmpty()) QSKIP("no qpdf");
        QFETCH(int, seed);
        QRandomGenerator r(seed);
        const QString other = pdf(2, 7), file = pdf(8);   // the other file's pages: one that looks like a page here, one new
        const QByteArray otherBytes = read(other);
        Document d;
        QString error;
        QVERIFY2(d.open(file, &error), qPrintable(error));
        Sheets now;
        for (int i = 0; i < 8; ++i) now.append(Sheet{i});
        QList<Sheets> undo, redo;
        const auto step = [&] { undo.append(now); redo.clear(); };
        int saves = 0;
        for (int n = 0; n < 120; ++n) {
            const int count = now.size(), page = r.bounded(count);
            QString what;
            switch (r.bounded(10)) {
            case 0: case 1: {
                QList<int> rows;
                for (int i = 0; i < count; ++i) if (r.bounded(4) == 0) rows.append(i);
                const int before = r.bounded(count + 1);
                Sheets to;
                for (int i = 0; i <= count; ++i) {
                    if (i == before) for (int k : std::as_const(rows)) to.append(now.at(k));
                    if (i < count && !rows.contains(i)) to.append(now.at(i));
                }
                what = u"move"_s;
                const Sheets was = now;
                if (d.movePages(rows, before)) { step(); now = to; }
                else QCOMPARE(to, was);
                break;
            }
            case 2:
                what = u"delete"_s;
                if (count > 3 && r.bounded(2)) { QVERIFY(d.removePages({page})); step(); now.removeAt(page); }
                break;
            case 3:
                what = u"turn"_s;
                d.rotatePages({page}, 90);
                step();
                now[page].turned = (now[page].turned + 90) % 360;
                break;
            case 4: {
                what = u"note"_s;
                Annotation a;
                a.kind = Annotation::Rectangle;
                a.start = {20, 20};
                a.end = {60, 60};
                d.setCurrentPage(page);
                d.addAnnotation(a);
                step();
                ++now[page].notes;
                break;
            }
            case 5: case 6:
                what = u"undo"_s;
                QCOMPARE(d.canUndo(), !undo.isEmpty());
                if (!undo.isEmpty()) { d.undo(); redo.append(now); now = undo.takeLast(); }
                break;
            case 7:
                what = u"redo"_s;
                QCOMPARE(d.canRedo(), !redo.isEmpty());
                if (!redo.isEmpty()) { d.redo(); undo.append(now); now = redo.takeLast(); }
                break;
            case 8: {
                if (r.bounded(3)) break;
                what = u"save"_s;
                ++saves;
                QVERIFY2(d.save() == Document::Saved::Ok, qPrintable(d.reason()));
                QVERIFY(!d.edited());
                Document again;
                QVERIFY2(again.open(file, &error), qPrintable(error));
                const QString wrong = differs(again, now, true, true);
                QVERIFY2(wrong.isEmpty(), qPrintable(u"step %1, in the file: %2"_s.arg(n).arg(wrong)));
                break;
            }
            case 9: {
                if (count > 24 || r.bounded(3)) break;
                what = u"insert"_s;
                const int before = r.bounded(count + 1);
                const Document::Inserted in = d.insertFile(other, before);
                QVERIFY2(in.count == 2, qPrintable(in.reason));
                step();
                now.insert(before, Sheet{7});
                now.insert(before + 1, Sheet{8});
                break;
            }
            }
            while (undo.size() > 100) undo.removeFirst();
            const QString wrong = differs(d, now, r.bounded(4) == 0, false);
            QVERIFY2(wrong.isEmpty(), qPrintable(u"step %1, %2: %3"_s.arg(n).arg(what, wrong)));
        }
        QVERIFY(saves > 0);
        QCOMPARE(read(other), otherBytes);
    }
};

QTEST_MAIN(PageMixTest)
#include "pagemix_test.moc"
