#pragma once
#include <QColor>
#include <QFont>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QVector>

class QPainter;
class QTransform;
class QImage;

// One Markup object on a page (Preview's shapes, text, highlight, sketch). Geometry is in page-image pixels, so it
// stays editable at any zoom and is only burnt into the pixels on export (flattenAnnotations).
struct Annotation {
    enum Kind { Rectangle, Oval, Line, Arrow, Text, Highlight, Sketch, Signature };
    Kind kind = Rectangle;
    QPointF start, end;      // drag start/end; Text uses start as its top-left corner
    QPolygonF points;        // Sketch stroke
    QList<QPolygonF> strokes;   // Signature: its lines, on the page; start/end is the box around them
    QColor stroke = defaultStroke();
    QColor fill = QColor(Qt::transparent);   // Highlight: the highlighter colour (transparent = default yellow)
    qreal lineWidth = 3;
    QString text;
    qreal fontSize = 24;

    QRectF rect() const;     // normalised start/end box
    QRectF bounds() const;   // everything painted, stroke included
    bool hitTest(const QPointF &p, qreal tolerance) const;
    void translate(const QPointF &delta);
    void transform(const QTransform &matrix);
    void resizeTo(const QRectF &box);  // everything with it: from rect() (Text: bounds()) to this
    void scaleMetrics(qreal factor);   // line width and font size, for resampling
    void paint(QPainter &painter) const;
    QFont font() const;

    static QColor defaultStroke();
    static QColor defaultHighlight();
};

// The page with every annotation painted in, in the page's own format and resolution.
QImage flattenAnnotations(const QImage &page, const QVector<Annotation> &annotations);
