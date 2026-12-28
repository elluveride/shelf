// Dev only, preloaded into any Qt program (build.sh): says when its main thread doesn't answer for STALLWATCH_MS (500), what it
// is doing then (stack) and what the kernel has it waiting for. tools/dev/restart-stall.py uses it and makes the stacks readable.
//   LD_PRELOAD=stallwatch.so STALLWATCH_LOG=<file> shelf-shell
// One line per event, JSON: start | stall (after ms, again every STALLWATCH_MS as long as it lasts) | over (how long) | quit
#include <QCoreApplication>
#include <QTimer>

#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>

namespace
{
constexpr int kFrames = 64;
pthread_t g_main;
pid_t g_mainTid;
int g_log = -1, g_limit = 500;
QObject *g_receiver;   // never deleted: it answers for as long as the thread takes events
const char *g_phase = "before the event loop";
std::atomic<long> g_answered{0};
bool g_leaving = false;
void *g_stack[kFrames];
std::atomic<int> g_frames{-1};

long now()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1'000'000;
}

void onSignal(int)
{
    const int e = errno;
    g_frames.store(backtrace(g_stack, kFrames));
    errno = e;
}

std::string proc(const char *what)
{
    char path[64], text[256] = {};
    snprintf(path, sizeof path, "/proc/self/task/%d/%s", g_mainTid, what);
    const int f = open(path, O_RDONLY | O_CLOEXEC);
    if (f < 0)
        return "?";
    const ssize_t n = read(f, text, sizeof text - 1);
    close(f);
    std::string s(text, n > 0 ? n : 0);
    while (!s.empty() && s.back() == '\n')
        s.pop_back();
    return s;
}

void say(const std::string &line)
{
    const std::string l = line + "\n";
    if (write(g_log, l.data(), l.size()) < 0) {}
}

std::string frames(int n)
{
    std::string s = "[";
    for (int i = 0; i < n; ++i) {
        Dl_info info{};
        link_map *map = nullptr;
        char one[600];
        const char *name = dladdr1(g_stack[i], &info, reinterpret_cast<void **>(&map), RTLD_DL_LINKMAP) && info.dli_sname ? info.dli_sname : "";
        snprintf(one, sizeof one, "%s[\"%s\", \"%s\", \"0x%lx\"]", i ? ", " : "", info.dli_fname ? info.dli_fname : "?", name,
                 map ? ulong(g_stack[i]) - ulong(map->l_addr) : ulong(g_stack[i]));
        s += one;
    }
    return s + "]";
}

void *watch(void *)
{
    pthread_setname_np(pthread_self(), "stallwatch");
    long asked = now(), told = 0;
    bool waiting = false;
    for (;;) {
        usleep(std::min(20, std::max(1, g_limit / 10)) * 1000);
        const long t = now();
        if (waiting && g_answered.load() >= asked) {
            waiting = false;
            if (told)
                say("{\"event\": \"over\", \"ms\": " + std::to_string(g_answered.load() - asked) + ", \"at\": " + std::to_string(time(nullptr)) + "}");
            told = 0;
        }
        if (!waiting) {
            if (t - asked < std::min(100, g_limit / 2))
                continue;
            asked = t;
            waiting = true;
            QMetaObject::invokeMethod(g_receiver, [] { if (!g_leaving) g_phase = "running"; g_answered.store(now()); }, Qt::QueuedConnection);
            continue;
        }
        if (t - asked < g_limit * (told + 1))
            continue;
        ++told;
        const std::string state = proc("stat"), wchan = proc("wchan"), call = proc("syscall");
        const size_t p = state.rfind(')');
        g_frames.store(-1);
        pthread_kill(g_main, SIGRTMIN + 11);
        for (int i = 0; i < 200 && g_frames.load() < 0; ++i)   // a thread in the kernel's hands (state D) answers only afterwards
            usleep(1000);
        const int n = g_frames.load();
        say("{\"event\": \"stall\", \"ms\": " + std::to_string(t - asked) + ", \"at\": " + std::to_string(time(nullptr)) + ", \"phase\": \"" + g_phase + "\", \"state\": \""
            + (p == std::string::npos ? "?" : state.substr(p + 2, 1)) + "\", \"wchan\": \"" + wchan + "\", \"syscall\": \"" + call + "\", \"stack\": "
            + (n > 0 ? frames(n) : "[]") + "}");
        if (n < 0) {   // take the stack with it when the call returns: it still says who asked
            for (int i = 0; i < 60'000 && g_frames.load() < 0; ++i)
                usleep(1000);
            if (const int late = g_frames.load(); late > 0)
                say("{\"event\": \"late\", \"ms\": " + std::to_string(now() - asked) + ", \"stack\": " + frames(late) + "}");
        }
    }
    return nullptr;
}

void begin()
{
    const char *log = getenv("STALLWATCH_LOG");
    if (!log)
        return;
    if (const char *ms = getenv("STALLWATCH_MS"))
        g_limit = atoi(ms);
    g_log = open(log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    g_main = pthread_self();
    g_mainTid = pid_t(syscall(SYS_gettid));
    void *warm[2];
    backtrace(warm, 2);   // loads libgcc now, not inside the signal
    struct sigaction a {};
    a.sa_handler = onSignal;
    a.sa_flags = SA_RESTART;
    sigaction(SIGRTMIN + 11, &a, nullptr);
    unsetenv("LD_PRELOAD");   // the programs it starts are none of its business
    say("{\"event\": \"start\", \"pid\": " + std::to_string(getpid()) + ", \"at\": " + std::to_string(time(nullptr)) + "}");
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
        g_leaving = true;
        g_phase = "leaving";
        say("{\"event\": \"quit\", \"at\": " + std::to_string(time(nullptr)) + "}");
    });
    g_receiver = new QObject;
    pthread_t t;
    pthread_create(&t, nullptr, watch, nullptr);
    pthread_detach(t);
}
}
Q_COREAPP_STARTUP_FUNCTION(begin)
