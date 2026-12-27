#include "hungapp.h"
#include "icons.h"

#include <KDesktopFile>

#include <QSocketNotifier>
#include <QStandardPaths>

#include <cerrno>
#include <csignal>
#include <sys/syscall.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

HungApp::HungApp(qint64 pid, const QString &appId, QObject *parent)
    : QObject(parent), name(appId), icon(appId)
{
    const QString file = appId.contains(u'/') ? QString()
        : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, appId + u".desktop"_s);
    if (!file.isEmpty()) {
        const KDesktopFile d(file);
        if (!d.readName().isEmpty())
            name = d.readName();
        icon = ShelfKit::Icons::forApp(appId, d.readIcon());
    } else if (appId.contains(u'.')) {
        name = appId.section(u'.', -1);
    }
    if (!name.isEmpty())
        name[0] = name[0].toUpper();
    if (pid <= 1)
        return;
    m_fd = int(syscall(SYS_pidfd_open, pid_t(pid), 0));
    if (m_fd < 0) {
        m_gone = errno == ESRCH;
        return;
    }
    m_mine = syscall(SYS_pidfd_send_signal, m_fd, 0, nullptr, 0) == 0;   // EPERM: another user's process
    auto *ended = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(ended, &QSocketNotifier::activated, this, [this, ended] {
        ended->setEnabled(false);
        Q_EMIT done();
    });
}

HungApp::~HungApp()
{
    if (m_fd >= 0)
        close(m_fd);
}

void HungApp::forceQuit()
{
    m_quitChosen = true;
    if (m_fd >= 0)
        syscall(SYS_pidfd_send_signal, m_fd, SIGKILL, nullptr, 0);
    Q_EMIT done();
}
