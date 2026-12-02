#include "providers.h"
#include "assetpaths.h"

#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QMutex>
#include <QPainter>
#include <QQmlEngine>
#include <QSvgRenderer>
#include <QUrlQuery>

namespace ShelfKit
{

static QString parseId(const QString &id, QUrlQuery *query)
{
    const qsizetype q = id.indexOf(u'?');
    if (q < 0)
        return id;
    *query = QUrlQuery(id.mid(q + 1));
    return id.left(q);
}

SymbolProvider::SymbolProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QByteArray SymbolProvider::symbolSvg(const QString &name)
{
    AssetPaths paths;
    const QString packFile = paths.packRoot() + QStringLiteral("/symbols/") + name + QStringLiteral(".svg");
    const QStringList candidates{packFile, QStringLiteral(":/shelfkit/symbols/") + name + QStringLiteral(".svg")};
    for (const QString &f : candidates) {
        QFile file(f);
        if (file.open(QIODevice::ReadOnly))
            return file.readAll();
    }
    return {};
}

QImage SymbolProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QUrlQuery q;
    const QString name = parseId(id, &q);
    QColor color(q.queryItemValue(QStringLiteral("c"), QUrl::FullyDecoded));
    if (!color.isValid())
        color = Qt::black;

    QByteArray svg = symbolSvg(name);
    if (svg.isEmpty())
        svg = symbolSvg(QStringLiteral("app.connected")); // visible "missing symbol" marker
    // Our stand-ins use currentColor; SF Symbols app exports use black fills.
    const QByteArray hex = color.name(QColor::HexRgb).toLatin1();
    const QByteArray quoted = QByteArray("\"") + hex + QByteArray("\"");
    svg.replace("currentColor", hex).replace("#000000", hex).replace("\"black\"", quoted);

    const QSize out = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(48, 48);
    QImage img(out, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QSvgRenderer r(svg);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setOpacity(color.alphaF());
        // keep aspect: SF Symbols are not all square
        QSizeF vb = r.viewBoxF().size();
        if (vb.isEmpty())
            vb = QSizeF(24, 24);
        const qreal s = std::min(out.width() / vb.width(), out.height() / vb.height());
        const QSizeF drawn = vb * s;
        r.render(&p, QRectF(QPointF((out.width() - drawn.width()) / 2, (out.height() - drawn.height()) / 2), drawn));
    }
    if (size)
        *size = out;
    return img;
}

AppIconProvider::AppIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage AppIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QSize out = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(128, 128);
    QUrlQuery q;
    const QString name = parseId(id, &q);
    // Decoded icons are cached per name+size: the Dock, switcher, Spotlight and Apps view ask for the same ones.
    static QMutex mutex;
    static QHash<QString, QImage> cache;
    const bool dark = q.queryItemValue(QStringLiteral("dark")) == u"1";
    const QString key = name + u'@' + QString::number(out.width()) + (dark ? u"d" : u"");
    {
        QMutexLocker lock(&mutex);
        if (auto it = cache.constFind(key); it != cache.constEnd()) {
            if (size)
                *size = it->size();
            return *it;
        }
    }
    AssetPaths paths;
    QImage img;
    QString file = dark ? paths.appIconFile(name + QStringLiteral("-dark"), out.width()) : QString();
    if (file.isEmpty())
        file = paths.appIconFile(name, out.width());
    if (!file.isEmpty()) {
        QImageReader reader(file);
        if (reader.size().isValid())
            reader.setScaledSize(reader.size().scaled(out, Qt::KeepAspectRatio));
        img = reader.read();
    }
    if (img.isNull()) {
        QIcon icon = QFileInfo(name).isAbsolute() ? QIcon(name) : QIcon::fromTheme(name);
        if (icon.isNull())
            icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
        img = icon.pixmap(out).toImage();
    }
    if (img.isNull()) { // last resort: neutral squircle so layout never collapses
        img = QImage(out, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(200, 200, 205));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(img.rect()).adjusted(out.width() * 0.1, out.height() * 0.1, -out.width() * 0.1, -out.height() * 0.1),
                          out.width() * 0.22, out.height() * 0.22);
    }
    if (img.size() != out)
        img = img.scaled(out, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    {
        QMutexLocker lock(&mutex);
        cache.insert(key, img);
    }
    if (size)
        *size = img.size();
    return img;
}

void registerImageProviders(QQmlEngine *engine)
{
    engine->addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
    engine->addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
}

} // namespace ShelfKit
