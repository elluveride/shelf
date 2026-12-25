/* A wall clock that can be set for one program, without touching the computer's: LD_PRELOAD=clockshim.so CLOCKSHIM=<file>.
 * The file holds one signed 64-bit number, milliseconds added to the real wall clock (tools/dev/clock-jump.py writes it). When it changes,
 * timerfds armed with TFD_TIMER_CANCEL_ON_SET become readable, as the kernel does it. The boot and monotonic clocks stay. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

enum { MAXFD = 4096 };
static _Atomic int64_t *shared;
static _Atomic char wall[MAXFD], cancel[MAXFD];

static int64_t offset(void) { return shared ? atomic_load(shared) : 0; }

static void shift(struct timespec *t, int64_t ms)
{
    int64_t ns = t->tv_nsec + (ms % 1000) * 1000000;
    t->tv_sec += ms / 1000;
    if (ns < 0) { ns += 1000000000; --t->tv_sec; }
    if (ns >= 1000000000) { ns -= 1000000000; ++t->tv_sec; }
    t->tv_nsec = ns;
}

static int settime(int fd, int flags, const struct itimerspec *v, struct itimerspec *old)
{
    return syscall(SYS_timerfd_settime, fd, flags, v, old);
}

static void *watch(void *unused)
{
    (void)unused;
    int64_t seen = offset();
    for (;;) {
        struct timespec nap = {0, 20000000};
        nanosleep(&nap, NULL);
        const int64_t now = offset();
        if (now == seen)
            continue;
        seen = now;
        for (int fd = 0; fd < MAXFD; ++fd)
            if (atomic_load(&cancel[fd])) {
                const struct itimerspec due = {{0, 0}, {0, 1}};
                settime(fd, 0, &due, NULL);
            }
    }
    return NULL;
}

__attribute__((constructor)) static void init(void)
{
    const char *file = getenv("CLOCKSHIM");
    const int fd = file ? open(file, O_RDWR | O_CREAT | O_CLOEXEC, 0600) : -1;
    if (fd < 0)
        return;
    if (lseek(fd, 0, SEEK_END) < (off_t)sizeof(int64_t) && ftruncate(fd, sizeof(int64_t)) != 0)
        return;
    void *p = mmap(NULL, sizeof(int64_t), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED)
        return;
    shared = p;
    pthread_t t;
    if (pthread_create(&t, NULL, watch, NULL) == 0)
        pthread_detach(t);
}

int clock_gettime(clockid_t id, struct timespec *t)
{
    static int (*real)(clockid_t, struct timespec *);
    if (!real)
        real = (int (*)(clockid_t, struct timespec *))dlsym(RTLD_NEXT, "clock_gettime");
    const int r = real(id, t);
    if (r == 0 && (id == CLOCK_REALTIME || id == CLOCK_REALTIME_COARSE))
        shift(t, offset());
    return r;
}

int gettimeofday(struct timeval *restrict tv, void *restrict tz)
{
    (void)tz;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    tv->tv_sec = t.tv_sec;
    tv->tv_usec = t.tv_nsec / 1000;
    return 0;
}

time_t time(time_t *out)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    if (out)
        *out = t.tv_sec;
    return t.tv_sec;
}

int timerfd_create(int clock, int flags)
{
    const int fd = syscall(SYS_timerfd_create, clock, flags);
    if (fd >= 0 && fd < MAXFD) {
        atomic_store(&wall[fd], clock == CLOCK_REALTIME);
        atomic_store(&cancel[fd], 0);
    }
    return fd;
}

int timerfd_settime(int fd, int flags, const struct itimerspec *v, struct itimerspec *old)
{
    if (fd < 0 || fd >= MAXFD || !atomic_load(&wall[fd]))
        return settime(fd, flags, v, old);
    struct itimerspec real = *v;
    const int armed = v->it_value.tv_sec || v->it_value.tv_nsec;
    if (armed && (flags & TFD_TIMER_ABSTIME)) {
        shift(&real.it_value, -offset());
        if (real.it_value.tv_sec < 0 || (!real.it_value.tv_sec && !real.it_value.tv_nsec))
            real.it_value = (struct timespec){0, 1};
    }
    atomic_store(&cancel[fd], armed && (flags & TFD_TIMER_CANCEL_ON_SET));
    return settime(fd, flags & ~TFD_TIMER_CANCEL_ON_SET, &real, old);
}

int close(int fd)
{
    if (fd >= 0 && fd < MAXFD) {
        atomic_store(&cancel[fd], 0);
        atomic_store(&wall[fd], 0);
    }
    return syscall(SYS_close, fd);
}
