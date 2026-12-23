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
    // screens whose front window is full screen. KWin lifts the shell's bar and Dock over such a window as soon as one
    // of the shell's own surfaces (an open menu, Spotlight) is the active window: Main.qml hides them meanwhile.
    Q_PROPERTY(QStringList fullScreenScreens READ fullScreenScreens NOTIFY fullScreenScreensChanged)
public:
    explicit GlassLink(QObject *parent = nullptr);
    // left | right | top | bottom | fill | left-right | left-quarters | quarters | fullscreen | screen:<name>
    Q_INVOKABLE void tileWindow(const QString &uuid, const QString &action);

    // Dark Mode: shelf-glass dims bright windows behind the shell's white labels
    Q_INVOKABLE void setDark(bool dark);

    QStringList fullScreenScreens() const { return m_fullScreen; }

Q_SIGNALS:
    void fullScreenScreensChanged();
    void fullScreenEdge(const QString &screen, bool inside);
    void fullScreenEdgeGone(const QString &screen);
    void tileMenuRequested(const QString &uuid, const QString &screen, double x, double y, bool tileable,
                           bool fullScreenable, int windows, const QStringList &otherScreens);
    void tileMenuLeft(bool now);

private Q_SLOTS:
    void onFullScreenScreens(const QStringList &screens);

private:
    QStringList m_fullScreen;
};
