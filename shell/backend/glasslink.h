#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>

// What shelf-glass (org.kde.KWin /ShelfGlass) tells the shell about the pointer and windows: the top edge of a
// full-screen app (menu bar over it, kwin/effects/glass/fullscreenbar.h) and the green button's tile menu
// (tilemenu.h). Without the effect nothing is ever signalled.
class GlassLink : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit GlassLink(QObject *parent = nullptr);
    // left | right | top | bottom | fill | left-right | left-quarters | quarters | fullscreen | screen:<name>
    Q_INVOKABLE void tileWindow(const QString &uuid, const QString &action);

Q_SIGNALS:
    void fullScreenEdge(const QString &screen, bool inside);
    void fullScreenEdgeGone(const QString &screen);
    void tileMenuRequested(const QString &uuid, const QString &screen, double x, double y, bool tileable,
                           bool fullScreenable, int windows, const QStringList &otherScreens);
    void tileMenuLeft(bool now);
};
