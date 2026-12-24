// The graphics card's memory, from the kernel driver itself. nouveau answers how much of it is in use; how busy the GPU is, and
// what each process uses, it doesn't tell (nothing in fdinfo or sysfs), so neither is shown.
#pragma once

#include <QtTypes>

#include <optional>

class GpuMemory
{
public:
    struct Reading { quint64 used, total; };
    GpuMemory() = default;
    ~GpuMemory();
    GpuMemory(const GpuMemory &) = delete;
    GpuMemory &operator=(const GpuMemory &) = delete;
    std::optional<Reading> read();   // empty: another driver, or it doesn't answer

private:
    void open();
    int m_fd = -1;
    bool m_tried = false;
};
