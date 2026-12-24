// Signatures: drawn, kept privately, put on a page, moved, resized, turned, saved into a picture and a PDF.
#include "document.h"
#include "pagecanvas.h"
#include "previewwindow.h"
#include "signature.h"

#include <QAbstractButton>
#include <QAction>
#include <QMenu>
#include <QPainter>
#include <QPdfWriter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

class SignatureTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/signature-XXXXXX"_s};

    static int mode(const QString &path)
    {
        struct stat st;
        return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? int(st.st_mode & 07777) : -1;
    }
    static void draw(QWidget *pad, const QList<QPoint> &points)
    {
        QTest::mousePress(pad, Qt::LeftButton, {}, points.first());
        for (const QPoint &p : points) QTest::mouseMove(pad, p);
        QTest::mouseRelease(pad, Qt::LeftButton, {}, points.last());
    }
    static QAction *named(QMenu *menu, const QString &text)
    {
        for (QAction *a : menu->actions()) if (a->text() == text) return a;
        return nullptr;
    }
    // what a click on "Create Signature…" leads to: two strokes, Done
    static void create(PreviewWindow &w)
    {
        auto *menu = w.findChild<QMenu *>(u"signatureMenu"_s);
        QVERIFY(menu);
        Q_EMIT menu->aboutToShow();
        QVERIFY(named(menu, u"Create Signature…"_s));
        named(menu, u"Create Signature…"_s)->trigger();
        auto *dialog = w.findChild<SignatureDialog *>();
        QVERIFY(dialog && dialog->isVisible());
        auto *done = dialog->findChild<QAbstractButton *>(u"signatureDone"_s), *clear = dialog->findChild<QAbstractButton *>(u"signatureClear"_s);
        auto *pad = dialog->findChild<SignaturePad *>();
        QVERIFY(!done->isEnabled() && !clear->isEnabled());
        QTest::mouseClick(pad, Qt::LeftButton, {}, {40, 40});
        QVERIFY(!done->isEnabled());                             // a click is no signature
        clear->click();
        QVERIFY(pad->strokes().isEmpty() && !clear->isEnabled());
        draw(pad, {{60, 120}, {90, 40}, {120, 120}, {150, 40}, {180, 120}});
        draw(pad, {{60, 80}, {200, 80}});
        QCOMPARE(pad->strokes().size(), 2);
        QVERIFY(done->isEnabled());
        done->click();
        QTRY_VERIFY(!w.findChild<SignatureDialog *>());
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.path() + u"/state"_s));
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_dir.path() + u"/data"_s));
        QVERIFY(SignatureStore::path().startsWith(m_dir.path()));
    }

    void store()
    {
        const mode_t old = ::umask(0);                          // even then
        Signature s;
        QVERIFY(Signature::fromDrawing({QPolygonF{{10, 10}, {110, 60}}, QPolygonF{{20, 20}}}, &s));
        QCOMPARE(s.aspect(), 2.0);
        QVERIFY(SignatureStore::add(s));
        QVERIFY(SignatureStore::add(s));
        ::umask(old);
        const QString file = SignatureStore::path(), dir = QFileInfo(file).path();
        QCOMPARE(mode(file), 0600);
        QCOMPARE(mode(dir), 0700);
        QCOMPARE(QDir(dir).entryList(QDir::Files | QDir::Hidden).size(), 1);   // no temporary file stays
        auto all = SignatureStore::load();
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(0).strokes.size(), 2);
        QCOMPARE(all.at(0).strokes.at(0).last(), QPointF(2, 1));
        QVERIFY(all.at(0).id != all.at(1).id);
        ::chmod(QFile::encodeName(file).constData(), 0644);      // someone loosened it: the next save tightens it
        QVERIFY(SignatureStore::remove(all.at(0).id));
        QCOMPARE(SignatureStore::load().size(), 1);
        QCOMPARE(mode(file), 0600);
        for (const QByteArray &junk : {QByteArray("{"), QByteArray("[]"), QByteArray("{\"signatures\":[1,{\"id\":\"a\",\"strokes\":[[1,\"x\"],[1e300,2]]},{\"strokes\":3}]}")}) {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(junk);
            f.close();
            QVERIFY(SignatureStore::load().isEmpty());
        }
        // keeping a new one doesn't write over a file this can't read (damaged, or of a later version)
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{\"signatures\": [ cut off"); }
        QVERIFY(SignatureStore::add(s));
        QCOMPARE(SignatureStore::load().size(), 1);
        const QStringList aside = QDir(dir).entryList({u"*.damaged-*"_s}, QDir::Files);
        QCOMPARE(aside.size(), 1);
        { QFile f(dir + u'/' + aside.at(0)); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), QByteArray("{\"signatures\": [ cut off")); }
        QVERIFY(QFile::remove(dir + u'/' + aside.at(0)));
        // many large ones: the file stays one that can be read back, the oldest go
        QPolygonF scrawl;
        for (int i = 0; i < 19000; ++i) scrawl.append({200 + 100 * std::sin(i * 0.7123), 90 + 80 * std::cos(i * 1.317)});
        Signature large;
        QVERIFY(Signature::fromDrawing({scrawl}, &large));
        for (int i = 0; i < 20; ++i) { large.id = QString::number(i); QVERIFY(SignatureStore::add(large)); }
        QVERIFY(SignatureStore::load().size() >= 5);
        QCOMPARE(SignatureStore::load().last().id, u"19"_s);
        QVERIFY(QFile::remove(file));
        // a folder that can't be written to: said, not swallowed
        ::chmod(QFile::encodeName(dir).constData(), 0500);
        QFile::remove(file);
        qputenv("XDG_DATA_HOME", "/proc/nowhere");
        QString error;
        QVERIFY(!SignatureStore::add(s, &error) && !error.isEmpty());
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_dir.path() + u"/data"_s));
    }

    void onAPicture()
    {
        const QString file = m_dir.filePath(u"page.png"_s);
        QImage white(1000, 800, QImage::Format_RGB32);
        white.fill(Qt::white);
        QVERIFY(white.save(file));
        PreviewWindow w;
        w.show();
        QVERIFY(w.loadDocument(file));
        create(w);
        QCOMPARE(SignatureStore::load().size(), 1);
        QCOMPARE(w.document().annotations(0).size(), 1);
        const Annotation placed = w.document().annotations(0).at(0);
        QCOMPARE(placed.kind, Annotation::Signature);
        QCOMPARE(w.selectedAnnotation(), 0);
        QVERIFY(QRectF(0, 0, 1000, 800).contains(placed.rect()));
        QVERIFY(QLineF(placed.rect().center(), QPointF(500, 400)).length() < 30);
        // the menu now offers it
        auto *menu = w.findChild<QMenu *>(u"signatureMenu"_s);
        Q_EMIT menu->aboutToShow();
        QCOMPARE(menu->findChildren<SignatureRow *>().size() + w.findChildren<SignatureRow *>().size() > 0, true);

        // the bottom right corner dragged: larger, same shape, the top left stays
        auto *canvas = w.findChild<PageCanvas *>();
        QTest::qWait(50);
        const double s = canvas->width() / 1000.0;
        const auto at = [s](const QPointF &p) { return (p * s).toPoint(); };
        const QRectF was = placed.rect();
        const QPointF corner = was.bottomRight(), to = corner + QPointF(100, 100 / (was.width() / was.height()));
        QTest::mousePress(canvas, Qt::LeftButton, {}, at(corner));
        QTest::mouseMove(canvas, at((corner + to) / 2));
        QTest::mouseMove(canvas, at(to));
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, at(to));
        Annotation bigger = w.document().annotations(0).at(0);
        QVERIFY2(qAbs(bigger.rect().width() - was.width() - 100) < 6, qPrintable(QString::number(bigger.rect().width() - was.width())));
        QVERIFY(QLineF(bigger.rect().topLeft(), was.topLeft()).length() < 0.01);
        QVERIFY(qAbs(bigger.rect().width() / bigger.rect().height() - was.width() / was.height()) < 0.01);
        QVERIFY(bigger.lineWidth > placed.lineWidth);
        QVERIFY(bigger.strokes.at(0).boundingRect().right() <= bigger.rect().right() + 1);
        // moved
        QTest::mousePress(canvas, Qt::LeftButton, {}, at(bigger.rect().center()));
        QTest::mouseMove(canvas, at(bigger.rect().center() + QPointF(-60, 80)));
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, at(bigger.rect().center() + QPointF(-60, 80)));
        const Annotation moved = w.document().annotations(0).at(0);
        QVERIFY(QLineF(moved.rect().center(), bigger.rect().center() + QPointF(-60, 80)).length() < 5);
        // each is one step back
        const auto action = [&w](const QString &text) { for (QAction *a : w.findChildren<QAction *>()) if (a->text() == text) return a; return static_cast<QAction *>(nullptr); };
        action(u"Undo"_s)->trigger();
        QCOMPARE(w.document().annotations(0).at(0).rect(), bigger.rect());
        action(u"Undo"_s)->trigger();
        QCOMPARE(w.document().annotations(0).at(0).rect(), was);
        action(u"Redo"_s)->trigger();
        action(u"Save"_s)->trigger();
        QVERIFY(!w.document().edited());
        const QImage saved(file);
        const QPointF first = bigger.strokes.at(1).at(1);        // on the horizontal line
        QVERIFY2(qGray(saved.pixel(first.toPoint())) < 90, qPrintable(QString::number(qGray(saved.pixel(first.toPoint())))));
        QCOMPARE(saved.pixelColor(2, 2), QColor(Qt::white));
    }

    void onAPdf()
    {
        const QString file = m_dir.filePath(u"contract.pdf"_s);
        {
            QPdfWriter pdf(file);
            pdf.setPageSize(QPageSize(QSizeF(300, 400), QPageSize::Point));
            QPainter p(&pdf);
            p.setFont(QFont(u"Helvetica"_s, 30));
            p.drawText(QPoint(200, 900), u"Contract"_s);
        }
        Document d;
        QString error;
        if (!d.open(file, &error)) QSKIP(qPrintable(error));
        if (QStandardPaths::findExecutable(u"qpdf"_s).isEmpty()) QSKIP("no qpdf");
        PageCanvas canvas(d);
        canvas.resize(600, 800);
        canvas.addSignature(SignatureStore::load().first());
        QCOMPARE(d.annotations(0).size(), 1);
        d.rotate(90);                                            // it turns with its page
        const Annotation turned = d.annotations(0).at(0);
        QVERIFY(turned.rect().height() > turned.rect().width());
        QVERIFY(turned.rect().adjusted(-1, -1, 1, 1).contains(turned.strokes.at(0).boundingRect()));
        QVERIFY2(d.save() == Document::Saved::Ok, qPrintable(d.reason()));
        Document again;
        QVERIFY(again.open(file));
        QCOMPARE(again.pageSize(0), QSize(800, 600));
        QVERIFY(again.pageText(0).contains(u"Contract"_s));       // still text
        const QPointF on = turned.strokes.at(1).at(1);
        QVERIFY(qGray(again.renderedPage(0).pixel(on.toPoint())) < 90);
    }
};

QTEST_MAIN(SignatureTest)
#include "signature_test.moc"
