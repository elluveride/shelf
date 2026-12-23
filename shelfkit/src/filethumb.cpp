#include "filethumb.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QMutex>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QImageWriter>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace ShelfKit
{
namespace
{
constexpr int kStored = 512;       // the freedesktop "x-large" size
constexpr int kTimeoutMs = 8000;

QByteArray run(const QString &program, const QStringList &args)
{
    QProcess p;
    p.setStandardErrorFile(QProcess::nullDevice());
    p.setStandardInputFile(QProcess::nullDevice());
    p.start(program, args);
    if (!p.waitForFinished(kTimeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    return p.exitCode() == 0 ? p.readAllStandardOutput() : QByteArray();
}

QImage make(const QString &path, const QString &mime)
{
    if (mime == u"application/pdf") {
        static const QString tool = QStandardPaths::findExecutable(u"pdftocairo"_s);
        return tool.isEmpty() ? QImage()
                              : QImage::fromData(run(tool, {u"-png"_s, u"-singlefile"_s, u"-scale-to"_s, QString::number(kStored), path, u"-"_s}));
    }
    static const QString ffmpeg = QStandardPaths::findExecutable(u"ffmpeg"_s);
    if (ffmpeg.isEmpty())
        return {};
    for (const char *at : {"3", "0"}) {     // past a black first frame; short clips from their start
        const QImage img = QImage::fromData(run(ffmpeg, {u"-v"_s, u"error"_s, u"-nostdin"_s, u"-ss"_s, QString::fromLatin1(at), u"-i"_s, u"file:"_s + path,
                                                         u"-an"_s, u"-sn"_s, u"-frames:v"_s, u"1"_s, u"-vf"_s,
                                                         u"scale=%1:%1:force_original_aspect_ratio=decrease"_s.arg(kStored),
                                                         u"-f"_s, u"image2pipe"_s, u"-c:v"_s, u"png"_s, u"-"_s}));
        if (!img.isNull())
            return img;
    }
    return {};
}
} // namespace

bool FileThumb::canShow(const QString &mime) { return mime.startsWith(u"video/") || mime == u"application/pdf"; }

QImage FileThumb::image(const QString &path, const QString &mime, int size)
{
    const QFileInfo fi(path);
    if (!canShow(mime) || !fi.isFile() || !fi.isReadable())
        return {};
    const QString uri = QString::fromLatin1(QUrl::fromLocalFile(fi.absoluteFilePath()).toEncoded());
    const QString mtime = QString::number(fi.lastModified().toSecsSinceEpoch());
    const QString root = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/thumbnails/"_s;
    const QString name = QString::fromLatin1(QCryptographicHash::hash(uri.toLatin1(), QCryptographicHash::Md5).toHex()) + u".png"_s;
    const auto fit = [size](const QImage &i) {
        return std::max(i.width(), i.height()) > size ? i.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation) : i;
    };
    for (const QString &dir : {u"x-large/"_s, u"xx-large/"_s}) {
        QImageReader r(root + dir + name);
        if (r.canRead() && r.text(u"Thumb::MTime"_s) == mtime)
            if (const QImage img = r.read(); !img.isNull())
                return fit(img);
    }
    static QMutex mutex;
    static QSet<QString> failed;            // don't start ffmpeg for a broken file on every scroll
    const QString key = name + mtime;
    {
        QMutexLocker lock(&mutex);
        if (failed.contains(key))
            return {};
    }
    QImage img = make(fi.absoluteFilePath(), mime);
    if (img.isNull()) {
        QMutexLocker lock(&mutex);
        failed.insert(key);
        return {};
    }
    img.setText(u"Thumb::URI"_s, uri);
    img.setText(u"Thumb::MTime"_s, mtime);
    img.setText(u"Software"_s, u"Shelf"_s);
    QDir().mkpath(root + u"x-large"_s);
    QSaveFile out(root + u"x-large/"_s + name);
    if (out.open(QIODevice::WriteOnly)) {
        out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        if (QImageWriter(&out, "png").write(img))
            out.commit();
    }
    return fit(img);
}

namespace
{
class Response : public QQuickImageResponse
{
public:
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_image.isNull() ? u"no preview"_s : QString(); }
    void done(const QImage &img)
    {
        m_image = img;
        Q_EMIT finished();
    }
private:
    QImage m_image;
};
} // namespace

FileThumbProvider::FileThumbProvider() { m_pool.setMaxThreadCount(2); }

QQuickImageResponse *FileThumbProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto *r = new Response;
    const QString path = QUrl::fromPercentEncoding(id.section(u'?', 0, 0).toUtf8());
    const int size = std::clamp(std::max(requestedSize.width(), requestedSize.height()), 32, kStored);
    QPointer<Response> guard(r);
    m_pool.start([guard, path, size] {
        const QImage img = FileThumb::image(path, QMimeDatabase().mimeTypeForFile(path).name(), size);
        // the engine deletes the response only after finished(), which has to come from its own thread
        if (Response *x = guard)
            QMetaObject::invokeMethod(x, [x, img] { x->done(img); }, Qt::QueuedConnection);
    });
    return r;
}

} // namespace ShelfKit
