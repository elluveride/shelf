#include "animatedpicture.h"

#include <QPainter>

AnimatedPicture::AnimatedPicture(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(&m_animation, &Animation::frame, this, [this](const QImage &image) {
        const bool first = m_image.isNull();
        m_image = image;
        update();
        if (first) Q_EMIT showingChanged();
    });
    connect(&m_setting, &AnimationSetting::changed, this, &AnimatedPicture::restart);
}

void AnimatedPicture::setSource(const QUrl &url)
{
    if (url == m_source) return;
    m_source = url;
    Q_EMIT sourceChanged();
    restart();
}

void AnimatedPicture::restart()
{
    m_animation.stop();
    if (!m_image.isNull()) {
        m_image = {};
        update();
        Q_EMIT showingChanged();
    }
    if (m_setting.allowed() && m_source.isLocalFile()) m_animation.play(m_source.toLocalFile());
}

void AnimatedPicture::paint(QPainter *p)
{
    if (m_image.isNull()) return;
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    const QSizeF size = QSizeF(m_image.size()).scaled(QSizeF(width(), height()), Qt::KeepAspectRatio);
    p->drawImage(QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size), m_image);
}
