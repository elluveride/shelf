#pragma once
#include <QQuickImageProvider>

// image://wallpaper/<percent-encoded file URL>. The picture is decoded to cover the display, like an Image does it, but
// main memory only holds it until it has been on the GPU for a while: Qt would keep the decoded copy as long as the
// wallpaper is shown (32 MB for a 4K display). A display plugged in later, or a lost scene graph, decodes it again.
class WallpaperProvider : public QQuickImageProvider
{
public:
    static constexpr int keepMs = 10'000;   // long enough for every display to upload it after a change
    WallpaperProvider() : QQuickImageProvider(QQuickImageProvider::Texture) {}
    QQuickTextureFactory *requestTexture(const QString &id, QSize *size, const QSize &requested) override;
    static QImage decode(const QString &file, const QSize &cover);
};
