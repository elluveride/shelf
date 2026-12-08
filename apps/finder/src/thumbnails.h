#pragma once
#include <atomic>
#include <QCache>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QQuickAsyncImageProvider>
#include <QUrl>

class KJob;
class ThumbResponse;

// image://thumb/<percent-encoded url>?s=<px>&m=<mime> : a KIO PreviewJob thumbnail (kio-extras thumbnailers,
// freedesktop thumbnail cache). Lazy by construction: QML only asks for visible delegates; requests are queued on
// the GUI thread and run as one PreviewJob per batch of up to kBatch files; cancelled (scrolled away) requests are
// dropped before their batch starts; finished images stay in an in-memory LRU cache. An empty image means "no
// preview" and QML falls back to the file icon.
class ThumbnailManager : public QObject
{
    Q_OBJECT
public:
    static ThumbnailManager *instance();
    void enqueue(ThumbResponse *r, const QUrl &url, const QString &mime, int size);
    // test/perf hooks
    int queued() const { return int(m_queue.size()); }
    int generated() const { return m_generated; }

private:
    explicit ThumbnailManager(QObject *parent = nullptr);
    void process();
    struct Request {
        QPointer<ThumbResponse> response;
        QUrl url;
        QString mime;
        int size;
    };
    QList<Request> m_queue;
    QList<Request> m_running;
    KJob *m_job = nullptr;
    QCache<QString, QImage> m_cache;
    int m_generated = 0;
    static constexpr int kBatch = 48;
};

class ThumbnailProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
};

class ThumbResponse : public QQuickImageResponse
{
    Q_OBJECT
public:
    QQuickTextureFactory *textureFactory() const override;
    QString errorString() const override { return m_image.isNull() ? QStringLiteral("no preview") : QString(); }
    void cancel() override { m_cancelled = true; }
    bool cancelled() const { return m_cancelled; }
    void finish(const QImage &img);   // GUI thread

private:
    QImage m_image;
    std::atomic_bool m_cancelled = false;
    std::atomic_bool m_done = false;
};
