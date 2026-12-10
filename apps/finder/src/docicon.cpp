#include "docicon.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QUrlQuery>
#include <algorithm>

DocIconProvider::DocIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage DocIconProvider::render(const QString &ext, int px, const QColor &sheet, const QColor &fold,
                               const QColor &stroke, const QColor &text, const QString &fontFamily)
{
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    // geometry of DocIcon.qml: the sheet is 0.62 x 0.80 of the canvas, corner fold 30 % of its width
    const qreal s = px, w = s * 0.62, h = s * 0.80, x0 = (s - w) / 2, y0 = (s - h) / 2, f = w * 0.30, r = s * 0.035;
    QPen pen(stroke, std::max(1.0, s / 96));
    pen.setJoinStyle(Qt::RoundJoin);
    QPainterPath body;
    body.moveTo(x0 + r, y0);
    body.lineTo(x0 + w - f, y0);
    body.lineTo(x0 + w, y0 + f);
    body.lineTo(x0 + w, y0 + h - r);
    body.quadTo(x0 + w, y0 + h, x0 + w - r, y0 + h);
    body.lineTo(x0 + r, y0 + h);
    body.quadTo(x0, y0 + h, x0, y0 + h - r);
    body.lineTo(x0, y0 + r);
    body.quadTo(x0, y0, x0 + r, y0);
    body.closeSubpath();
    p.setPen(pen);
    p.setBrush(sheet);
    p.drawPath(body);
    QPainterPath corner;
    corner.moveTo(x0 + w - f, y0);
    corner.lineTo(x0 + w - f, y0 + f - r);
    corner.quadTo(x0 + w - f, y0 + f, x0 + w - f + r, y0 + f);
    corner.lineTo(x0 + w, y0 + f);
    corner.closeSubpath();
    p.setBrush(fold);
    p.drawPath(corner);
    if (!ext.isEmpty()) {
        QFont font(fontFamily);
        font.setPixelSize(std::max(6, int(s * 0.13)));
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.setPen(text);
        const qreal bottom = s - (y0 + h * 0.12);
        const QRectF box(x0, y0, w, bottom - y0);
        p.drawText(box, Qt::AlignHCenter | Qt::AlignBottom, ext);
    }
    return img;
}

QImage DocIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const qsizetype q = id.indexOf(u'?');
    const QString ext = QUrl::fromPercentEncoding(id.left(q < 0 ? id.size() : q).toUtf8()).toUpper().left(5);
    const QUrlQuery query(q < 0 ? QString() : id.mid(q + 1));
    auto color = [&](const char *key) {
        return QColor(query.queryItemValue(QString::fromLatin1(key), QUrl::FullyDecoded));
    };
    int px = std::max(requestedSize.width(), requestedSize.height());
    if (px <= 0)
        px = 128;
    px = std::clamp(px, 16, 1024);
    const bool label = query.queryItemValue(QStringLiteral("label")) != u"0";
    const QImage img = render(label ? ext : QString(), px, color("sheet"), color("fold"), color("stroke"),
                              color("text"), query.queryItemValue(QStringLiteral("font"), QUrl::FullyDecoded));
    if (size)
        *size = img.size();
    return img;
}
