#pragma once
#include <QImage>
#include <QString>

#include <memory>

// A camera of this computer whose pictures come from somewhere else: a PipeWire node (media.role Camera), no kernel module. Programs that ask
// PipeWire for cameras see it while it is open; those that only look at /dev/video* don't.
class CameraNode
{
public:
    CameraNode();
    ~CameraNode();
    bool open(const QString &name, const QSize &size);   // again with another size: a new node
    void close();
    void push(const QImage &picture);   // RGB32, of that size
    bool used() const;                  // some program takes pictures right now
private:
    struct Private;
    std::unique_ptr<Private> d;
};
