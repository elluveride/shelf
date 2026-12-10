#include "imagecache.h"

#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace appstore
{

namespace
{

// Store media URLs are content-addressed (Flathub puts a hash in the path), so a cached copy is always good: prefer
// it over the network whatever the server's cache headers say.
class PreferCacheManager : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override
    {
        QNetworkRequest r(request);
        if (op == GetOperation)
            r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        return QNetworkAccessManager::createRequest(op, r, data);
    }
};

} // namespace

ImageCacheFactory::ImageCacheFactory(const QString &dir)
    : m_dir(dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                                + u"/shelf/appstore/images"_s
                          : dir)
{
}

QNetworkAccessManager *ImageCacheFactory::create(QObject *parent)
{
    auto *nam = new PreferCacheManager(parent);
    auto *cache = new QNetworkDiskCache(nam);
    cache->setCacheDirectory(m_dir);
    cache->setMaximumCacheSize(qint64(512) * 1024 * 1024);
    nam->setCache(cache);
    nam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    return nam;
}

} // namespace appstore
