#pragma once
#include "annotation.h"

#include <QImage>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

// An open image or (rasterised) PDF: page images plus each page's editable Markup annotations.
class Document {
public:
    bool open(const QString &path, QString *error = nullptr);
    // Saves the current page with its annotations flattened in.
    bool saveImage(const QString &path, const QByteArray &format = {}) const;
    int pageCount() const { return pages.size(); }
    int currentPage() const { return page; }
    void setCurrentPage(int value);
    QImage renderedPage(int index) const;          // page pixels without annotations
    QImage flattenedPage(int index) const;         // page pixels with annotations painted in
    QString pageText(int index) const;             // PDF text layer (empty for images)
    void rotate(int degrees);
    bool cropCurrentPage(const QRect &rect);
    bool resizeCurrentPage(const QSize &size);     // resample pixels; annotations scale along
    double resolution() const;                     // pixels per inch of the current page
    void setResolution(double ppi);                // metadata only: the pixels stay as they are
    QString title() const { return name; }
    QString path() const { return file; }

    const QVector<Annotation> &annotations(int index) const;
    int addAnnotation(const Annotation &annotation);              // to the current page; returns its index
    bool replaceAnnotation(int index, const Annotation &annotation);
    bool removeAnnotation(int index);

private:
    void transformAnnotations(const QTransform &matrix, qreal metricScale = 1);
    QVector<QImage> pages;
    QVector<QVector<Annotation>> notes;
    QStringList texts;
    QString name, file;
    int page = 0;
};
