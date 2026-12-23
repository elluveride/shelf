#include "screenshot.h"

#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QColor>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <fcntl.h>
#include <QSocketNotifier>
#include <cerrno>
#include <unistd.h>

#include "dialogs.h"
#include "portal.h"

Q_LOGGING_CATEGORY(lcShot, "shelf.portal.screenshot", QtInfoMsg)

using namespace Qt::StringLiterals;

ScreenshotPortal::ScreenshotPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
}

QImage ScreenshotPortal::imageFrom(const QVariantMap &metadata, const QByteArray &pixels)
{
    const int w = metadata.value(u"width"_s).toInt();
    const int h = metadata.value(u"height"_s).toInt();
    const int stride = metadata.value(u"stride"_s).toInt();
    const auto format = QImage::Format(metadata.value(u"format"_s).toInt());
    if (w <= 0 || h <= 0 || stride < w || pixels.size() < qsizetype(stride) * h)
        return {};
    QImage img(reinterpret_cast<const uchar *>(pixels.constData()), w, h, stride, format);
    QImage out = img.copy();   // own the bits
    const qreal scale = metadata.value(u"scale"_s, 1.0).toReal();
    if (scale > 0)
        out.setDevicePixelRatio(scale);
    return out;
}

QString ScreenshotPortal::targetPath(const QDateTime &when)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/portal-screenshots"_s;
    return dir + u"/Screenshot "_s + when.toString(u"yyyy-MM-dd 'at' hh.mm.ss"_s) + u".png"_s;
}

namespace
{
// One ScreenShot2 call: KWin writes the pixels to a pipe while the call is pending and replies with the metadata.
// Read the pipe on the GUI thread (QSocketNotifier) and finish once both the reply and EOF are in. (Qt keeps the
// sent message, and with it a copy of the pipe's write end, until the pending call goes away: drop the watcher as
// soon as the reply is in, or EOF never comes.)
class CaptureJob : public QObject
{
public:
    CaptureJob(const QDBusMessage &call, int readFd, QObject *parent)
        : QObject(parent)
        , m_call(call)
        , m_fd(readFd)
        , m_notifier(new QSocketNotifier(readFd, QSocketNotifier::Read, this))
    {
        fcntl(m_fd, F_SETFL, fcntl(m_fd, F_GETFL) | O_NONBLOCK);
        connect(m_notifier, &QSocketNotifier::activated, this, &CaptureJob::readMore);
    }
    ~CaptureJob() override { ::close(m_fd); }
    void replied(const QDBusMessage &reply)
    {
        m_reply = reply;
        m_haveReply = true;
        if (reply.type() == QDBusMessage::ErrorMessage) {   // no pixels will come
            m_eof = true;
            m_notifier->setEnabled(false);
        }
        maybeFinish();
    }

private:
    void readMore()
    {
        char buf[65536];
        for (;;) {
            const ssize_t n = ::read(m_fd, buf, sizeof buf);
            if (n > 0) {
                m_data.append(buf, n);
                continue;
            }
            if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
                m_eof = true;
                m_notifier->setEnabled(false);
            }
            break;
        }
        maybeFinish();
    }
    void maybeFinish()
    {
        if (!m_haveReply || !m_eof)
            return;
        if (m_reply.type() == QDBusMessage::ErrorMessage) {
            qCWarning(lcShot) << "KWin capture failed:" << m_reply.errorName() << m_reply.errorMessage();
            Portal::reply(m_call, m_reply.errorName().contains(u"Cancel"_s) ? 1 : 2, {});
        } else {
            const QVariantMap meta = qdbus_cast<QVariantMap>(m_reply.arguments().value(0));
            const QImage img = ScreenshotPortal::imageFrom(meta, m_data);
            const QString path = ScreenshotPortal::targetPath(QDateTime::currentDateTime());
            QDir().mkpath(QFileInfo(path).absolutePath());
            QSaveFile file(path);   // a full disk leaves no half picture
            if (img.isNull() || !file.open(QIODevice::WriteOnly) || !img.save(&file, "PNG") || !file.commit()) {
                qCWarning(lcShot) << "no image" << meta << m_data.size();
                Portal::reply(m_call, 2, {});
            } else {
                qCInfo(lcShot) << "saved" << path << img.size();
                Portal::reply(m_call, 0, {{u"uri"_s, QUrl::fromLocalFile(path).toString()}});
            }
        }
        deleteLater();
    }
    QDBusMessage m_call;
    QDBusMessage m_reply;
    int m_fd;
    QSocketNotifier *m_notifier;
    QByteArray m_data;
    bool m_haveReply = false;
    bool m_eof = false;
};
} // namespace

void ScreenshotPortal::capture(const QDBusMessage &call, bool window, bool pointer)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) {
        Portal::reply(call, 2, {});
        return;
    }
    const QVariantMap opts{{u"include-cursor"_s, pointer}, {u"native-resolution"_s, true}, {u"hide-caller-windows"_s, true},
                           {u"include-decoration"_s, true}, {u"include-shadow"_s, false}};
    QDBusMessage m = window
        ? QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/org/kde/KWin/ScreenShot2"_s, u"org.kde.KWin.ScreenShot2"_s, u"CaptureInteractive"_s)
        : QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/org/kde/KWin/ScreenShot2"_s, u"org.kde.KWin.ScreenShot2"_s, u"CaptureWorkspace"_s);
    if (window)
        m << 0u;   // kind 0: a window (KWin's picker)
    m << opts << QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]));
    ::close(fds[1]);
    auto *job = new CaptureJob(call, fds[0], this);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 60000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, job, [job, watcher] {
        const QDBusMessage reply = watcher->reply();
        delete watcher;   // releases the sent message's copy of the write end
        job->replied(reply);
    });
}

uint ScreenshotPortal::Screenshot(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                                  const QVariantMap &options, const QDBusMessage &message, QVariantMap &results)
{
    Q_UNUSED(results)
    message.setDelayedReply(true);
    const bool interactive = options.value(u"interactive"_s).toBool();
    qCInfo(lcShot) << "Screenshot" << app_id << "interactive" << interactive;
    if (!interactive) {
        capture(message, false, false);
        return 2;
    }
    // ask what to capture (a Shelf alert); the dialog's answer starts the capture, which then replies
    auto *req = new DialogRequest(QDBusMessage(), handle, nullptr, this);
    req->replies = false;
    connect(req, &DialogRequest::done, this, [this, message](uint response, const QVariantMap &, const QVariantMap &raw) {
        if (response != 0) {
            Portal::reply(message, response, {});
            return;
        }
        QHash<QString, QString> v;
        for (const QVariant &pair : raw.value(u"choices"_s).toList())
            v.insert(pair.toList().value(0).toString(), pair.toList().value(1).toString());
        capture(message, v.value(u"what"_s) == u"window"_s, v.value(u"pointer"_s) == u"true"_s);
    });
    const QString appName = app_id.isEmpty() ? u"this app"_s : Dialogs::appDisplayName(app_id);
    const QVariantList choices{
        QVariantMap{{u"id"_s, u"what"_s}, {u"label"_s, u"Capture"_s}, {u"checkbox"_s, false}, {u"value"_s, u"screen"_s},
                    {u"options"_s, QVariantList{QVariantMap{{u"id"_s, u"screen"_s}, {u"label"_s, u"Entire Screen"_s}},
                                                QVariantMap{{u"id"_s, u"window"_s}, {u"label"_s, u"Selected Window"_s}}}}},
        QVariantMap{{u"id"_s, u"pointer"_s}, {u"label"_s, u"Show Mouse Pointer"_s}, {u"checkbox"_s, true}, {u"value"_s, u"false"_s},
                    {u"options"_s, QVariantList{}}}};
    const QVariantMap props{{u"request"_s, QVariant::fromValue<QObject *>(req)},
                            {u"appId"_s, app_id},
                            {u"accessTitle"_s, u"Take a screenshot for %1"_s.arg(appName)},
                            {u"bodyText"_s, app_id.isEmpty() ? u"The app will receive the picture."_s : u"%1 will receive the picture."_s.arg(appName)},
                            {u"appIcon"_s, u"screenshot"_s},
                            {u"denyLabel"_s, u"Cancel"_s},
                            {u"grantLabel"_s, u"Capture"_s},
                            {u"choices"_s, choices}};
    req->window = m_host->showDialog(u"access"_s, props, parent_window, options.value(u"modal"_s, true).toBool());
    if (!req->window) {
        req->finish(2, {});
    }
    return 2;
}

uint ScreenshotPortal::PickColor(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                                 const QVariantMap &options, const QDBusMessage &message, QVariantMap &results)
{
    Q_UNUSED(handle)
    Q_UNUSED(parent_window)
    Q_UNUSED(options)
    Q_UNUSED(results)
    qCInfo(lcShot) << "PickColor" << app_id;
    message.setDelayedReply(true);
    const QDBusMessage m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ColorPicker"_s, u"org.kde.kwin.ColorPicker"_s, u"pick"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 120000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [message, watcher] {
        watcher->deleteLater();
        const QDBusMessage r = watcher->reply();
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) {
            Portal::reply(message, 1, {});
            return;
        }
        uint rgba = 0;
        const QVariant v = r.arguments().constFirst();
        if (v.canConvert<QDBusArgument>()) {   // KWin marshals QColor as (u)
            const QDBusArgument arg = v.value<QDBusArgument>();
            arg.beginStructure();
            arg >> rgba;
            arg.endStructure();
        } else {
            rgba = v.toUInt();
        }
        const QColor c = QColor::fromRgba(rgba);
        Portal::reply(message, 0, {{u"color"_s, QVariant::fromValue(PortalColor{c.redF(), c.greenF(), c.blueF()})}});
    });
    return 2;
}
