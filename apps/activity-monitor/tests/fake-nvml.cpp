// The five functions of libnvidia-ml.so.1 that Activity Monitor uses, for one card at 0000:01:00.0
#include <cstring>

extern "C" {
int nvmlInit_v2() { return 0; }
int nvmlShutdown() { return 0; }
int nvmlDeviceGetHandleByPciBusId_v2(const char *pci, void **device)
{
    static int card;
    *device = &card;
    return std::strcmp(pci, "0000:01:00.0") ? 6 : 0;
}
int nvmlDeviceGetMemoryInfo(void *device, unsigned long long *m)
{
    (void)device;
    m[0] = 12ull << 30;   // total, free, used
    m[1] = 9ull << 30;
    m[2] = 3ull << 30;
    return 0;
}
int nvmlDeviceGetUtilizationRates(void *device, unsigned int *u)
{
    (void)device;
    u[0] = 37;
    u[1] = 12;
    return 0;
}
}
