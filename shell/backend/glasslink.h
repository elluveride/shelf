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
    // "Automatically hide and show the menu bar: Always". Nobody but the compositor sees the pointer at a bare edge: without
    // shelf-glass barHides stays false and the bar where it is, or it would never come back.
    Q_PROPERTY(bool barHides READ barHides NOTIFY barHidesChanged)
    // "Never" and "On Desktop Only": the screens where a full-screen window has left the bar its place (fullscreenroom.h).
    // Without shelf-glass there are none, and the bar lies under full-screen windows as always.
    Q_PROPERTY(QStringList barStays READ barStays NOTIFY barStaysChanged)
public:
    explicit GlassLink(QObject *parent = nullptr);
    // left | right | top | bottom | fill | left-right | left-quarters | quarters | fullscreen | screen:<name>
    Q_INVOKABLE void tileWindow(const QString &uuid, const QString &action);

    // Dark Mode: shelf-glass dims bright windows behind the shell's white labels
    Q_INVOKABLE void setDark(bool dark);
    Q_INVOKABLE void setBarHides(bool on);
    Q_INVOKABLE void setBarStays(bool on);
    bool barHides() const { return m_barWanted && m_barPossible; }

    QStringList fullScreenScreens() const { return m_fullScreen; }
    QStringList barStays() const { return m_stays; }

Q_SIGNALS:
    void fullScreenScreensChanged();
    void barHidesChanged();
    void barStaysChanged();
    void fullScreenEdge(const QString &screen, bool inside);
    void fullScreenEdgeGone(const QString &screen);
    void tileMenuRequested(const QString &uuid, const QString &screen, double x, double y, bool tileable,
                           bool fullScreenable, int windows, const QStringList &otherScreens);
    void tileMenuLeft(bool now);

private Q_SLOTS:
    void onFullScreenScreens(const QStringList &screens);
    void onBarStaysScreens(const QStringList &screens);

private:
    void askBarHides();
    void askBarStays();
    bool m_staysWanted = false;
    bool m_barWanted = false, m_barPossible = true;   // possible until the effect says no: at a login the bar doesn't show up first
    QStringList m_fullScreen, m_stays;
};
