// The decoder's sandbox (decode/door.h): everything a broken decoder would want has to end the process
#include "../decode/door.h"

#include <cstdio>
#include <cstdlib>

#include <arpa/inet.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static void *page;

int main()
{
    page = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    struct { const char *name; void (*what)(); bool may; } const all[] = {
        {"open a file", [] { open("/etc/hostname", O_RDONLY); }, false},
        {"make a file", [] { open("/dev/shm/shelf-door", O_CREAT | O_RDWR, 0600); }, false},
        {"a socket", [] { socket(AF_INET, SOCK_STREAM, 0); }, false},
        {"a local socket", [] { socket(AF_UNIX, SOCK_STREAM, 0); }, false},
        {"another process", [] { fork(); }, false},
        {"another program", [] { execl("/bin/true", "true", nullptr); }, false},
        {"memory that runs", [] { mmap(nullptr, 4096, PROT_READ | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); }, false},
        {"memory made to run", [] { mprotect(page, 4096, PROT_READ | PROT_EXEC); }, false},
        {"a signal to others", [] { kill(getppid(), 0); }, false},
        {"another's memory", [] { syscall(__NR_ptrace, 16, getppid(), 0, 0); }, false},
        {"a duplicate", [] { dup(0); }, false},
#ifdef __x86_64__
        {"the x32 way", [] { syscall(0x40000000 + __NR_openat, AT_FDCWD, "/etc/hostname", O_RDONLY); }, false},
#endif
        {"memory", [] { free(malloc(5 << 20)); }, true},
        {"writing", [] { [[maybe_unused]] const auto n = write(1, "", 0); }, true},
    };
    int bad = 0;
    for (const auto &t : all) {
        const pid_t p = fork();
        if (p == 0) {
            prctl(PR_SET_DUMPABLE, 0);   // as the decoder: its end is nothing to record
            if (!closeTheDoor())
                _exit(9);
            t.what();
            _exit(0);
        }
        int status = 0;
        waitpid(p, &status, 0);
        const bool killed = WIFSIGNALED(status) && WTERMSIG(status) == SIGSYS, fine = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (t.may ? !fine : !killed) {
            printf("FAIL: %s (status %x)\n", t.name, status);
            bad = 1;
        }
    }
    puts(bad ? "FAIL" : "PASS");
    return bad;
}
