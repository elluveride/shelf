#include "providers.h"
#include "assetpaths.h"
#include "shelf_tokens.h"

#include <QCache>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QMutex>
#include <QPainter>
#include <algorithm>
#include <QLinearGradient>
#include <QPainterPath>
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


namespace {

// macOS icon grid (1024): the body is 824 x 824 at an inset of 100, corners ~0.225 of the body.
QRectF bodyRect(const QSize &s) { return QRectF(0, 0, s.width(), s.height()).adjusted(s.width() * 100.0 / 1024, s.height() * 100.0 / 1024,
                                                                                      -s.width() * 100.0 / 1024, -s.height() * 100.0 / 1024); }

QPainterPath squircle(const QRectF &r)
{
    QPainterPath path;
    path.addRoundedRect(r, r.width() * 0.225, r.height() * 0.225);
    return path;
}

// The plate macOS 26 puts under icons that aren't squircles (and under the generic app icon).
void paintPlate(QPainter &p, const QSize &s, bool dark)
{
    const QRectF r = bodyRect(s);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, dark ? QColor(74, 74, 78) : QColor(250, 250, 252));
    g.setColorAt(1, dark ? QColor(44, 44, 48) : QColor(222, 222, 228));
    p.setPen(QPen(dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 30), std::max(1.0, s.width() / 128.0)));
    p.setBrush(g);
    p.drawPath(squircle(r));
}

// Already a squircle (Shelf/Apple-style)? Measured relative to the art's opaque bounding box, so it works for art on
// the macOS grid and for edge-to-edge art: opaque just inside each edge's midpoint, transparent right at the corners
// (a square or a small-radius rounded rect is opaque there), opaque on the diagonal inside the corner arc (a circle
// isn't).
bool looksLikeSquircle(const QImage &img)
{
    if (img.isNull() || !img.hasAlphaChannel())
        return false;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32);
    int x0 = a.width(), y0 = a.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < a.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            if (qAlpha(line[x]) > 128) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    }
    if (x1 - x0 < 8 || y1 - y0 < 8)
        return false;
    const double w = x1 - x0, h = y1 - y0;
    auto alpha = [&](double fx, double fy) {
        return qAlpha(a.pixel(std::clamp(int(x0 + fx * w), 0, a.width() - 1), std::clamp(int(y0 + fy * h), 0, a.height() - 1)));
    };
    const bool square = std::abs(w - h) <= std::max(w, h) / 16;
    const bool edges = alpha(0.5, 0.03) > 200 && alpha(0.5, 0.97) > 200 && alpha(0.03, 0.5) > 200 && alpha(0.97, 0.5) > 200;
    const bool corners = alpha(0.04, 0.04) < 100 && alpha(0.96, 0.96) < 100 && alpha(0.96, 0.04) < 100 && alpha(0.04, 0.96) < 100;
    const bool diagonal = alpha(0.12, 0.12) > 200 && alpha(0.88, 0.88) > 200;
    return square && edges && corners && diagonal;
}

// Full-bleed square art (opaque corners, e.g. a photo or a flat square logo): macOS masks it to the squircle
// body, so it lines up with every other icon instead of standing out as a bigger square.
bool isFullBleedSquare(const QImage &img)
{
    if (img.isNull() || std::abs(img.width() - img.height()) > img.width() / 16)
        return false;
    if (!img.hasAlphaChannel())
        return true;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32);
    const int w = a.width() - 1, h = a.height() - 1;
    return qAlpha(a.pixel(0, 0)) > 230 && qAlpha(a.pixel(w, 0)) > 230 && qAlpha(a.pixel(0, h)) > 230
        && qAlpha(a.pixel(w, h)) > 230;
}

QImage masked(const QImage &src, const QSize &s)
{
    QImage out(s, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF r = bodyRect(s);
    p.setClipPath(squircle(r));
    p.drawImage(r, src);
    return out;
}

// Edge-to-edge squircle art (many Linux icons fill the whole canvas): shrink it onto the macOS grid's body so
// it isn't ~25 % bigger than its neighbours in the Dock, Apps and switcher.
QImage onGrid(const QImage &src, const QSize &s)
{
    const QImage a = src.convertToFormat(QImage::Format_ARGB32);
    const int w = a.width(), h = a.height();
    const bool bleeds = qAlpha(a.pixel(1, h / 2)) > 200 || qAlpha(a.pixel(w / 2, 1)) > 200
        || qAlpha(a.pixel(w - 2, h / 2)) > 200 || qAlpha(a.pixel(w / 2, h - 2)) > 200;
    if (!bleeds)
        return src;
    QImage out(s, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.drawImage(bodyRect(s), src);
    return out;
}

QImage jailed(const QImage &src, const QSize &s, bool dark)
{
    QImage out(s, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    paintPlate(p, s, dark);
    const QRectF r = bodyRect(s);
    const QSizeF in = QSizeF(src.size()).scaled(r.size() * 0.70, Qt::KeepAspectRatio);
    p.drawImage(QRectF(r.center() - QPointF(in.width() / 2, in.height() / 2), in), src);
    return out;
}

// Generic application icon: the plate with an "A" built from a pencil, a brush and a ruler (drawn, not Apple's art).
QImage genericAppIcon(const QSize &s, bool dark)
{
    QImage out(s, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    paintPlate(p, s, dark);
    const QRectF r = bodyRect(s);
    const double u = r.width() / 100.0;
    const QColor ink = dark ? QColor(150, 150, 158) : QColor(168, 168, 176);
    p.setBrush(Qt::NoBrush);
    auto bar = [&](QPointF a, QPointF b, double wid) {
        QPen pen(ink, wid * u, Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        p.drawLine(r.topLeft() + a * u, r.topLeft() + b * u);
    };
    bar({28, 80}, {50, 20}, 9);   // pencil
    bar({50, 20}, {72, 80}, 9);   // brush
    bar({22, 62}, {78, 62}, 7);   // ruler
    return out;
}

} // namespace

namespace {
// Opaque art reaching (nearly, >= 90 %) both edges of its image along its wider axis: cropped to the art, no icon-grid margin.
bool isEdgeToEdge(const QImage &img)
{
    if (img.isNull() || !img.hasAlphaChannel())
        return false;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32);
    int x0 = a.width(), x1 = -1, y0 = a.height(), y1 = -1;
    for (int y = 0; y < a.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            if (qAlpha(line[x]) > 32) {
                x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    }
    if (x1 < 0)
        return false;
    const double w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (std::max(w / a.width(), h / a.height()) < 0.9)   // icon-grid art is 0.80; the imported folder 0.94
        return false;
    // an app squircle drawn edge to edge is square; the folder art (1000 x 815) isn't, and looksLikeSquircle()
    // takes a folder's rounded body for a squircle
    return std::min(w, h) / std::max(w, h) < 0.9 || !looksLikeSquircle(img);
}

// The art scaled to `fraction` of the canvas along its wider side and centred on a transparent canvas of `out`.
QImage inset(const QImage &img, const QSize &out, double fraction)
{
    QImage canvas(out, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    const QSizeF s = QSizeF(img.size()).scaled(QSizeF(out) * fraction, Qt::KeepAspectRatio);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF((out.width() - s.width()) / 2, (out.height() - s.height()) / 2, s.width(), s.height()), img);
    return canvas;
}
} // namespace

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
    const QString key = name + u'@' + QString::number(out.width()) + (dark ? u"d" : u"") + (full ? u"f" : u"");
    {
        QMutexLocker lock(&mutex);
        if (const QImage *hit = cache.object(key)) {
            if (size)
                *size = hit->size();
            return *hit;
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
        // art cropped to its edges that isn't an app squircle (the folder and Downloads stack PNGs): macOS draws such
        // art inset on the icon canvas, so put it on the canvas at Tokens appIcon.fullBleedArt of its width
        // (?full=1: Finder's file grid, where folder art fills its cell like macOS Finder's)
        if (!img.isNull() && q.queryItemValue(QStringLiteral("full")) != u"1" && isEdgeToEdge(img))
            img = inset(img, out, shelf::tokens::appIcon_fullBleedArt);
    }
    if (img.isNull()) {   // not a Shelf/Apple PNG: the desktop file's theme icon, put on a plate like macOS 26 does
        QIcon icon = QFileInfo(name).isAbsolute() ? QIcon(name) : QIcon::fromTheme(name);
        if (!icon.isNull())
            img = icon.pixmap(out).toImage();
        if (!img.isNull() && isFullBleedSquare(img))
            img = masked(img, out);
        else if (!img.isNull() && !looksLikeSquircle(img))
            img = jailed(img, out, dark);
        else if (!img.isNull())
            img = onGrid(img, out);
    }
    if (img.isNull())       // no icon at all: the generic application icon
        img = genericAppIcon(out, dark);
    if (img.size() != out)
        img = img.scaled(out, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // the format Qt Quick shares: of anything else it keeps a converted copy for as long as the icon is shown
    img.convertTo(QImage::Format_ARGB32_Premultiplied);
    {
        QMutexLocker lock(&mutex);
        cache.insert(key, new QImage(img), std::max<qsizetype>(1, img.sizeInBytes() / 1024));
    }
    if (size)
        *size = img.size();
    return img;
}

void registerImageProviders(QQmlEngine *engine)
{
    // Theme icons are resolved on the QQuickPixmapReader thread. The first QIcon::fromTheme() creates the platform
    // theme's icon loader, parented to qApp with an event filter on it, which fails from that thread ("Cannot create
    // children for a parent that is in a different thread"). Create it here, on the GUI thread.
    (void)QIcon::fromTheme(QStringLiteral("application-x-executable")).pixmap(16);
    engine->addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
    engine->addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
}

} // namespace ShelfKit
