#include "diskspace.h"

#include <QDir>
#include <QFile>

#include <cerrno>
#include <fcntl.h>
#include <linux/btrfs.h>
#include <linux/magic.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace
{
constexpr quint64 GB = 1000ull * 1000 * 1000, MiB = 1024ull * 1024;

std::optional<quint64> number(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    bool ok = false;
    const quint64 v = f.readAll().trimmed().toULongLong(&ok);
    return ok ? std::optional(v) : std::nullopt;
}

struct BtrfsFs { QString uuid; std::optional<DiskSpace::Btrfs> room; };

std::optional<BtrfsFs> btrfs(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return std::nullopt;
    btrfs_ioctl_fs_info_args info = {};
    if (::ioctl(fd, BTRFS_IOC_FS_INFO, &info) != 0) {
        ::close(fd);
        return std::nullopt;
    }
    const QByteArray hex = QByteArray(reinterpret_cast<const char *>(info.fsid), sizeof info.fsid).toHex();
    BtrfsFs out;
    out.uuid = QString::fromLatin1(hex.left(8) + '-' + hex.mid(8, 4) + '-' + hex.mid(12, 4) + '-' + hex.mid(16, 4) + '-' + hex.mid(20));
    quint64 total = 0;
    quint32 found = 0;
    for (quint64 id = 1; id <= info.max_id && id < 1024 && found < info.num_devices; ++id) {
        btrfs_ioctl_dev_info_args dev = {};
        dev.devid = id;
        if (::ioctl(fd, BTRFS_IOC_DEV_INFO, &dev) == 0) {
            total += dev.total_bytes;
            ++found;
        }
    }
    ::close(fd);
    const QString dir = u"/sys/fs/btrfs/"_s + out.uuid + u"/allocation/"_s;
    quint64 given = 0;
    bool read = found == info.num_devices;
    // "mixed" (small disks): contents and records share their chunks, statvfs is right there
    for (const auto *kind : {"data", "metadata", "system"}) {
        const auto v = number(dir + QLatin1StringView(kind) + u"/disk_total"_s);
        read = read && v;
        given += v.value_or(0);
    }
    const auto meta = number(dir + u"metadata/total_bytes"_s), used = number(dir + u"metadata/bytes_used"_s), reserve = number(dir + u"global_rsv_size"_s);
    if (read && meta && used && reserve)
        out.room = DiskSpace::Btrfs{total > given ? total - given : 0, *meta, *used, *reserve};
    return out;
}
}

quint64 DiskSpace::btrfsAvailable(quint64 available, const Btrfs &b)
{
    const quint64 taken = b.metadataUsed + b.reserve;
    const quint64 records = b.metadataTotal > taken ? b.metadataTotal - taken : 0;
    // A new chunk for the records is 256 MiB, twice that as DUP. While one still fits, they aren't the limit.
    if (b.unallocated >= 1024 * MiB || records >= 512 * MiB)
        return available;
    // Files need a few hundredths of their size in records: checksums, names, extents
    return std::min(available, records * 16 + b.unallocated);
}

DiskSpace::Level DiskSpace::level(const Space &s)
{
    if (!s.valid || s.size == 0)
        return Level::Fine;
    // Apple names no figure. 20 GB was its daemon's old default; a small disk gets a share instead.
    if (s.available < std::min(2 * GB, s.size / 50))
        return Level::Critical;
    return s.available < std::min(20 * GB, s.size / 10) ? Level::Low : Level::Fine;
}

bool DiskSpace::isLocal(const QByteArray &mountinfo, const QString &path)
{
    QByteArray best, type;
    const QByteArray want = QFile::encodeName(QDir::cleanPath(path));
    for (const QByteArray &line : mountinfo.split('\n')) {
        const qsizetype sep = line.indexOf(" - ");
        const QByteArrayList f = line.left(sep).split(' ');
        if (sep < 0 || f.size() < 5)
            continue;
        QByteArray at = f.at(4);
        at.replace("\\040", " ").replace("\\011", "\t").replace("\\134", "\\");
        const bool inside = at == "/" || want == at || want.startsWith(QByteArray(at + '/'));
        if (inside && at.size() >= best.size()) {   // the last one mounted on a place is the one seen
            best = at;
            type = line.mid(sep + 3).split(' ').value(0);
        }
    }
    static const QByteArrayList local{"btrfs", "ext2", "ext3", "ext4", "xfs", "f2fs", "bcachefs", "zfs", "jfs", "reiserfs", "nilfs2", "vfat", "exfat", "ntfs3"};
    return local.contains(type);
}

DiskSpace::Space DiskSpace::measure(const QString &path)
{
    Space s;
    const QByteArray p = QFile::encodeName(path);
    struct statvfs v = {};
    struct statfs t = {};
    struct stat st = {};
    if (::statvfs(p.constData(), &v) != 0 || ::statfs(p.constData(), &t) != 0 || ::stat(p.constData(), &st) != 0 || (v.f_flag & ST_RDONLY))
        return s;
    s.valid = true;
    s.size = quint64(v.f_blocks) * v.f_frsize;
    s.available = quint64(v.f_bavail) * v.f_frsize;
    s.id = QString::number(st.st_dev);
    if (quint64(t.f_type) == BTRFS_SUPER_MAGIC)
        if (const auto b = btrfs(path)) {
            s.id = b->uuid;
            if (b->room)
                s.available = btrfsAvailable(s.available, *b->room);
        }
    return s;
}
