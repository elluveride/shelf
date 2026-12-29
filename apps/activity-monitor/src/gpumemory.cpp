#include "gpumemory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <dlfcn.h>
#include <drm/drm.h>
#include <drm/nouveau_drm.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

// The part of nvml.h that is used here (its interface is stable; the _v2 names are the current ones)
namespace nvml
{
struct Memory { unsigned long long total, free, used; };
struct Utilization { unsigned int gpu, memory; };
using Init = int (*)();
using HandleByPci = int (*)(const char *, void **);
using MemoryInfo = int (*)(void *, Memory *);
using UtilizationRates = int (*)(void *, Utilization *);
}

GpuMemory::GpuMemory(const QString &sys, const QString &proc, const QByteArray &nvml)
    : m_sys(sys), m_proc(proc), m_nvmlName(nvml)
{
}

GpuMemory::~GpuMemory()
{
    if (m_fd >= 0)
        ::close(m_fd);
    if (m_nvml) {
        if (const auto shutdown = nvml::Init(::dlsym(m_nvml, "nvmlShutdown")))
            shutdown();
        ::dlclose(m_nvml);
    }
}

static QByteArray text(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

static std::optional<quint64> number(const QString &path)
{
    bool ok = false;
    const quint64 v = text(path).toULongLong(&ok);
    return ok ? std::optional(v) : std::nullopt;
}

static std::optional<quint64> parameter(int fd, quint64 which)
{
    drm_nouveau_getparam p{};
    p.param = which;
    if (::ioctl(fd, DRM_IOCTL_NOUVEAU_GETPARAM, &p) != 0)
        return {};
    return p.value;
}

bool GpuMemory::openNouveau()
{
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
            return true;
        }
        ::close(fd);
    }
    return false;
}

bool GpuMemory::openNvml()
{
    m_nvml = ::dlopen(m_nvmlName.constData(), RTLD_NOW | RTLD_LOCAL);
    if (!m_nvml)
        return false;
    const auto init = nvml::Init(::dlsym(m_nvml, "nvmlInit_v2"));
    const auto handle = nvml::HandleByPci(::dlsym(m_nvml, "nvmlDeviceGetHandleByPciBusId_v2"));
    const QByteArray pci = QFileInfo(m_device).canonicalFilePath().section(u'/', -1).toLatin1();   // 0000:01:00.0
    return init && handle && init() == 0 && handle(pci.constData(), &m_nvmlDevice) == 0;
}

std::optional<GpuMemory::Reading> GpuMemory::readNvml() const
{
    Reading r;
    nvml::Memory m{};
    nvml::Utilization u{};
    const auto memory = nvml::MemoryInfo(::dlsym(m_nvml, "nvmlDeviceGetMemoryInfo"));
    const auto rates = nvml::UtilizationRates(::dlsym(m_nvml, "nvmlDeviceGetUtilizationRates"));
    if (memory && memory(m_nvmlDevice, &m) == 0 && m.used <= m.total) {
        r.used = m.used;
        r.total = m.total;
    }
    if (rates && rates(m_nvmlDevice, &u) == 0)
        r.load = std::min(u.gpu, 100u);
    return r.total || r.load ? std::optional(r) : std::nullopt;
}

static bool asleep(const QString &device) { return text(device + QStringLiteral("/power/runtime_status")) == "suspended"; }

void GpuMemory::open()
{
    m_tried = true;
    // The one with memory of its own before the one in the processor; of two AMD cards the larger
    struct Card { Kind kind; QString device, driver; quint64 rank; };
    QList<Card> cards;
    const QDir drm(m_sys + QStringLiteral("/class/drm"));
    for (const QString &c : drm.entryList({QStringLiteral("card*")}, QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        if (c.contains(u'-'))   // a connector
            continue;
        const QString device = drm.filePath(c) + QStringLiteral("/device");
        const QString driver = QFileInfo(QFileInfo(device + QStringLiteral("/driver")).symLinkTarget()).fileName();
        if (driver == u"amdgpu")
            cards << Card{Kind::Amd, device, driver, number(device + QStringLiteral("/mem_info_vram_total")).value_or(1)};
        else if (driver == u"nvidia")
            cards << Card{Kind::Nvidia, device, driver, quint64(3) << 30};
        else if (driver == u"nouveau")
            cards << Card{Kind::Nouveau, device, driver, quint64(3) << 30};
        else if (driver == u"i915" || driver == u"xe")
            cards << Card{Kind::Intel, device, driver, 0};
    }
    std::ranges::stable_sort(cards, std::greater(), &Card::rank);
    for (const Card &c : std::as_const(cards)) {
        m_device = c.device;
        m_driver = c.driver;
        m_kind = c.kind;
        if (c.kind == Kind::Nvidia && !asleep(c.device) && !openNvml())
            continue;
        if (c.kind == Kind::Nouveau && !asleep(c.device) && !openNouveau())
            continue;
        return;
    }
    m_kind = Kind::None;
}

// Every program's fdinfo has what it used of each engine: nanoseconds (i915: drm-engine-render), or cycles beside the engine's own
// count (xe: drm-cycles-rcs, drm-total-cycles-rcs). The busiest engine is the load. Only this user's programs can be read.
std::optional<double> GpuMemory::intelLoad(qint64 now)
{
    const QByteArray pci = QFileInfo(m_device).canonicalFilePath().section(u'/', -1).toLatin1();
    QHash<QString, quint64> busy;
    QSet<QByteArray> seen;
    QHash<QString, double> engines;
    const QDir proc(m_proc);
    for (const QString &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!pid.at(0).isDigit())
            continue;
        const QString dir = m_proc + u'/' + pid;
        for (const QString &fd : QDir(dir + QStringLiteral("/fd")).entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
            char to[64] = {};
            if (::readlink(QFile::encodeName(dir + QStringLiteral("/fd/") + fd).constData(), to, sizeof to - 1) < 0 || std::strncmp(to, "/dev/dri/", 9) != 0)
                continue;
            QHash<QByteArray, quint64> f;
            QByteArray client;
            bool mine = false;
            for (const QByteArray &line : text(dir + QStringLiteral("/fdinfo/") + fd).split('\n')) {
                const qsizetype colon = line.indexOf(':');
                const QByteArray key = line.left(colon), value = line.mid(colon + 1).trimmed();
                if (key == "drm-client-id")
                    client = value;
                else if (key == "drm-pdev")
                    mine = value == pci;
                else if (key.startsWith("drm-"))
                    f.insert(key, value.split(' ').first().toULongLong());
            }
            if (!mine || client.isEmpty() || seen.contains(client))   // one client can be open in several places
                continue;
            seen.insert(client);
            for (auto it = f.cbegin(); it != f.cend(); ++it) {
                const bool ns = it.key().startsWith("drm-engine-") && !it.key().startsWith("drm-engine-capacity-");
                const bool cycles = it.key().startsWith("drm-cycles-");
                if (!ns && !cycles)
                    continue;
                const QString engine = QString::fromLatin1(it.key().mid(11))   /* both prefixes are that long */;
                const QString key = QString::fromLatin1(client) + u' ' + engine;
                const quint64 total = cycles ? f.value("drm-total-cycles-" + engine.toLatin1()) : 0;
                busy.insert(key, it.value());
                if (cycles)
                    busy.insert(key + u'*', total);
                if (!m_busy.contains(key) || it.value() < m_busy.value(key))
                    continue;
                double whole = double(now - m_busyAt) * 1e6;
                if (cycles) {
                    whole = double(total) - double(m_busy.value(key + u'*'));
                }
                whole *= double(std::max<quint64>(1, f.value("drm-engine-capacity-" + engine.toLatin1(), 1)));
                if (whole > 0)
                    engines[engine] += 100 * double(it.value() - m_busy.value(key)) / whole;
            }
        }
    }
    const bool first = m_busyAt < 0;
    m_busy = busy;
    m_busyAt = now;
    if (first)
        return {};
    double load = 0;
    for (const double e : std::as_const(engines))
        load = std::max(load, e);
    return std::min(load, 100.0);
}

std::optional<GpuMemory::Reading> GpuMemory::read(qint64 now, bool everyProcess)
{
    if (!m_tried)
        open();
    if (m_kind == Kind::None)
        return {};
    Reading r;
    if (asleep(m_device)) {
        r.asleep = true;
        r.driver = m_driver;
        return r;
    }
    if (m_kind == Kind::Nouveau) {
        if (m_fd < 0 && !openNouveau())
            return {};
        const auto used = parameter(m_fd, NOUVEAU_GETPARAM_VRAM_USED), total = parameter(m_fd, NOUVEAU_GETPARAM_FB_SIZE);
        if (!used || !total || !*total || *used > *total)
            return {};
        r.used = *used;
        r.total = *total;
    } else if (m_kind == Kind::Amd) {
        const auto used = number(m_device + QStringLiteral("/mem_info_vram_used")), total = number(m_device + QStringLiteral("/mem_info_vram_total"));
        const auto load = number(m_device + QStringLiteral("/gpu_busy_percent"));
        if (used && total && *used <= *total) {
            r.used = *used;
            r.total = *total;
        }
        if (load)
            r.load = std::min(double(*load), 100.0);
        if (!r.total && !r.load)
            return {};
    } else if (m_kind == Kind::Nvidia) {
        if (!m_nvmlDevice && (m_nvml || !openNvml()))
            return {};
        const auto n = readNvml();
        if (!n)
            return {};
        r = *n;
    } else {
        if (everyProcess)
            r.load = intelLoad(now);
        else
            m_busyAt = -1;
    }
    r.driver = m_driver;
    return r;
}
