#include "picture.h"
#include "icons.h"

#include <webp/decode.h>
#include <webp/demux.h>

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeDatabase>
#include <QPainter>
#include <QUrl>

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

static constexpr qint64 MaxDecoded = 600 << 20;    // a 150 megapixel photo; a bomb claiming more is refused unread
static constexpr qint64 MaxFile = 100'000'000;     // a WebP with nothing but frames takes three times its size to look at

// Qt reads WebP only with qt6-imageformats, which Shelf doesn't need for anything else: libwebp itself, the first picture of an
// animation. Null = no WebP, or a broken one.
static QImage webp(const QString &path, int longest)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray head = f.peek(12);
    if (!head.startsWith("RIFF") || head.mid(8, 4) != "WEBP") return {};
    if (f.size() > MaxFile) return {};
    const QByteArray data = f.readAll();
    const WebPData whole{reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size())};
    WebPDemuxer *demux = WebPDemux(&whole);
    if (!demux) return {};
    QImage image;
    WebPIterator frame;
    if (WebPDemuxGetFrame(demux, 1, &frame)) {
        WebPDecoderConfig config;
        if (WebPInitDecoderConfig(&config) && WebPGetFeatures(frame.fragment.bytes, frame.fragment.size, &config.input) == VP8_STATUS_OK) {
            QSize size(config.input.width, config.input.height);
            if (qint64(size.width()) * size.height() * 4 > MaxDecoded) {   // a lossless one is decoded whole, whatever size it is for
                WebPDemuxReleaseIterator(&frame);
                WebPDemuxDelete(demux);
                return {};
            }
            if (std::max(size.width(), size.height()) > longest) {   // decoded straight to size
                size = size.scaled(longest, longest, Qt::KeepAspectRatio).expandedTo({1, 1});
                config.options.use_scaling = 1;
                config.options.scaled_width = size.width();
                config.options.scaled_height = size.height();
            }
            image = QImage(size, QImage::Format_RGBA8888);
            if (!image.isNull()) {
                config.output.colorspace = MODE_RGBA;
                config.output.is_external_memory = 1;
                config.output.u.RGBA = {image.bits(), int(image.bytesPerLine()), size_t(image.sizeInBytes())};
                if (WebPDecode(frame.fragment.bytes, frame.fragment.size, &config) != VP8_STATUS_OK) image = {};
                else if (!config.input.has_alpha) image = image.convertToFormat(QImage::Format_RGB32);
            }
        }
        WebPDemuxReleaseIterator(&frame);
    }
    WebPDemuxDelete(demux);
    return image;
}

static QImage readPicture(const QString &path, int longest)
{
    if (!ShelfKit::Icons::safePicture(path)) return {};   // a pipe, or an SVG that is drawn for ever; it can be called .png
    QImageReader::setAllocationLimit(MaxDecoded >> 20);
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const QSize size = reader.size();
    if (size.isValid() && std::max(size.width(), size.height()) > longest)   // JPEG decodes straight to about this size
        reader.setScaledSize(size.scaled(2 * longest, 2 * longest, Qt::KeepAspectRatio).boundedTo(size));
    QImage image = reader.read();
    if (image.isNull()) image = webp(path, longest);
    if (std::max(image.width(), image.height()) > longest) image = image.scaled(longest, longest, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

QImage AttachedPictures::requestImage(const QString &id, QSize *size, const QSize &wanted)
{
    const QImage image = readPicture(QUrl::fromPercentEncoding(id.toUtf8()), std::clamp(2 * std::max(wanted.width(), wanted.height()), 64, 1024));
    *size = image.size();
    return image;
}

QByteArray pictureForJarvis(const QString &path, int longest)
{
    const QImage image = readPicture(path, longest);
    if (image.isNull()) return {};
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
    return mime.startsWith(u"image/") && !mime.contains(u"svg") && (mime == u"image/webp" || QImageReader::supportedMimeTypes().contains(mime.toLatin1()));
}
