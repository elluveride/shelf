// The graphics card's memory and load, from the kernel driver itself or, for NVIDIA's own driver, from its library (NVML), which is
// opened only where that driver runs: nothing here links to it. What a driver doesn't tell isn't shown:
//   nouveau    memory (ioctl); no load
//   amdgpu     memory and load (sysfs)
//   nvidia     memory and load (libnvidia-ml.so.1)
//   i915, xe   the time each program kept the GPU busy (fdinfo): load. They use the computer's memory and have none of their own
#pragma once

#include <QHash>
#include <QString>
#include <QtTypes>

#include <optional>

class GpuMemory
{
public:
    struct Reading {
        quint64 used = 0, total = 0;   // total 0: no memory of its own, or not told
        std::optional<double> load;    // %
        QString driver;
        bool asleep = false;           // switched off to save power; asking would wake it
    };
    explicit GpuMemory(const QString &sys = QStringLiteral("/sys"), const QString &proc = QStringLiteral("/proc"),
                       const QByteArray &nvml = "libnvidia-ml.so.1");
    ~GpuMemory();
    GpuMemory(const GpuMemory &) = delete;
    GpuMemory &operator=(const GpuMemory &) = delete;
    // Of the card with the most memory. Empty: another driver, or it doesn't answer. `now` in ms, for the load of i915 and xe.
    // everyProcess: read their programs' numbers too, which is work (only while somebody looks)
    std::optional<Reading> read(qint64 now = 0, bool everyProcess = false);

private:
    enum class Kind { None, Nouveau, Amd, Nvidia, Intel };
    void open();
    bool openNouveau();
    bool openNvml();
    std::optional<Reading> readNvml() const;
    std::optional<double> intelLoad(qint64 now);

    QString m_sys, m_proc;
    QByteArray m_nvmlName;
    Kind m_kind = Kind::None;
    QString m_device;   // <sys>/class/drm/cardN/device
    QString m_driver;
    int m_fd = -1;
    void *m_nvml = nullptr, *m_nvmlDevice = nullptr;
    bool m_tried = false;
    QHash<QString, quint64> m_busy;   // client and engine -> its counter at the last reading
    qint64 m_busyAt = -1;
};
