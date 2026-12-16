#include "windowthumbs.h"

#include "screenshots.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QSet>
#include <QSocketNotifier>
#include <QUrl>

#include <fcntl.h>
#include <unistd.h>

WindowThumbs::WindowThumbs(QObject *parent)
    : QObject(parent)
{
}

WindowThumbs *WindowThumbs::instance()
{
    static WindowThumbs *s = new WindowThumbs;
    return s;
}

WindowThumbs *WindowThumbs::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

void WindowThumbs::forget(const QString &uuid)
{
    if (m_images.remove(uuid)) {
        ++m_revision;
        Q_EMIT revisionChanged();
    }
}

void WindowThumbs::retain(const QStringList &uuids)
{
    bool changed = false;
    fprintf(stderr, "DBGTHUMB retain %s in %p\n", qPrintable(uuids.join(u',')), (void *)this);
    for (auto it = m_images.begin(); it != m_images.end();) {
        if (uuids.contains(it.key())) {
            ++it;
        } else {
            it = m_images.erase(it);
            changed = true;
        }
    }
    if (changed) {
        ++m_revision;
        Q_EMIT revisionChanged();
    }
}

void WindowThumbs::capture(const QString &uuid)
{
    fprintf(stderr, "DBGTHUMB capture %s\n", qPrintable(uuid));
    if (uuid.isEmpty() || m_pending.contains(uuid))
        return;
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0)
        return;
    m_pending.insert(uuid);
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                                                      QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("CaptureWindow"));
    const QVariantMap opts{{QStringLiteral("include-decoration"), true}, {QStringLiteral("include-shadow"), false},
                           {QStringLiteral("native-resolution"), true}, {QStringLiteral("hide-caller-windows"), false}};
    msg.setArguments({uuid, opts, QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]))});
    ::close(fds[1]);

    // same streaming dance as Screenshots::call: data over the pipe, metadata in the reply, either may come first
    struct State { QByteArray data; QVariantMap meta; int done = 0; bool failed = false; };
    auto *st = new State;
    auto finish = [this, st, uuid] {
        if (st->done != 3)
            return;
        m_pending.remove(uuid);
        QImage img = st->failed ? QImage() : Screenshots::imageFromRaw(st->data, st->meta);
        fprintf(stderr, "DBGTHUMB %s bytes=%lld null=%d meta=%s\n", qPrintable(uuid), (long long)st->data.size(), img.isNull(),
                qPrintable(QVariant(st->meta).toString()));
        delete st;
        if (img.isNull())
            return;
        if (img.width() > MaxSide || img.height() > MaxSide)
            img = img.scaled(MaxSide, MaxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_images.insert(uuid, img);
        fprintf(stderr, "DBGTHUMB stored %s in %p (%lld)\n", qPrintable(uuid), (void *)this, (long long)m_images.size());
        ++m_revision;
        Q_EMIT revisionChanged();
    };
    const int rfd = fds[0];
    auto *notifier = new QSocketNotifier(rfd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [notifier, rfd, st, finish] {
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
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, st, finish] {
        QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) {
            fprintf(stderr, "WindowThumbs: %s\n", qPrintable(reply.error().message()));
            st->failed = true;
        } else {
            st->meta = reply.value();
        }
        st->done |= 2;
        finish();
    });
}

QImage WindowThumbProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // KWin's uuids carry braces, which arrive percent-encoded; "?<revision>" only defeats QML's cache
    const QString uuid = QUrl::fromPercentEncoding(id.section(u'?', 0, 0).toUtf8());
    QImage img = WindowThumbs::instance()->image(uuid);
    fprintf(stderr, "DBGTHUMB lookup in %p\n", (void *)WindowThumbs::instance());
    fprintf(stderr, "DBGTHUMB request %s -> %s null=%d\n", qPrintable(id), qPrintable(uuid), img.isNull());
    if (img.isNull()) {
        img = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    } else if (requestedSize.isValid() && (img.width() > requestedSize.width() || img.height() > requestedSize.height())) {
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (size)
        *size = img.size();
    return img;
}
