#include "annotation.h"
#include "signature.h"
#include "theme.h"

#include <QFontMetricsF>
#include <QImage>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QTransform>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

QColor Annotation::defaultStroke() { return shelfui::qc(shelf::tokens::accent_presets_red_light); }
QColor Annotation::defaultHighlight() { return shelfui::qc(shelf::tokens::accent_presets_yellow_light); }

QRectF Annotation::rect() const { return kind == Sketch ? points.boundingRect() : QRectF(start, end).normalized(); }

QFont Annotation::font() const
{
    QFont f = shelfui::uiFont(fontSize, QFont::Normal);
    f.setFamilies({QString::fromLatin1(shelf::tokens::fontFamilyText), f.defaultFamily()});   // part of the document, not of the window
    f.setPixelSize(std::max(1, qRound(fontSize)));
    return f;
}

static QSizeF textSize(const Annotation &a)
{
    const QFontMetricsF fm(a.font());
    const QString s = a.text.isEmpty() ? u" "_s : a.text;
    return QSizeF(fm.horizontalAdvance(s) + fm.averageCharWidth() * 0.5, fm.height());
}

static qreal arrowHead(const Annotation &a) { return std::max(a.lineWidth * 3.5, 10.0); }

QRectF Annotation::bounds() const
{
    switch (kind) {
    case Text:
        return QRectF(start, textSize(*this));
    case Highlight:
    case Signature:
        return rect();
    case Sketch:
        return points.boundingRect().adjusted(-lineWidth, -lineWidth, lineWidth, lineWidth);
    case Arrow: {
        const qreal h = arrowHead(*this);
        return rect().adjusted(-h, -h, h, h);
    }
    default:
        return rect().adjusted(-lineWidth, -lineWidth, lineWidth, lineWidth);
    }
}

static qreal distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const qreal len2 = QPointF::dotProduct(ab, ab);
    const qreal t = len2 > 0 ? std::clamp(QPointF::dotProduct(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    return QLineF(p, a + ab * t).length();
}

bool Annotation::hitTest(const QPointF &p, qreal tolerance) const
{
    const qreal reach = tolerance + lineWidth / 2;
    switch (kind) {
    case Rectangle: {
        const QRectF r = rect();
        if (fill.alpha() > 0 && r.contains(p))
            return true;
        return r.adjusted(-reach, -reach, reach, reach).contains(p) && !r.adjusted(reach, reach, -reach, -reach).contains(p);
    }
    case Oval: {
        const QRectF r = rect();
        QPainterPath path;
        path.addEllipse(r);
        if (fill.alpha() > 0 && path.contains(p))
            return true;
        QPainterPathStroker stroker;
        stroker.setWidth(2 * reach);
        return stroker.createStroke(path).contains(p);
    }
    case Line:
    case Arrow:
        return distanceToSegment(p, start, end) <= reach;
    case Sketch:
        for (int i = 1; i < points.size(); ++i)
            if (distanceToSegment(p, points.at(i - 1), points.at(i)) <= reach)
                return true;
        return false;
    case Text:
    case Highlight:
    case Signature:
        return bounds().adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(p);
    }
    return false;
}

void Annotation::translate(const QPointF &delta)
{
    start += delta;
    end += delta;
    points.translate(delta);
    for (QPolygonF &s : strokes) s.translate(delta);
}

void Annotation::resizeTo(const QRectF &box)
{
    const QRectF from = kind == Text ? bounds() : rect();
    if (from.isEmpty() && kind != Line && kind != Arrow) return;
    const qreal sx = from.width() > 0 ? box.width() / from.width() : 1, sy = from.height() > 0 ? box.height() / from.height() : 1;
    if (kind == Text) {
        fontSize = std::max(1.0, fontSize * sy);
        start = box.topLeft();
        return;
    }
    transform(QTransform::fromTranslate(-from.x(), -from.y()) * QTransform::fromScale(sx, sy) * QTransform::fromTranslate(box.x(), box.y()));
    if (kind == Signature) lineWidth *= std::sqrt(sx * sy);
}

void Annotation::transform(const QTransform &matrix)
{
    start = matrix.map(start);
    end = matrix.map(end);
    points = matrix.map(points);
    for (QPolygonF &s : strokes) s = matrix.map(s);
}

void Annotation::scaleMetrics(qreal factor)
{
    lineWidth *= factor;
    fontSize *= factor;
}

void Annotation::paint(QPainter &p) const
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(stroke, lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    switch (kind) {
    case Rectangle:
        pen.setJoinStyle(Qt::MiterJoin);
        p.setPen(pen);
        p.setBrush(fill);
        p.drawRect(rect());
        break;
    case Oval:
        p.setPen(pen);
        p.setBrush(fill);
        p.drawEllipse(rect());
        break;
    case Line:
        p.setPen(pen);
        p.drawLine(start, end);
        break;
    case Arrow: {
        const QLineF shaft(start, end);
        const qreal head = std::min(arrowHead(*this), shaft.length());
        if (shaft.length() > 0) {
            const QPointF dir = (end - start) / shaft.length();
            const QPointF normal(-dir.y(), dir.x());
            const QPointF base = end - dir * head;
            p.setPen(pen);
            p.drawLine(start, end - dir * head * 0.5);
            p.setPen(Qt::NoPen);
            p.setBrush(stroke);
            p.drawPolygon(QPolygonF{end, base + normal * head * 0.55, base - normal * head * 0.55});
        }
        break;
    }
    case Text:
        p.setPen(stroke);
        p.setFont(font());
        p.drawText(QRectF(start, textSize(*this)), Qt::AlignLeft | Qt::AlignTop | Qt::TextSingleLine, text);
        break;
    case Highlight:
        // A highlighter darkens what's under it (multiply), so text and lines stay readable.
        p.setCompositionMode(QPainter::CompositionMode_Multiply);
        p.fillRect(rect(), fill.alpha() > 0 ? fill : defaultHighlight());
        break;
    case Sketch:
        p.setPen(pen);
        p.drawPolyline(points);
        break;
    case Signature:
        paintInk(p, strokes, stroke, lineWidth);
        break;
    }
    p.restore();
}

QImage flattenAnnotations(const QImage &page, const QVector<Annotation> &annotations)
{
    if (annotations.isEmpty() || page.isNull())
        return page;
    QImage canvas = page.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&canvas);
        for (const Annotation &a : annotations)
            a.paint(p);
    }
    QImage out = canvas.convertToFormat(page.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    out.setDotsPerMeterX(page.dotsPerMeterX());
    out.setDotsPerMeterY(page.dotsPerMeterY());
    return out;
}
