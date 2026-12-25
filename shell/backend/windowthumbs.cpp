#include "windowthumbs.h"

#include "windowshot.h"

#include <QSet>
#include <QUrl>

// One store for QML and the image provider. QML may construct the singleton itself rather than calling create(), so
// the first instance registers itself and instance() hands that one out.
static WindowThumbs *s_instance = nullptr;

WindowThumbs::WindowThumbs(QObject *parent)
    : QObject(parent)
{
    if (!s_instance)
        s_instance = this;
}

WindowThumbs::~WindowThumbs()
{
    if (s_instance == this)
        s_instance = nullptr;
}

WindowThumbs *WindowThumbs::instance()
{
    if (!s_instance)
        new WindowThumbs(nullptr);
    return s_instance;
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
    if (uuid.isEmpty() || m_pending.contains(uuid))
        return;
    m_pending.insert(uuid);
    captureWindow(uuid, this, [this, uuid](const QImage &full, const QString &error) {
        m_pending.remove(uuid);
        if (!error.isEmpty())
            fprintf(stderr, "WindowThumbs: %s\n", qPrintable(error));
        if (full.isNull())
            return;
        const bool large = full.width() > MaxSide || full.height() > MaxSide;
        m_images.insert(uuid, large ? full.scaled(MaxSide, MaxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation) : full);
        ++m_revision;
        Q_EMIT revisionChanged();
    });
}

QImage WindowThumbProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // KWin's uuids carry braces, which arrive percent-encoded; "?<revision>" only defeats QML's cache
    const QString uuid = QUrl::fromPercentEncoding(id.section(u'?', 0, 0).toUtf8());
    QImage img = WindowThumbs::instance()->image(uuid);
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
