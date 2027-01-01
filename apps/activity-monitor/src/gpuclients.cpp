#include "gpuclients.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
constexpr int kLookAgain = 5;      // rounds after which a program's open files are listed anew: that is the expensive part
constexpr qint64 kAskAgain = 30000;

QByteArray slurp(const QByteArray &path)
{
    const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    char buf[8192];
    const ssize_t n = ::read(fd, buf, sizeof buf);
    ::close(fd);
    return n > 0 ? QByteArray(buf, n) : QByteArray();
}
} // namespace

GpuClients::GpuClients(const QString &proc, const QString &dev, const QString &sys)
    : m_proc(proc), m_dev(dev), m_sys(sys)
{
}

bool GpuClients::supported()
{
    if (m_supported)
        return *m_supported;
    if (m_asked >= 0 && m_now - m_asked < kAskAgain)
        return false;
    m_asked = m_now;
    const QDir dri(m_dev + u"/dri"_s);
    for (const QString &node : dri.entryList({u"renderD*"_s}, QDir::System | QDir::Files)) {
        const QString device = m_sys + u"/class/drm/"_s + node + u"/device"_s;
        if (slurp(QFile::encodeName(device + u"/power/runtime_status"_s)).startsWith("suspended"))
            continue;   // opening it would wake the card
        const int fd = ::open(QFile::encodeName(dri.filePath(node)).constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;
        const bool tells = slurp("/proc/self/fdinfo/" + QByteArray::number(fd)).contains("drm-client-id:");
        ::close(fd);
        m_supported = m_supported.value_or(false) || tells;
        if (tells && QFileInfo(QFileInfo(device + u"/driver"_s).symLinkTarget()).fileName() == u"amdgpu")
            m_saysNothingWhenIdle = true;
    }
    return m_supported.value_or(false);
}

void GpuClients::start(qint64 now)
{
    m_now = now;
    for (Process &p : m_processes)
        p.seen = false;
}

void GpuClients::finish()
{
    m_processes.removeIf([](auto it) { return !it.value().seen; });
}

QList<QByteArray> GpuClients::cardFds(qint64 pid) const
{
    QList<QByteArray> out;
    const QByteArray folder = QFile::encodeName(m_proc) + '/' + QByteArray::number(pid) + "/fd";
    DIR *d = ::opendir(folder.constData());
    if (!d)
        return out;
    while (const dirent *e = ::readdir(d)) {
        char to[64] = {};
        if (e->d_name[0] != '.' && ::readlinkat(::dirfd(d), e->d_name, to, sizeof to - 1) > 0 && std::strncmp(to, "/dev/dri/", 9) == 0)
            out << QByteArray(e->d_name);
    }
    ::closedir(d);
    return out;
}

std::optional<GpuClients::Use> GpuClients::read(qint64 pid)
{
    Process &p = m_processes[pid];
    p.seen = true;
    if (p.rounds++ % kLookAgain == 0)
        p.fds = cardFds(pid);
    if (p.fds.isEmpty())
        return {};
    QHash<QByteArray, Client> clients;   // one client can be open in several places of a program
    const QByteArray folder = QFile::encodeName(m_proc) + '/' + QByteArray::number(pid) + "/fdinfo/";
    for (const QByteArray &fd : std::as_const(p.fds)) {
        QByteArray id;
        Client c;
        for (const QByteArray &line : slurp(folder + fd).split('\n')) {
            if (!line.startsWith("drm-"))
                continue;
            const auto colon = line.indexOf(':');
            const QByteArray key = line.left(colon), value = line.mid(colon + 1).trimmed();
            if (key == "drm-client-id" || key == "drm-pdev")
                id += value + ' ';
            else if (key.startsWith("drm-engine-capacity-"))
                continue;
            else if (key.startsWith("drm-engine-"))
                c.busy.insert(key.mid(11), value.split(' ').first().toULongLong());
            else if (key.startsWith("drm-cycles-"))
                c.busy.insert(key.mid(11), value.split(' ').first().toULongLong());
            else if (key.startsWith("drm-total-cycles-"))
                c.total.insert(key.mid(17), value.split(' ').first().toULongLong());
        }
        if (!id.isEmpty())
            clients.insert(id, c);
    }
    Use use;
    double seconds = 0;
    bool time = false, cycles = false;
    QHash<QByteArray, double> engines;
    for (auto it = clients.cbegin(); it != clients.cend(); ++it) {
        const auto before = p.clients.constFind(it.key());
        for (auto e = it->busy.cbegin(); e != it->busy.cend(); ++e) {
            const bool counted = it->total.contains(e.key());
            counted ? cycles = true : time = true;
            if (!counted)
                seconds += double(e.value()) / 1e9;
            if (before == p.clients.constEnd() || e.value() < before->busy.value(e.key()))
                continue;
            const double whole = counted ? double(it->total.value(e.key())) - double(before->total.value(e.key())) : double(m_now - p.at) * 1e6;
            if (whole > 0)
                engines[e.key()] += 100 * double(e.value() - before->busy.value(e.key())) / whole;
        }
    }
    const bool second = p.at >= 0;
    p.clients = clients;
    p.at = m_now;
    if (clients.isEmpty() || (!time && !cycles && !m_saysNothingWhenIdle))
        return use;   // it has the card open, and the driver doesn't say more
    if (!cycles)
        use.seconds = seconds;
    if (second) {
        use.percent = 0.0;
        for (const double e : std::as_const(engines))
            use.percent = std::max(*use.percent, std::min(e, 100.0));
    }
    return use;
}
