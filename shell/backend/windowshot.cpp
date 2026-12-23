#include "windowshot.h"

#include "screenshots.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QSocketNotifier>

#include <fcntl.h>
#include <memory>
#include <unistd.h>

void captureWindow(const QString &uuid, QObject *ctx, std::function<void(const QImage &, const QString &)> done)
{
    int fds[2];
    if (uuid.isEmpty() || pipe2(fds, O_CLOEXEC) != 0) {
        done({}, QStringLiteral("no window"));
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                                                      QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("CaptureWindow"));
    const QVariantMap opts{{QStringLiteral("include-decoration"), true}, {QStringLiteral("include-shadow"), false},
                           {QStringLiteral("native-resolution"), true}, {QStringLiteral("hide-caller-windows"), false}};
    msg.setArguments({uuid, opts, QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]))});
    ::close(fds[1]);

    // same streaming dance as Screenshots::call: data over the pipe, metadata in the reply, either may come first
    struct State { QByteArray data; QVariantMap meta; QString error; int done = 0; };
    auto st = std::make_shared<State>();
    auto finish = [st, done] {
        if (st->done == 3)
            done(st->error.isEmpty() ? Screenshots::imageFromRaw(st->data, st->meta) : QImage(), st->error);
    };
    const int rfd = fds[0];
    auto *notifier = new QSocketNotifier(rfd, QSocketNotifier::Read, ctx);
    QObject::connect(notifier, &QSocketNotifier::activated, ctx, [notifier, rfd, st, finish] {
        char chunk[1 << 16];
        const ssize_t n = ::read(rfd, chunk, sizeof chunk);
        if (n > 0) {
            st->data.append(chunk, n);
            return;
        }
        notifier->setEnabled(false);
        notifier->deleteLater();
        ::close(rfd);
        st->done |= 1;
        finish();
    });
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 5000), ctx);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, ctx, [watcher, st, finish] {
        QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError())
            st->error = reply.error().message().isEmpty() ? QStringLiteral("no answer") : reply.error().message();
        else
            st->meta = reply.value();
        st->done |= 2;
        finish();
    });
}
