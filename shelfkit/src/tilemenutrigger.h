#pragma once
#include "shelfkit_export.h"
#include "tilemenubutton.h"

#include <QQmlEngine>

// TileMenuButton for QML (TrafficLights.qml): anchor in window coordinates, then hover / press / release.
class SHELFKIT_EXPORT TileMenuTrigger : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QPointF anchor MEMBER m_anchor)

public:
    explicit TileMenuTrigger(QObject *parent = nullptr);
    Q_INVOKABLE void hover(bool in) { m_button.hover(in); }
    Q_INVOKABLE void press() { m_button.press(); }
    Q_INVOKABLE bool release() { return m_button.release(); }

private:
    QPointF m_anchor;
    TileMenuButton m_button;
};
