#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>

// How full a disk is, without processes and without root.
namespace DiskSpace
{
struct Space {
    QString id;            // the file system: two btrfs subvolumes of one disk are one
    quint64 size = 0;
    quint64 available = 0; // what the user can still write
    bool valid = false;
};
enum class Level { Fine, Low, Critical };

// btrfs hands out space in chunks, for contents and for its own records. With every chunk handed out and the records full, nothing
// can be written, not even deleted at times, though statvfs still counts the room in the contents chunks.
struct Btrfs {
    quint64 unallocated = 0;     // not handed out yet, on all devices
    quint64 metadataTotal = 0;
    quint64 metadataUsed = 0;
    quint64 reserve = 0;         // kept back by btrfs for emergencies
};
quint64 btrfsAvailable(quint64 statvfsAvailable, const Btrfs &b);

Level level(const Space &s);

// Local disks only: asking a network folder whose server is gone hangs. `mountinfo` is /proc/self/mountinfo's text.
bool isLocal(const QByteArray &mountinfo, const QString &path);
Space measure(const QString &path);
}
