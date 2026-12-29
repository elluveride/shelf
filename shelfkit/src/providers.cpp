#include "providers.h"
#include "assetpaths.h"
#include "filethumb.h"
#include "icons.h"
#include "keyboardaccess.h"
#include "quicktyping.h"

#include <QCache>
#include <QFile>
#include <QMutex>
#include <QPainter>
#include <algorithm>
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
    const QString packFile = AssetPaths::packDir() + QStringLiteral("/symbols/") + name + QStringLiteral(".svg");
    const QStringList candidates{packFile, QStringLiteral(":/shelfkit/sf/") + name + QStringLiteral(".svg"),
                                 QStringLiteral(":/shelfkit/symbols/") + name + QStringLiteral(".svg")};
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
    // Our stand-ins use currentColor; SF Symbols app exports use black fills. Multicolour stand-ins (weather) mark
    // their extra layers accentColor / accent2Color: the palette colours a= / b= when given, else the main colour.
    const QByteArray hex = color.name(QColor::HexRgb).toLatin1();
    const QByteArray quoted = QByteArray("\"") + hex + QByteArray("\"");
    const QColor accent(q.queryItemValue(QStringLiteral("a"), QUrl::FullyDecoded));
    const QColor accent2(q.queryItemValue(QStringLiteral("b"), QUrl::FullyDecoded));
    const QByteArray accentHex = accent.isValid() ? accent.name(QColor::HexRgb).toLatin1() : hex;
    svg.replace("accent2Color", accent2.isValid() ? accent2.name(QColor::HexRgb).toLatin1() : accentHex)
        .replace("accentColor", accentHex);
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
    // 16 MB is every app at the Apps view's size; without a limit each size of each icon ever shown stayed for good.
    static QCache<QString, QImage> cache(16 * 1024);   // cost: KB
    const bool dark = q.queryItemValue(QStringLiteral("dark")) == u"1";
    const bool full = q.queryItemValue(QStringLiteral("full")) == u"1";
    const QString set = q.queryItemValue(QStringLiteral("set"), QUrl::FullyDecoded);   // an icon of that set: Customize Icons…
    const QString asked = q.queryItemValue(QStringLiteral("style"));
    const Icons::Style style = asked == u"default" ? Icons::Style::Default : asked == u"clear" ? Icons::Style::Clear
        : asked == u"tinted" ? Icons::Style::Tinted : Icons::style();
    const bool glass = style != Icons::Style::Default && q.queryItemValue(QStringLiteral("glass")) == u"1";
    const QString key = set + u'/' + name + u'@' + QString::number(out.width()) + (dark ? u"d" : u"") + (full ? u"f" : u"") + (glass ? u"g" : u"") + QString::number(int(style))
        + u'#' + QString::number(IconWatcher::instance()->revision());
    {
        QMutexLocker lock(&mutex);
        if (const QImage *hit = cache.object(key)) {
            if (size)
                *size = hit->size();
            return *hit;
        }
    }
    const QImage img = set.isEmpty() ? Icons::render(name, std::max(out.width(), out.height()), dark, full, style, glass)
                                     : Icons::renderFile(Icons::fileOf(set, name), std::max(out.width(), out.height()), dark);
    {
        QMutexLocker lock(&mutex);
        cache.insert(key, new QImage(img), std::max<qsizetype>(1, img.sizeInBytes() / 1024));
    }
    if (size)
        *size = img.size();
    return img;
}

DocIconProvider::DocIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage DocIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    int px = std::max(requestedSize.width(), requestedSize.height());
    px = std::clamp(px <= 0 ? 128 : px, 16, 1024);
    const QImage img = Icons::renderDoc(QUrl::fromPercentEncoding(id.section(u'?', 0, 0).toUtf8()), px);
    if (size)
        *size = img.size();
    return img;
}

void registerImageProviders(QQmlEngine *engine)
{
    KeyboardAccess::install();
    installQuickTyping();
    (void)IconWatcher::instance();   // on the GUI thread, before the image threads ask for its revision
    engine->addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
    engine->addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
    engine->addImageProvider(QStringLiteral("docicon"), new DocIconProvider);
    engine->addImageProvider(QStringLiteral("filethumb"), new FileThumbProvider);
}

} // namespace ShelfKit
