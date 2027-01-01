#pragma once
#include "animation.h"

#include <QQuickPaintedItem>
#include <QUrl>

// A GIF, APNG or WebP that plays. Draws nothing until `showing`, so the still picture stays below it until then.
class AnimatedPicture : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source MEMBER m_source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool showing READ showing NOTIFY showingChanged)

public:
    explicit AnimatedPicture(QQuickItem *parent = nullptr);
    void setSource(const QUrl &url);
    bool showing() const { return !m_image.isNull(); }
    void paint(QPainter *p) override;

Q_SIGNALS:
    void sourceChanged();
    void showingChanged();

private:
    void restart();
    Animation m_animation;
    AnimationSetting m_setting;
    QUrl m_source;
    QImage m_image;
};
