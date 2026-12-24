#include "gpumemory.h"

#include <QDir>
#include <QFile>

#include <cstring>
#include <drm/drm.h>
#include <drm/nouveau_drm.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

GpuMemory::~GpuMemory()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

static std::optional<quint64> parameter(int fd, quint64 which)
{
    drm_nouveau_getparam p{};
    p.param = which;
    if (::ioctl(fd, DRM_IOCTL_NOUVEAU_GETPARAM, &p) != 0)
        return {};
    return p.value;
}

void GpuMemory::open()
{
    m_tried = true;
    const QDir dri(QStringLiteral("/dev/dri"));
    for (const QString &node : dri.entryList({QStringLiteral("renderD*")}, QDir::System)) {
        const int fd = ::open(QFile::encodeName(dri.filePath(node)).constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;
        char name[32] = {};
        drm_version v{};
        v.name = name;
        v.name_len = sizeof name - 1;
        if (::ioctl(fd, DRM_IOCTL_VERSION, &v) == 0 && std::strcmp(name, "nouveau") == 0 && parameter(fd, NOUVEAU_GETPARAM_VRAM_USED)) {
            m_fd = fd;
            return;
        }
        ::close(fd);
    }
}

std::optional<GpuMemory::Reading> GpuMemory::read()
{
    if (!m_tried)
        open();
    if (m_fd < 0)
        return {};
    const auto used = parameter(m_fd, NOUVEAU_GETPARAM_VRAM_USED), total = parameter(m_fd, NOUVEAU_GETPARAM_FB_SIZE);
    if (!used || !total || !*total || *used > *total)
        return {};
    return Reading{*used, *total};
}
