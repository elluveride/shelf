#include "../src/adjustsize.h"
#include "alert.h"
#include "../src/launch.h"
#include "../src/previewwindow.h"
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QToolButton>
#include <QAction>
#include <QImage>
#include <QLabel>
#include <QTemporaryDir>
#include <QtTest>

class PreviewIntegrationTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void loadFitRotateExportAndRender();
    void cropSelectionApplyAndCancel();
    void argumentsOpenDocument();
    void badArgumentShowsErrorNotDialog();
    void adjustSizeDialogResizesPage();
    void markupDrawMoveDeleteAndExport();
};

void PreviewIntegrationTest::loadFitRotateExportAndRender() {
    const QString screenshot = qEnvironmentVariable("PREVIEW_SCREENSHOT");
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString sample = temp.filePath(QStringLiteral("synthetic.png"));
    QImage sampleImage(1200, 800, QImage::Format_RGB32);
    for (int y = 0; y < sampleImage.height(); ++y)
        for (int x = 0; x < sampleImage.width(); ++x)
            sampleImage.setPixelColor(x, y, QColor(x * 255 / 1199, y * 255 / 799, 180));
    QVERIFY(sampleImage.save(sample));
    PreviewWindow window;
    window.resize(900, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window) || window.isVisible());
    QVERIFY2(window.loadDocument(sample), "sample image failed to load");
    QCoreApplication::processEvents();
    auto *thumbnails = window.findChild<QListWidget *>(QStringLiteral("pages"));
    QVERIFY(thumbnails);
    QCOMPARE(thumbnails->viewMode(), QListView::IconMode);
    QCOMPARE(thumbnails->count(), 1);
    QCOMPARE(thumbnails->item(0)->text(), QStringLiteral("Page 1"));
    QCOMPARE(thumbnails->textElideMode(), Qt::ElideNone);
    QVERIFY(thumbnails->gridSize().height() > thumbnails->iconSize().height());

    auto *canvas = window.findChild<QLabel *>(QStringLiteral("canvas"));
    QVERIFY(canvas);
    QVERIFY(!canvas->pixmap().isNull());
    const QSize fitSize = canvas->pixmap().size();
    auto *scroll = window.findChild<QScrollArea *>();
    QVERIFY(scroll);
    QVERIFY(fitSize.width() <= scroll->viewport()->width());
    QVERIFY(fitSize.height() <= scroll->viewport()->height());
    const QRect imageGeometry = canvas->geometry();
    const QSize viewportSize = scroll->viewport()->size();
    QVERIFY2(qAbs(2 * imageGeometry.x() - (viewportSize.width() - imageGeometry.width())) <= 2,
             "fitted image must be horizontally centered in the viewport");
    QVERIFY2(qAbs(2 * imageGeometry.y() - (viewportSize.height() - imageGeometry.height())) <= 2,
             qPrintable(QStringLiteral("fitted image vertical centering mismatch: viewport=%1 widget=%2 y=%3")
                 .arg(viewportSize.height()).arg(imageGeometry.height()).arg(imageGeometry.y())));

    QAction *rotate = nullptr;
    QAction *fit = nullptr;
    for (auto *action : window.findChildren<QAction *>()) {
        if (action->text() == QStringLiteral("Rotate")) rotate = action;
        if (action->text() == QStringLiteral("Fit")) fit = action;
    }
    QVERIFY(rotate); QVERIFY(fit);
    rotate->trigger();
    QCoreApplication::processEvents();
    const QSize rotatedSize = canvas->pixmap().size();
    QVERIFY(qAbs(double(rotatedSize.width()) / rotatedSize.height() - double(fitSize.height()) / fitSize.width()) < 0.02);
    fit->trigger();
    QCoreApplication::processEvents();
    const QRect rotatedGeometry = canvas->geometry();
    const QSize rotatedViewport = scroll->viewport()->size();
    QVERIFY(qAbs(2 * rotatedGeometry.x() - (rotatedViewport.width() - rotatedGeometry.width())) <= 2);
    QVERIFY(qAbs(2 * rotatedGeometry.y() - (rotatedViewport.height() - rotatedGeometry.height())) <= 2);

    const QString exported = temp.filePath(QStringLiteral("export.png"));
    QVERIFY(window.exportImage(exported));
    QCOMPARE(QImage(exported).size(), QSize(800, 1200));
    if (!screenshot.isEmpty()) {
        const QImage capture = window.grab().toImage();
        QVERIFY(!capture.isNull());
        QVERIFY(capture.save(screenshot, "PNG"));
        QCOMPARE(QImage(screenshot).size(), capture.size());
        QVERIFY(QImage(screenshot).pixelColor(capture.width()/2, capture.height()/2) != QColor(Qt::black));
    }
}

void PreviewIntegrationTest::cropSelectionApplyAndCancel() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString sample = temp.filePath(QStringLiteral("crop-source.png"));
    QImage source(120, 80, QImage::Format_RGB32);
    for (int y = 0; y < source.height(); ++y)
        for (int x = 0; x < source.width(); ++x)
            source.setPixelColor(x, y, QColor(x * 2, y * 3, (x + y) % 255));
    QVERIFY(source.save(sample));

    PreviewWindow window;
    window.resize(900, 640);
    window.show();
    QVERIFY(window.loadDocument(sample));
    QCoreApplication::processEvents();
    auto *canvas = window.findChild<QLabel *>(QStringLiteral("canvas"));
    QVERIFY(canvas);
    auto actionByText = [&window](const QString &label) {
        for (QAction *action : window.findChildren<QAction *>())
            if (action->text() == label) return action;
        return static_cast<QAction *>(nullptr);
    };
    auto *crop = actionByText(QStringLiteral("Crop"));
    auto *apply = actionByText(QStringLiteral("Apply Crop"));
    auto *cancel = actionByText(QStringLiteral("Cancel Crop"));
    QVERIFY(crop); QVERIFY(apply); QVERIFY(cancel);
    auto dragCrop = [&] {
        const QPoint start(canvas->width() / 6, canvas->height() / 6);
        const QPoint end(canvas->width() * 5 / 6, canvas->height() * 5 / 6);
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(canvas, end);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, end);
        QCoreApplication::processEvents();
    };

    crop->trigger();
    QVERIFY(!apply->isEnabled());
    dragCrop();
    QVERIFY(apply->isEnabled());
    cancel->trigger();
    const QString canceledExport = temp.filePath(QStringLiteral("cancelled.png"));
    QVERIFY(window.exportImage(canceledExport));
    QCOMPARE(QImage(canceledExport), source);

    crop->trigger(); dragCrop(); apply->trigger();
    const QString croppedExport = temp.filePath(QStringLiteral("cropped.png"));
    QVERIFY(window.exportImage(croppedExport));
    const QImage cropped = QImage(croppedExport);
    QVERIFY(cropped.width() > 0 && cropped.width() < source.width());
    QVERIFY(cropped.height() > 0 && cropped.height() < source.height());
    QCOMPARE(cropped.pixelColor(0, 0), source.pixelColor(20, 13));
}

static QString writeImage(QTemporaryDir &dir, const QString &name, int w, int h, const QColor &c) {
    const QString path = dir.filePath(name);
    QImage image(w, h, QImage::Format_RGB32); image.fill(c);
    image.save(path);
    return path;
}

static QAction *actionNamed(QWidget &window, const QString &label) {
    for (QAction *action : window.findChildren<QAction *>())
        if (action->text() == label) return action;
    return nullptr;
}

void PreviewIntegrationTest::argumentsOpenDocument() {
    QTemporaryDir temp;
    const QString path = writeImage(temp, QStringLiteral("argv.png"), 64, 48, Qt::darkGreen);
    PreviewWindow window;
    window.show();
    QString error;
    QVERIFY2(openFromArguments(window, {QStringLiteral("shelf-preview"), path}, &error), qPrintable(error));
    QCoreApplication::processEvents();
    QVERIFY(error.isEmpty());
    QCOMPARE(window.document().title(), QStringLiteral("argv.png"));
    QCOMPARE(window.document().renderedPage(0).size(), QSize(64, 48));
    for (QWidget *w : QApplication::topLevelWidgets()) QVERIFY(!qobject_cast<QFileDialog *>(w));
    // no argument: nothing opened, nothing reported
    PreviewWindow empty;
    QVERIFY(openFromArguments(empty, {QStringLiteral("shelf-preview")}, &error));
    QCOMPARE(empty.document().pageCount(), 0);
}

void PreviewIntegrationTest::badArgumentShowsErrorNotDialog() {
    PreviewWindow window;
    window.show();
    QString error;
    const QString missing = QStringLiteral("/nonexistent/shelf-preview-missing.png");
    QVERIFY(!openFromArguments(window, {QStringLiteral("shelf-preview"), missing}, &error));
    QVERIFY(error.contains(QStringLiteral("shelf-preview-missing.png")));
    QCoreApplication::processEvents();
    shelfui::Alert *box = nullptr;
    for (QWidget *w : QApplication::topLevelWidgets()) {
        QVERIFY2(!qobject_cast<QFileDialog *>(w), "a bad path must not open the file dialog");
        if (auto *b = qobject_cast<shelfui::Alert *>(w); b && b->isVisible()) box = b;
    }
    QVERIFY2(box, "a bad path must be reported");
    QVERIFY(box->title().contains(QStringLiteral("shelf-preview-missing.png")));
    box->close();
}

void PreviewIntegrationTest::adjustSizeDialogResizesPage() {
    QTemporaryDir temp;
    const QString path = writeImage(temp, QStringLiteral("size.png"), 400, 300, Qt::white);
    PreviewWindow window;
    window.show();
    QVERIFY(window.loadDocument(path));
    AdjustSizeDialog dialog(window.document().renderedPage(0).size(), window.document().resolution(), &window);
    auto *width = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("width"));
    auto *height = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("height"));
    QVERIFY(width); QVERIFY(height);
    width->setValue(200);
    QCOMPARE(height->value(), 150.0);
    QCOMPARE(dialog.model().pixelSize(), QSize(200, 150));
    window.applyAdjustSize(dialog.model());
    QCOMPARE(window.document().renderedPage(0).size(), QSize(200, 150));
    const QString out = temp.filePath(QStringLiteral("small.png"));
    QVERIFY(window.exportImage(out));
    QCOMPARE(QImage(out).size(), QSize(200, 150));
    QVERIFY(actionNamed(window, QStringLiteral("Adjust Size…")));
}

void PreviewIntegrationTest::markupDrawMoveDeleteAndExport() {
    QTemporaryDir temp;
    const QString path = writeImage(temp, QStringLiteral("markup.png"), 400, 300, Qt::white);
    PreviewWindow window;
    window.resize(900, 640);
    window.show();
    QVERIFY(window.loadDocument(path));
    QCoreApplication::processEvents();
    auto *markup = actionNamed(window, QStringLiteral("Show Markup Toolbar"));
    QVERIFY(markup);
    QVERIFY(!window.markupToolbarVisible());
    markup->trigger();
    QVERIFY(window.markupToolbarVisible());
    auto *rectangle = actionNamed(window, QStringLiteral("Rectangle"));
    QVERIFY(rectangle);
    rectangle->trigger();
    auto *canvas = window.findChild<QLabel *>(QStringLiteral("canvas"));
    QVERIFY(canvas);
    const double s = double(canvas->width()) / 400.0;   // widget px per image px
    auto toWidget = [s](double x, double y) { return QPoint(qRound(x * s), qRound(y * s)); };
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, toWidget(100, 100));
    QTest::mouseMove(canvas, toWidget(200, 150));
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, toWidget(200, 200));
    QCOMPARE(window.document().annotations(0).size(), 1);
    QCOMPARE(window.document().annotations(0).at(0).kind, Annotation::Rectangle);
    QCOMPARE(window.selectedAnnotation(), 0);

    const QString first = temp.filePath(QStringLiteral("first.png"));
    QVERIFY(window.exportImage(first));
    const QImage drawn(first);
    QVERIFY2(drawn.pixelColor(100, 150) != QColor(Qt::white), "exported image must contain the rectangle");
    QCOMPARE(drawn.pixelColor(150, 150), QColor(Qt::white));

    // move the selected shape 50 image px right by dragging its border
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, toWidget(100, 150));
    QTest::mouseMove(canvas, toWidget(125, 150));
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, toWidget(150, 150));
    const QRectF moved = window.document().annotations(0).at(0).rect();
    QVERIFY2(qAbs(moved.left() - 150) < 2, qPrintable(QString::number(moved.left())));
    const QString second = temp.filePath(QStringLiteral("second.png"));
    QVERIFY(window.exportImage(second));
    QCOMPARE(QImage(second).pixelColor(100, 150), QColor(Qt::white));
    QVERIFY(QImage(second).pixelColor(150, 150) != QColor(Qt::white));

    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(window.document().annotations(0).isEmpty());
    const QString third = temp.filePath(QStringLiteral("third.png"));
    QVERIFY(window.exportImage(third));
    QCOMPARE(QImage(third), QImage(path).convertToFormat(QImage(third).format()));
}

QTEST_MAIN(PreviewIntegrationTest)
#include "preview_integration_test.moc"
