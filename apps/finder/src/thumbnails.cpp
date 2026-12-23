#include "thumbnails.h"
#include "filethumb.h"

#include <KFileItem>
#include <KIO/PreviewJob>
#include <QCoreApplication>
#include <QMimeDatabase>
#include <QPixmap>
#include <QThread>
#include <QThreadPool>
#include <QUrlQuery>
#ifdef SHELF_HAVE_POPPLER
#include <poppler-qt6.h>
#endif

ThumbnailManager *ThumbnailManager::instance()
{
    static ThumbnailManager *m = [] {
        auto *mgr = new ThumbnailManager;
        mgr->moveToThread(QCoreApplication::instance()->thread());
        return mgr;
    }();
    return m;
}

ThumbnailManager::ThumbnailManager(QObject *parent)
    : QObject(parent)
{
    m_cache.setMaxCost(96 * 1024 * 1024);   // bytes of decoded thumbnails
}

static QString cacheKey(const QUrl &url, int size)
{
    return url.toString() + u'@' + QString::number(size);
}

void ThumbnailManager::enqueue(ThumbResponse *r, const QUrl &url, const QString &mime, int size)
{
    QPointer<ThumbResponse> p(r);
    // called on the image reader thread: hop to the GUI thread (KIO jobs and QPixmap live there)
    QMetaObject::invokeMethod(this, [this, p, url, mime, size] {
        if (!p)
            return;
        if (const QImage *hit = m_cache.object(cacheKey(url, size))) {
            p->finish(*hit);
            return;
        }
#ifdef SHELF_HAVE_POPPLER
        // No KIO thumbnailer for PDFs on a stock Shelf install (kdegraphics-thumbnailers isn't pulled in):
        // render page 1 with Poppler (a Shelf dependency through Preview) on a worker thread.
        // (the mime comes from the request: views can ask once with a new url and the previous item's mime
        // while bindings settle, so check the file itself)
        if (mime == u"application/pdf" && url.isLocalFile()
            && QMimeDatabase().mimeTypeForFile(url.toLocalFile()).inherits(QStringLiteral("application/pdf"))) {
            QThreadPool::globalInstance()->start([this, p, url, size] {
                QImage img;
                if (std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(url.toLocalFile()); doc && !doc->isLocked()) {
                    doc->setRenderHint(Poppler::Document::Antialiasing);
                    doc->setRenderHint(Poppler::Document::TextAntialiasing);
                    if (std::unique_ptr<Poppler::Page> page = doc->page(0)) {
                        const QSizeF pt = page->pageSizeF();
                        const double dpi = 72.0 * size / std::max(1.0, std::max(pt.width(), pt.height()));
                        img = page->renderToImage(dpi, dpi);
                    }
                }
                QMetaObject::invokeMethod(this, [this, p, url, size, img] {
                    if (!img.isNull())
                        m_cache.insert(cacheKey(url, size), new QImage(img), int(img.sizeInBytes()));
                    if (p)
                        p->finish(img);
                }, Qt::QueuedConnection);
            });
            return;
        }
#endif
        // no KIO thumbnailer for videos on a stock Shelf either (ffmpegthumbs isn't pulled in)
        if (mime.startsWith(u"video/") && url.isLocalFile()) {
            static QThreadPool pool;
            pool.setMaxThreadCount(2);   // each one is an ffmpeg process
            pool.start([this, p, url, mime, size] {
                const QImage img = ShelfKit::FileThumb::image(url.toLocalFile(), mime, size);
                QMetaObject::invokeMethod(this, [this, p, url, size, img] {
                    if (!img.isNull())
                        m_cache.insert(cacheKey(url, size), new QImage(img), int(img.sizeInBytes()));
                    if (p)
                        p->finish(img);
                }, Qt::QueuedConnection);
            });
            return;
        }
        m_queue.append({p, url, mime, size});
        process();
    }, Qt::QueuedConnection);
}

void ThumbnailManager::process()
{
    if (m_job)
        return;
    m_queue.removeIf([](const Request &r) {
        if (r.response && r.response->cancelled())
            r.response->finish({});   // the engine still needs finished() to clean up
        return !r.response || r.response->cancelled();
    });
    if (m_queue.isEmpty())
        return;
    // newest requests first: the delegates on screen right now were created last
    const int size = m_queue.last().size;
    KFileItemList items;
    m_running.clear();
    for (int i = int(m_queue.size()) - 1; i >= 0 && m_running.size() < kBatch; --i) {
        if (m_queue.at(i).size != size)
            continue;
        const Request r = m_queue.takeAt(i);
        bool dup = false;
        for (const Request &o : std::as_const(m_running))
            dup = dup || o.url == r.url;
        m_running.append(r);
        if (!dup)
            items.append(KFileItem(r.url, r.mime));
    }
    static const QStringList plugins = KIO::PreviewJob::defaultPlugins();
    auto *job = KIO::filePreview(items, QSize(size, size), &plugins);
    job->setScaleType(KIO::PreviewJob::ScaledAndCached);
    m_job = job;
    auto deliver = [this, size](const QUrl &url, const QImage &img) {
        if (!img.isNull()) {
            m_cache.insert(cacheKey(url, size), new QImage(img), int(img.sizeInBytes()));
            ++m_generated;
        }
        for (Request &r : m_running)
            if (r.url == url && r.response) {
                r.response->finish(img);
                r.response = nullptr;
            }
    };
    connect(job, &KIO::PreviewJob::gotPreview, this, [deliver](const KFileItem &item, const QPixmap &pix) {
        deliver(item.url(), pix.toImage());
    });
    connect(job, &KIO::PreviewJob::failed, this, [deliver](const KFileItem &item) { deliver(item.url(), {}); });
    connect(job, &KJob::result, this, [this] {
        for (Request &r : m_running)
            if (r.response)
                r.response->finish({});
        m_running.clear();
        m_job = nullptr;
        QMetaObject::invokeMethod(this, &ThumbnailManager::process, Qt::QueuedConnection);
    });
}

QQuickImageResponse *ThumbnailProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto *r = new ThumbResponse;
    const qsizetype q = id.indexOf(u'?');
    const QUrl url(QUrl::fromPercentEncoding(id.left(q < 0 ? id.size() : q).toUtf8()));
    const QUrlQuery query(q < 0 ? QString() : id.mid(q + 1));
    int size = query.queryItemValue(QStringLiteral("s")).toInt();
    if (requestedSize.isValid() && !requestedSize.isEmpty())
        size = std::max(requestedSize.width(), requestedSize.height());
    size = std::clamp(size, 16, 512);
    const QString mime = query.queryItemValue(QStringLiteral("m"), QUrl::FullyDecoded);
    ThumbnailManager::instance()->enqueue(r, url, mime, size);
    return r;
}

QQuickTextureFactory *ThumbResponse::textureFactory() const
{
    // No preview: a 1x1 transparent image rather than an error, so the doc icon underneath stays and the
    // journal doesn't get a "no preview" warning for every file without a thumbnailer.
    static const QImage none = [] { QImage i(1, 1, QImage::Format_ARGB32_Premultiplied); i.fill(Qt::transparent); return i; }();
    return QQuickTextureFactory::textureFactoryForImage(m_image.isNull() ? none : m_image);
}

void ThumbResponse::finish(const QImage &img)
{
    if (m_done.exchange(true))
        return;
    m_image = img;
    Q_EMIT finished();
}
