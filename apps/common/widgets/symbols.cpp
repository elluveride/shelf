#include "symbols.h"

#include <QFile>
#include <QPainter>
#include <QStandardPaths>
#include <QSvgRenderer>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace shelfui {

static QByteArray symbolSvg(const QString &name)
{
    const QByteArray env = qgetenv("SHELF_ASSETS");
    const QString pack = env.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/apple-assets"_s
        : QString::fromLocal8Bit(env);
    const QStringList candidates{pack + u"/symbols/"_s + name + u".svg"_s, u":/shelfkit/sf/"_s + name + u".svg"_s, u":/shelfkit/symbols/"_s + name + u".svg"_s};
    for (const QString &path : candidates) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
            return f.readAll();
    }
    return {};
}

bool hasSymbol(const QString &name) { return !symbolSvg(name).isEmpty(); }

QPixmap symbolPixmap(const QString &name, const QColor &color, int size, qreal dpr)
{
    QByteArray svg = symbolSvg(name);
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    if (svg.isEmpty())
        return pm;
    const QByteArray hex = QColor(color.red(), color.green(), color.blue()).name().toLatin1();
    const QByteArray quoted = QByteArray("\"") + hex + QByteArray("\"");
    svg.replace("currentColor", hex).replace("#000000", hex).replace("\"black\"", quoted);
    QSvgRenderer renderer(svg);
    QPainter p(&pm);
    p.setOpacity(color.alphaF());
    const QSizeF def = renderer.defaultSize();
    const qreal k = std::min(size / std::max(1.0, def.width()), size / std::max(1.0, def.height()));
    const QSizeF s = def * k;
    renderer.render(&p, QRectF(QPointF((size - s.width()) / 2, (size - s.height()) / 2), s));
    return pm;
}

} // namespace shelfui
