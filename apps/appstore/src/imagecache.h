// Network images (Flathub icons/screenshots) for QML: every QNetworkAccessManager the engine creates shares a disk
// cache under ~/.cache/shelf/appstore/images, so screenshots load asynchronously once and come from disk afterwards.
#pragma once

#include <QQmlNetworkAccessManagerFactory>
#include <QString>

namespace appstore
{

class ImageCacheFactory : public QQmlNetworkAccessManagerFactory
{
public:
    explicit ImageCacheFactory(const QString &dir = QString());
    QNetworkAccessManager *create(QObject *parent) override;
    QString directory() const { return m_dir; }

private:
    QString m_dir;
};

} // namespace appstore
