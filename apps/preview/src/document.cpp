#include "document.h"

#include <QFileInfo>
#include <QImageReader>
#include <QTransform>

#include <cmath>
#ifdef SHELF_HAVE_POPPLER
#include <poppler/qt6/poppler-qt6.h>
#endif

using namespace Qt::StringLiterals;

// what macOS says for any file it can't make sense of
static bool failed(QString *error) {
    if (error) *error = u"It may be damaged or use a file format that Preview doesn’t recognize."_s;
    return false;
}

bool Document::open(const QString &path, QString *error) {
    if (error) error->clear();
    QVector<QImage> loaded;
    QStringList loadedText;
    if (QFileInfo(path).suffix().compare(u"pdf"_s, Qt::CaseInsensitive) == 0) {
#ifdef SHELF_HAVE_POPPLER
        std::unique_ptr<Poppler::Document> pdf(Poppler::Document::load(path));
        if (!pdf) return failed(error);
        if (pdf->isLocked()) { if (error) *error = u"It’s protected with a password, which Preview can’t ask for yet."_s; return false; }
        pdf->setRenderHint(Poppler::Document::Antialiasing);
        pdf->setRenderHint(Poppler::Document::TextAntialiasing);
        for (int i = 0; i < pdf->numPages(); ++i) {
            std::unique_ptr<Poppler::Page> p(pdf->page(i));
            if (!p) continue;
            loaded.push_back(p->renderToImage(144, 144));
            loadedText.push_back(p->text(QRectF()));
        }
#else
        if (error) *error = u"PDF support requires poppler-qt6"_s;
        return false;
#endif
    } else {
        QImageReader reader(path); reader.setAutoTransform(true);
        QImage image = reader.read();
        if (image.isNull()) return failed(error);
        loaded.push_back(image);
        loadedText.push_back(QString());
    }
    if (loaded.isEmpty()) { return failed(error); }
    pages = std::move(loaded);
    texts = std::move(loadedText);
    notes = QVector<QVector<Annotation>>(pages.size());
    name = QFileInfo(path).fileName();
    file = QFileInfo(path).absoluteFilePath();
    page = 0;
    return true;
}

bool Document::saveImage(const QString &path, const QByteArray &format) const {
    if (pages.isEmpty()) return false;
    return flattenedPage(page).save(path, format.isEmpty() ? nullptr : format.constData());
}

void Document::setCurrentPage(int value) { if (!pages.isEmpty()) page = qBound(0, value, pages.size() - 1); }
QImage Document::renderedPage(int index) const { return index >= 0 && index < pages.size() ? pages.at(index) : QImage{}; }
QImage Document::flattenedPage(int index) const {
    return index >= 0 && index < pages.size() ? flattenAnnotations(pages.at(index), notes.at(index)) : QImage{};
}
QString Document::pageText(int index) const { return index >= 0 && index < texts.size() ? texts.at(index) : QString(); }

void Document::transformAnnotations(const QTransform &matrix, qreal metricScale) {
    for (Annotation &a : notes[page]) {
        a.transform(matrix);
        if (metricScale != 1) a.scaleMetrics(metricScale);
    }
}

void Document::rotate(int degrees) {
    if (pages.isEmpty()) return;
    QTransform t; t.rotate(degrees);
    const QImage &src = pages[page];
    // QImage::transformed moves the result to the origin; trueMatrix is that same mapping for the annotations.
    transformAnnotations(QImage::trueMatrix(t, src.width(), src.height()));
    pages[page] = src.transformed(t, Qt::SmoothTransformation);
}

bool Document::cropCurrentPage(const QRect &rect) {
    if (pages.isEmpty() || !rect.isValid() || !QRect(QPoint(0, 0), pages[page].size()).contains(rect)) return false;
    const QImage cropped = pages[page].copy(rect);
    if (cropped.isNull()) return false;
    pages[page] = cropped;
    transformAnnotations(QTransform::fromTranslate(-rect.x(), -rect.y()));
    return true;
}

bool Document::resizeCurrentPage(const QSize &size) {
    if (pages.isEmpty() || size.width() < 1 || size.height() < 1) return false;
    const QImage &src = pages[page];
    QImage scaled = src.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (scaled.isNull()) return false;
    scaled.setDotsPerMeterX(src.dotsPerMeterX());
    scaled.setDotsPerMeterY(src.dotsPerMeterY());
    const qreal sx = qreal(size.width()) / src.width(), sy = qreal(size.height()) / src.height();
    pages[page] = scaled;
    transformAnnotations(QTransform::fromScale(sx, sy), std::sqrt(sx * sy));
    return true;
}

double Document::resolution() const {
    return pages.isEmpty() ? 72.0 : pages.at(page).dotsPerMeterX() * 0.0254;
}

void Document::setResolution(double ppi) {
    if (pages.isEmpty() || ppi <= 0) return;
    const int dpm = qRound(ppi / 0.0254);
    pages[page].setDotsPerMeterX(dpm);
    pages[page].setDotsPerMeterY(dpm);
}

const QVector<Annotation> &Document::annotations(int index) const {
    static const QVector<Annotation> none;
    return index >= 0 && index < notes.size() ? notes.at(index) : none;
}

int Document::addAnnotation(const Annotation &annotation) {
    if (pages.isEmpty()) return -1;
    notes[page].append(annotation);
    return notes[page].size() - 1;
}

bool Document::replaceAnnotation(int index, const Annotation &annotation) {
    if (pages.isEmpty() || index < 0 || index >= notes[page].size()) return false;
    notes[page][index] = annotation;
    return true;
}

bool Document::removeAnnotation(int index) {
    if (pages.isEmpty() || index < 0 || index >= notes[page].size()) return false;
    notes[page].removeAt(index);
    return true;
}
