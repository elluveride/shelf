#pragma once
#include "shelfkit_export.h"
#include <QImage>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

namespace ShelfKit
{

// Pictures of files no KIO thumbnailer covers on a stock Shelf: a frame of a video (ffmpeg) and the first page of a PDF
// (poppler's pdftocairo). Results go through the desktop's shared cache (~/.cache/thumbnails), so Finder, the Dock's
// stacks, the desktop and Spotlight make each one once.
class SHELFKIT_EXPORT FileThumb
{
public:
    static bool canShow(const QString &mime);      // image/* is read directly by callers; this is video/* and PDF
    // Blocking (up to a few seconds): call it on a worker thread. A null image: no picture.
    static QImage image(const QString &path, const QString &mime, int size);
};

// image://filethumb/<percent-encoded path>?t=<mtime>
class FileThumbProvider : public QQuickAsyncImageProvider
{
public:
    FileThumbProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool;
};

} // namespace ShelfKit
