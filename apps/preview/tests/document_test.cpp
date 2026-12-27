#include "../src/annotation.h"
#include "../src/document.h"
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include <csignal>
#include <sys/resource.h>

class DocumentTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void openPageRotateExport();
    void failedOpenPreservesDocument();
    void invalidPageAndExportFail();
    void cropCurrentPageKeepsSelectedPixels();
    void invalidCropLeavesPageUnchanged();
    void resizeScalesPixelsAndAnnotations();
    void resolutionChangeKeepsPixels();
    void exportFlattensAnnotations();
    void annotationsFollowRotateAndCrop();
    void removeAnnotation();
    void moveTo();
    void exportOnAFullDiskKeepsTheOldPicture();
};

void DocumentTest::exportOnAFullDiskKeepsTheOldPicture() {
    QTemporaryDir dir;
    qputenv("XDG_STATE_HOME", dir.filePath(QStringLiteral("state")).toUtf8());
    QImage noise(400, 400, QImage::Format_RGB32);
    for (int y = 0; y < 400; ++y)
        for (int x = 0; x < 400; ++x) noise.setPixel(x, y, QRandomGenerator::global()->generate());
    const QString in = dir.filePath(QStringLiteral("in.png")), out = dir.filePath(QStringLiteral("out.png"));
    QVERIFY(noise.save(in));
    QVERIFY(QImage(9, 9, QImage::Format_RGB32).save(out));
    Document doc;
    QVERIFY(doc.open(in));
    std::signal(SIGXFSZ, SIG_IGN);
    rlimit old;
    ::getrlimit(RLIMIT_FSIZE, &old);
    const rlimit small{65536, old.rlim_max};
    ::setrlimit(RLIMIT_FSIZE, &small);
    const bool ok = doc.saveImage(out, "png");
    ::setrlimit(RLIMIT_FSIZE, &old);
    QVERIFY(!ok);
    QCOMPARE(QImage(out).size(), QSize(9, 9));
    QVERIFY(doc.saveImage(out, "png"));
    QCOMPARE(QImage(out).size(), QSize(400, 400));
}

void DocumentTest::openPageRotateExport() {
    QTemporaryDir dir;
    const QString input = dir.filePath(QStringLiteral("sample.png"));
    QImage image(80, 40, QImage::Format_RGB32); image.fill(Qt::red);
    QVERIFY(image.save(input));
    Document doc;
    QString error;
    QVERIFY2(doc.open(input, &error), qPrintable(error));
    QCOMPARE(doc.pageCount(), 1);
    QCOMPARE(doc.currentPage(), 0);
    QCOMPARE(doc.renderedPage(0).size(), QSize(80, 40));
    doc.rotate(90);
    QCOMPARE(doc.renderedPage(0).size(), QSize(40, 80));
    const QString output = dir.filePath(QStringLiteral("export.png"));
    QVERIFY(doc.saveImage(output, QByteArrayLiteral("PNG")));
    QCOMPARE(QImage(output).size(), QSize(40, 80));
}

void DocumentTest::failedOpenPreservesDocument() {
    QTemporaryDir dir;
    QString input = dir.filePath(QStringLiteral("ok.png"));
    QImage(8, 6, QImage::Format_RGB32).save(input);
    Document doc;
    QVERIFY(doc.open(input));
    const QString before = doc.title();
    QVERIFY(!doc.open(dir.filePath(QStringLiteral("missing.png"))));
    QCOMPARE(doc.title(), before);
    QCOMPARE(doc.pageCount(), 1);
}

void DocumentTest::cropCurrentPageKeepsSelectedPixels() {
    QTemporaryDir dir;
    const QString input = dir.filePath(QStringLiteral("crop.png"));
    QImage source(10, 8, QImage::Format_RGB32);
    for (int y = 0; y < source.height(); ++y)
        for (int x = 0; x < source.width(); ++x)
            source.setPixelColor(x, y, QColor(x * 20, y * 25, 90));
    QVERIFY(source.save(input));
    Document doc;
    QVERIFY(doc.open(input));
    QVERIFY(doc.cropCurrentPage(QRect(2, 1, 4, 3)));
    const QImage cropped = doc.renderedPage(0);
    QCOMPARE(cropped.size(), QSize(4, 3));
    QCOMPARE(cropped.pixelColor(0, 0), source.pixelColor(2, 1));
    QCOMPARE(cropped.pixelColor(3, 2), source.pixelColor(5, 3));
}

void DocumentTest::invalidCropLeavesPageUnchanged() {
    QTemporaryDir dir;
    const QString input = dir.filePath(QStringLiteral("crop.png"));
    QImage source(10, 8, QImage::Format_RGB32); source.fill(Qt::cyan);
    QVERIFY(source.save(input));
    Document doc;
    QVERIFY(doc.open(input));
    QVERIFY(!doc.cropCurrentPage(QRect()));
    QVERIFY(!doc.cropCurrentPage(QRect(8, 6, 5, 5)));
    QCOMPARE(doc.renderedPage(0), source);
}

void DocumentTest::invalidPageAndExportFail() {
    Document doc;
    QVERIFY(!doc.saveImage(QStringLiteral("nowhere.png"), QByteArrayLiteral("PNG")));
    QVERIFY(doc.renderedPage(-1).isNull());
}

static QString whitePage(QTemporaryDir &dir, int w, int h) {
    const QString path = dir.filePath(QStringLiteral("white.png"));
    QImage image(w, h, QImage::Format_RGB32); image.fill(Qt::white);
    image.save(path);
    return path;
}

static bool isWhite(const QColor &c) { return c.red() > 245 && c.green() > 245 && c.blue() > 245; }

void DocumentTest::resizeScalesPixelsAndAnnotations() {
    QTemporaryDir dir;
    const QString input = dir.filePath(QStringLiteral("halves.png"));
    QImage source(40, 20, QImage::Format_RGB32);
    source.fill(Qt::blue);
    for (int y = 0; y < 20; ++y) for (int x = 0; x < 20; ++x) source.setPixelColor(x, y, Qt::red);
    QVERIFY(source.save(input));
    Document doc;
    QVERIFY(doc.open(input));
    Annotation a; a.kind = Annotation::Rectangle; a.start = QPointF(10, 5); a.end = QPointF(30, 15);
    doc.addAnnotation(a);
    QVERIFY(doc.resizeCurrentPage(QSize(80, 40)));
    const QImage resized = doc.renderedPage(0);
    QCOMPARE(resized.size(), QSize(80, 40));
    QCOMPARE(resized.pixelColor(5, 20), QColor(Qt::red));
    QCOMPARE(resized.pixelColor(75, 20), QColor(Qt::blue));
    QCOMPARE(doc.annotations(0).at(0).start, QPointF(20, 10));
    QCOMPARE(doc.annotations(0).at(0).end, QPointF(60, 30));
    QVERIFY(!doc.resizeCurrentPage(QSize(0, 10)));
    QCOMPARE(doc.renderedPage(0).size(), QSize(80, 40));
}

void DocumentTest::resolutionChangeKeepsPixels() {
    QTemporaryDir dir;
    Document doc;
    QVERIFY(doc.open(whitePage(dir, 30, 20)));
    doc.setResolution(144);
    QCOMPARE(doc.renderedPage(0).size(), QSize(30, 20));
    QVERIFY(qAbs(doc.resolution() - 144) < 0.5);
    const QString out = dir.filePath(QStringLiteral("dpi.png"));
    QVERIFY(doc.saveImage(out, QByteArrayLiteral("PNG")));
    QVERIFY(qAbs(QImage(out).dotsPerMeterX() * 0.0254 - 144) < 1);
}

void DocumentTest::exportFlattensAnnotations() {
    QTemporaryDir dir;
    Document doc;
    QVERIFY(doc.open(whitePage(dir, 200, 200)));
    Annotation rect; rect.kind = Annotation::Rectangle; rect.start = QPointF(20, 20); rect.end = QPointF(80, 80);
    rect.stroke = QColor(Qt::red); rect.lineWidth = 6;
    Annotation oval; oval.kind = Annotation::Oval; oval.start = QPointF(110, 20); oval.end = QPointF(190, 80);
    oval.stroke = QColor(Qt::blue); oval.fill = QColor(Qt::green); oval.lineWidth = 4;
    Annotation arrow; arrow.kind = Annotation::Arrow; arrow.start = QPointF(20, 120); arrow.end = QPointF(180, 120);
    arrow.stroke = QColor(Qt::red); arrow.lineWidth = 6;
    Annotation hl; hl.kind = Annotation::Highlight; hl.start = QPointF(20, 140); hl.end = QPointF(100, 160);
    hl.fill = QColor(255, 220, 0);
    Annotation text; text.kind = Annotation::Text; text.start = QPointF(110, 140); text.text = QStringLiteral("Hi");
    text.stroke = QColor(Qt::black); text.fontSize = 30;
    for (const auto &a : {rect, oval, arrow, hl, text}) doc.addAnnotation(a);
    QCOMPARE(doc.annotations(0).size(), 5);
    QVERIFY(isWhite(doc.renderedPage(0).pixelColor(20, 50)));   // the page itself stays editable
    const QString out = dir.filePath(QStringLiteral("marked.png"));
    QVERIFY(doc.saveImage(out, QByteArrayLiteral("PNG")));
    const QImage img(out);
    QCOMPARE(img.size(), QSize(200, 200));
    QCOMPARE(img.pixelColor(20, 50), QColor(Qt::red));              // rectangle edge
    QVERIFY(isWhite(img.pixelColor(50, 50)));                        // rectangle has no fill
    QCOMPARE(img.pixelColor(150, 50), QColor(Qt::green));           // oval fill
    QCOMPARE(img.pixelColor(150, 21), QColor(Qt::blue));            // oval border (top)
    QCOMPARE(img.pixelColor(100, 120), QColor(Qt::red));            // arrow shaft
    QCOMPARE(img.pixelColor(60, 150), QColor(255, 220, 0));         // highlight multiplies onto white
    int dark = 0;
    for (int y = 140; y < 185; ++y) for (int x = 110; x < 170; ++x) if (img.pixelColor(x, y).lightness() < 100) ++dark;
    QVERIFY2(dark > 20, "text annotation must be drawn");
    QVERIFY(isWhite(img.pixelColor(5, 195)));
}

void DocumentTest::annotationsFollowRotateAndCrop() {
    QTemporaryDir dir;
    Document doc;
    QVERIFY(doc.open(whitePage(dir, 100, 50)));
    Annotation a; a.kind = Annotation::Rectangle; a.start = QPointF(10, 10); a.end = QPointF(30, 20);
    doc.addAnnotation(a);
    doc.rotate(90);   // clockwise: (x, y) -> (h - y, x)
    QCOMPARE(doc.renderedPage(0).size(), QSize(50, 100));
    QRectF r = doc.annotations(0).at(0).rect();
    QVERIFY2(qAbs(r.left() - 30) < 1.01 && qAbs(r.top() - 10) < 1.01 && qAbs(r.width() - 10) < 0.01 && qAbs(r.height() - 20) < 0.01,
             qPrintable(QStringLiteral("rotated rect %1,%2 %3x%4").arg(r.left()).arg(r.top()).arg(r.width()).arg(r.height())));
    QVERIFY(doc.cropCurrentPage(QRect(20, 5, 30, 60)));
    r = doc.annotations(0).at(0).rect();
    QVERIFY(qAbs(r.left() - 10) < 1.01 && qAbs(r.top() - 5) < 1.01 && qAbs(r.width() - 10) < 0.01);
}

void DocumentTest::removeAnnotation() {
    QTemporaryDir dir;
    Document doc;
    QVERIFY(doc.open(whitePage(dir, 20, 20)));
    Annotation a; a.kind = Annotation::Line; a.start = QPointF(0, 10); a.end = QPointF(20, 10);
    QCOMPARE(doc.addAnnotation(a), 0);
    QVERIFY(doc.removeAnnotation(0));
    QVERIFY(!doc.removeAnnotation(0));
    QVERIFY(doc.annotations(0).isEmpty());
}

void DocumentTest::moveTo() {
    QTemporaryDir dir;
    Document doc;
    const QString p = whitePage(dir, 20, 20), q = dir.filePath(QStringLiteral("new.png")), taken = dir.filePath(QStringLiteral("taken.png"));
    QVERIFY(QFile::copy(p, taken));
    QVERIFY(doc.open(p));
    doc.rotate(90);
    QCOMPARE(doc.moveTo(taken), Document::Saved::Failed);
    QVERIFY(!doc.reason().isEmpty());
    QCOMPARE(doc.moveTo(q), Document::Saved::Ok);
    QVERIFY(!QFileInfo::exists(p) && QFileInfo::exists(q));
    QCOMPARE(doc.title(), QStringLiteral("new.png"));
    QVERIFY(doc.edited());
    QCOMPARE(doc.save(), Document::Saved::Ok);
    QVERIFY(QFile::remove(q));
    QCOMPARE(doc.moveTo(p), Document::Saved::Conflict);
    QCOMPARE(doc.path(), q);
}

QTEST_MAIN(DocumentTest)
#include "document_test.moc"
