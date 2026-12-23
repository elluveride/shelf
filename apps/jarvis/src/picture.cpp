#include "picture.h"

#include <QBuffer>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeDatabase>
#include <QPainter>

#include <algorithm>

static constexpr int kMost = 3'700'000;            // pictures.MAX_PICTURE

static QByteArray encoded(const QImage &image, const char *format, int quality)
{
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, format);
    if (quality > 0) writer.setQuality(quality);
    return writer.write(image) ? out : QByteArray();
}

QByteArray pictureForJarvis(const QString &path, int longest)
{
    QImageReader::setAllocationLimit(600);         // MB: a 150 megapixel photo; a bomb claiming more is refused unread
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const QSize size = reader.size();
    if (size.isValid() && std::max(size.width(), size.height()) > longest)   // JPEG decodes straight to about this size
        reader.setScaledSize(size.scaled(2 * longest, 2 * longest, Qt::KeepAspectRatio).boundedTo(size));
    QImage image = reader.read();
    if (image.isNull()) return {};
    if (std::max(image.width(), image.height()) > longest) image = image.scaled(longest, longest, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // painted into a fresh image: pixels only
    const bool clear = image.hasAlphaChannel();
    QImage plain(image.size(), clear ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (plain.isNull()) return {};
    plain.fill(clear ? Qt::transparent : Qt::white);
    {
        QPainter p(&plain);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(0, 0, image);
    }
    // screenshots and drawings stay sharp as PNG; photos would be several times larger than as JPEG
    QByteArray out = encoded(plain, "png", 0);
    if (out.isEmpty() || out.size() > 1'200'000) {
        QImage opaque(plain.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        { QPainter p(&opaque); p.drawImage(0, 0, plain); }
        for (int quality : {88, 70, 45}) {
            out = encoded(opaque, "jpg", quality);
            if (!out.isEmpty() && out.size() <= kMost) break;
        }
    }
    return out.size() <= kMost ? out : QByteArray();
}

bool isPicture(const QString &path)
{
    static const QMimeDatabase db;
    const QString mime = db.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    return mime.startsWith(u"image/") && !mime.contains(u"svg") && QImageReader::supportedMimeTypes().contains(mime.toLatin1());
}
