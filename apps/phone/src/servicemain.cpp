// shelf-phone-link: the PC's end of the phone (docs/phone.md). Runs only while Phone is switched on (Identity::onFile), holds the only
// open port, and gives the phone to Shelf's apps on D-Bus. It opens no window and starts no program.
#include <QCoreApplication>
#include <QDBusConnection>
#include <QFile>
#include <QSocketNotifier>

#include <linux/filter.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/syscall.h>

#include <cstddef>

#include "service.h"

using namespace Qt::StringLiterals;

// No other program can ever be started from here: whoever gets in through the network stays in this process, with the unit's other limits
static bool neverExec()
{
    sock_filter code[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_execve, 1, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_execveat, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | 1),   // EPERM
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
    sock_fprog program{sizeof code / sizeof *code, code};
    return prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 && prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) == 0;
}

int main(int argc, char *argv[])
{
    // No core dump (a crash would write texts to the disk), and no other program of the user's looks into its memory
    if (!qEnvironmentVariableIsSet("SHELF_CRASH_TAG"))   // tests want to hear of crashes
        prctl(PR_SET_DUMPABLE, 0);
    // heard below, by a socket; blocked before there is a second thread
    sigset_t end;
    sigemptyset(&end);
    sigaddset(&end, SIGTERM);
    sigaddset(&end, SIGINT);
    sigprocmask(SIG_BLOCK, &end, nullptr);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"shelf-phone-link"_s);
    if (!QFile::exists(Identity::onFile())) {
        fprintf(stderr, "shelf-phone-link: Phone is switched off\n");
        return 0;
    }
    if (!neverExec()) {
        fprintf(stderr, "shelf-phone-link: this kernel has no seccomp\n");
        return 4;
    }
    auto bus = QDBusConnection::sessionBus();
    PhoneService service;
    // without the bus nobody can reach it or switch it off: an open port must not outlive the session
    bus.connect(QString(), u"/org/freedesktop/DBus/Local"_s, u"org.freedesktop.DBus.Local"_s, u"Disconnected"_s, &app, SLOT(quit()));
    if (!bus.isConnected() || !bus.registerObject(u"/Phone"_s, &service, QDBusConnection::ExportScriptableContents) || !bus.registerService(u"org.shelf.Phone1"_s)) {
        fprintf(stderr, "shelf-phone-link: no session bus, or it runs already\n");
        return 3;
    }
    if (!service.start()) {
        fprintf(stderr, "shelf-phone-link: its folder can't be read or written\n");
        return 4;
    }
    // at logout: what isn't whole goes, and the phone hears why
    QSocketNotifier ended(signalfd(-1, &end, SFD_CLOEXEC | SFD_NONBLOCK), QSocketNotifier::Read);
    QObject::connect(&ended, &QSocketNotifier::activated, &service, [&] { ended.setEnabled(false); service.Quit(); });
    return app.exec();
}
