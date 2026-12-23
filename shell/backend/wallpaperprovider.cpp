#include "wallpaperprovider.h"

#include <QCoreApplication>
#include <QImageReader>
#include <QMutex>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include <cmath>
#include <memory>

namespace {
struct Picture {
    QString file;
    QSize cover, size;
    QMutex mutex;
    QImage image;   // null once dropped
    QImage get()
    {
        QMutexLocker lock(&mutex);
        if (image.isNull())
            image = WallpaperProvider::decode(file, cover);
        return image;
    }
};

class Factory : public QQuickTextureFactory
{
public:
    explicit Factory(std::shared_ptr<Picture> p) : m_p(std::move(p)) {}
    QSGTexture *createTexture(QQuickWindow *window) const override   // on that window's render thread
    {
        QSGTexture *t = window->createTextureFromImage(m_p->get());
        QMetaObject::invokeMethod(qApp, [p = m_p, w = QPointer<QQuickWindow>(window)] {
            QTimer::singleShot(WallpaperProvider::keepMs, qApp, [p, w] {
                QMutexLocker lock(&p->mutex);
                p->image = {};
                // QRhi's command buffer holds what it uploaded until the window's next frame, and an idle desktop has none
                if (w)
                    w->update();
            });
        });
        return t;
    }
    QSize textureSize() const override { return m_p->size; }
    int textureByteCount() const override { return m_p->size.width() * m_p->size.height() * 4; }
    QImage image() const override { return m_p->get(); }

private:
    std::shared_ptr<Picture> m_p;
};
}

QImage WallpaperProvider::decode(const QString &file, const QSize &cover)
{
    QImageReader reader(file);
    const QSize full = reader.size();
    if (!cover.isEmpty() && !full.isEmpty()) {
        const double k = std::max(double(cover.width()) / full.width(), double(cover.height()) / full.height());
        if (k < 1)
            reader.setScaledSize({int(std::ceil(full.width() * k)), int(std::ceil(full.height() * k))});
    }
    return reader.read();
}

QQuickTextureFactory *WallpaperProvider::requestTexture(const QString &id, QSize *size, const QSize &requested)
{
    auto p = std::make_shared<Picture>();
    p->file = QUrl(QUrl::fromPercentEncoding(id.toUtf8())).toLocalFile();
    p->cover = requested;
    p->size = p->get().size();
    if (size)
        *size = p->size;
    return p->size.isEmpty() ? nullptr : new Factory(std::move(p));
}
