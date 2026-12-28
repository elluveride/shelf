#include "screenshots.h"
#include "safesave.h"

#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QSocketNotifier>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>

#include <fcntl.h>
#include <unistd.h>

Screenshots::Screenshots(QObject *parent)
    : QObject(parent)
{
}

Screenshots *Screenshots::create(QQmlEngine *, QJSEngine *)
{
    static Screenshots *instance = new Screenshots(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QString Screenshots::fileNameFor(const QDateTime &t)
{
    // macOS: "Screenshot 2026-11-30 at 5.48.03 PM.png" (en_US; dots in the time because ':' is awkward in Finder)
    const QLocale en(QLocale::English, QLocale::UnitedStates);
    return QStringLiteral("Screenshot %1 at %2.png").arg(t.date().toString(QStringLiteral("yyyy-MM-dd")),
                                                         en.toString(t.time(), QStringLiteral("h.mm.ss AP")));
}

QString Screenshots::uniquePath(const QString &dir, const QString &fileName)
{
    QString path = QDir(dir).filePath(fileName);
    if (!QFileInfo::exists(path))
        return path;
    const QString base = QFileInfo(fileName).completeBaseName(), ext = QFileInfo(fileName).suffix();
    for (int i = 2;; ++i) {  // macOS appends " (2)", " (3)"…
        path = QDir(dir).filePath(QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(ext));
        if (!QFileInfo::exists(path))
            return path;
    }
}

QImage Screenshots::imageFromRaw(const QByteArray &data, const QVariantMap &meta)
{
    const int w = meta.value(QStringLiteral("width")).toInt(), h = meta.value(QStringLiteral("height")).toInt();
    const int stride = meta.value(QStringLiteral("stride")).toInt();
    const auto format = QImage::Format(meta.value(QStringLiteral("format"), int(QImage::Format_ARGB32)).toInt());
    if (w <= 0 || h <= 0 || stride < w * 4 || data.size() < qsizetype(stride) * h)
        return {};
    QImage img(reinterpret_cast<const uchar *>(data.constData()), w, h, stride, format);
    QImage out = img.copy();  // detach from the buffer
    const qreal scale = meta.value(QStringLiteral("scale"), 1.0).toReal();
    if (scale > 0)
        out.setDevicePixelRatio(scale);
    return out;
}

void Screenshots::call(const QString &method, const QList<QVariant> &leadingArgs, const QVariantMap &options,
                       std::function<void(const QImage &)> then)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) {
        Q_EMIT failed(QStringLiteral("pipe failed"));
        if (then)
            then({});
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                                                      QStringLiteral("org.kde.KWin.ScreenShot2"), method);
    QList<QVariant> args = leadingArgs;
    // KWin hides the caller's own windows by default (hide-caller-windows). shelf-shell owns the wallpaper, menu
    // bar and Dock, so that would capture an empty screen; we hide our transient UI ourselves (aboutToCapture).
    QVariantMap opts = options;
    opts.insert(QStringLiteral("hide-caller-windows"), m_hideCaller);
    args << opts << QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]));
    msg.setArguments(args);
    ::close(fds[1]);  // the D-Bus message holds its own dup

    // Read the pipe as KWin writes it; the reply (metadata) may arrive before or after the data ends.
    auto *buffer = new QByteArray;
    auto *meta = new QVariantMap;
    auto *done = new int(0);   // bit 1 = data finished, bit 2 = reply arrived
    auto finish = [this, buffer, meta, done, then] {
        if (*done != 3)
            return;
        const bool replyFailed = meta->contains(QStringLiteral("shelf-error"));   // already reported
        const QImage img = replyFailed ? QImage() : imageFromRaw(*buffer, *meta);

        delete buffer;
        delete meta;
        delete done;
        if (!replyFailed && img.isNull())
            Q_EMIT failed(QStringLiteral("KWin returned no image"));
        if (then)
            then(img);
        else if (!img.isNull())
            save(img);
    };
    const int rfd = fds[0];
    auto *notifier = new QSocketNotifier(rfd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [notifier, rfd, buffer, done, finish] {
        char chunk[1 << 16];
        const ssize_t n = ::read(rfd, chunk, sizeof chunk);
        if (n > 0) {
            buffer->append(chunk, n);
            return;
        }
        notifier->setEnabled(false);
        notifier->deleteLater();
        ::close(rfd);
        *done |= 1;
        finish();
    });
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 10000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, meta, done, finish] {
        QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) {
            // KWin restricts ScreenShot2 to clients whose desktop file lists it in X-KDE-DBUS-Restricted-Interfaces.
            Q_EMIT failed(reply.error().message());
            *meta = {{QStringLiteral("shelf-error"), true}};
        } else {
            *meta = reply.value();
        }
        *done |= 2;
        finish();
    });
}

void Screenshots::save(const QImage &img)
{
    const QString path = write(img, fileNameFor(QDateTime::currentDateTime()));
    if (path.isEmpty())
        return;
    m_last = QUrl::fromLocalFile(path);
    Q_EMIT captured(m_last);
}

QString Screenshots::write(const QImage &img, const QString &fileName)
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dir.isEmpty() || !QDir().mkpath(dir))
        dir = QDir::homePath();
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !img.save(&buffer, "PNG")) {
        Q_EMIT failed(QStringLiteral("could not make a PNG of it"));
        return {};
    }
    // complete or not at all (a full disk), and never over another picture
    SafeSave::Outcome o;
    for (int tries = 0; tries < 20; ++tries) {
        const QString path = uniquePath(dir, fileName);
        o = SafeSave::write(path, png, SafeSave::Stamp{}, {});
        if (o)
            return path;
        if (o.result != SafeSave::Result::Conflict)   // else the name was taken in this moment
            break;
    }
    Q_EMIT failed(QStringLiteral("could not write to %1. %2").arg(dir, o.reason));
    return {};
}

void Screenshots::captureScreen(const QString &main)
{
    Q_EMIT aboutToCapture();
    QTimer::singleShot(80, this, [this, main] {  // one or two frames for the thumbnail / popups to unmap
        QStringList names;
        for (const QScreen *s : QGuiApplication::screens())
            s->name() == main ? names.prepend(s->name()) : names.append(s->name());
        // all pictures first (one moment), then the files, the main display's with the plain name
        auto shots = std::make_shared<QList<QImage>>(names.size());
        auto left = std::make_shared<qsizetype>(names.size());
        const QString name = fileNameFor(QDateTime::currentDateTime());
        for (qsizetype i = 0; i < names.size(); ++i)
            call(QStringLiteral("CaptureScreen"), {names[i]}, {{QStringLiteral("native-resolution"), true}},
                 [this, shots, left, name, i](const QImage &img) {
                     (*shots)[i] = img;
                     if (--*left > 0)
                         return;
                     QString first;
                     for (const QImage &shot : std::as_const(*shots)) {
                         const QString path = shot.isNull() ? QString() : write(shot, name);
                         if (first.isEmpty())
                             first = path;
                     }
                     if (first.isEmpty())
                         return;
                     m_last = QUrl::fromLocalFile(first);
                     Q_EMIT captured(m_last);
                 });
    });
}

void Screenshots::beginSelection()
{
    if (m_selecting)
        return;
    m_selecting = true;
    Q_EMIT selectingChanged();
}

bool Screenshots::endSelection()
{
    if (!m_selecting)
        return false;
    m_selecting = false;
    Q_EMIT selectingChanged();
    return true;
}

void Screenshots::cancelSelection()
{
    if (endSelection())
        Q_EMIT cancelled();
}

void Screenshots::captureArea(qreal x, qreal y, qreal w, qreal h)
{
    if (w < 2 || h < 2) {   // a click without a drag
        cancelSelection();
        return;
    }
    endSelection();
    const QRect r = QRectF(x, y, w, h).toAlignedRect();
    Q_EMIT aboutToCapture();
    // Let the selector surface unmap before KWin renders the area.
    QTimer::singleShot(80, this, [this, r] {
        // ScreenShot2.CaptureArea(x: i, y: i, width: u, height: u, options, pipe): unsigned sizes, or KWin
        // rejects the call ("No such method ... signature 'iiiia{sv}h'")
        call(QStringLiteral("CaptureArea"), {r.x(), r.y(), uint(r.width()), uint(r.height())},
             {{QStringLiteral("native-resolution"), true}});
    });
}

void Screenshots::captureWindowUnderCursor()
{
    endSelection();
    Q_EMIT aboutToCapture();
    QTimer::singleShot(60, this, [this] {
        call(QStringLiteral("CaptureInteractive"), {uint(0)},  // 0 = window; KWin highlights and the user clicks
             {{QStringLiteral("include-decoration"), true}, {QStringLiteral("include-shadow"), true},
              {QStringLiteral("native-resolution"), true}});
    });
}
