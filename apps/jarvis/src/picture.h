#pragma once
#include <QByteArray>
#include <QQuickImageProvider>
#include <QString>

// shelf-jarvis --picture FILE: the file as Jarvis may send it, on stdout. The daemon (agent/shelf_agent/pictures.py) runs it
// in a process of its own, so a picture that breaks its decoder breaks nothing else.
// A new image: upright, at most `longest` pixels on the long side, PNG or JPEG below 3.7 MB, nothing of the original's
// metadata (where and with what it was taken). Empty = not a picture that can be read.
QByteArray pictureForJarvis(const QString &path, int longest = 1568);
// image://attached/<path, percent-encoded>: the small picture on an attachment, whatever format Jarvis can send
class AttachedPictures : public QQuickImageProvider
{
public:
    AttachedPictures() : QQuickImageProvider(Image, ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override;
};
bool isPicture(const QString &path);   // by name, for the interface
