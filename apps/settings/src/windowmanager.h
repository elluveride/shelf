#pragma once
#include <QObject>
#include <QQmlEngine>

#include <functional>

// Settings > Desktop & Dock, the KWin half:
//  - Minimized window animation: kwinrc [Plugins] magiclampEnabled ("genie", KWin's Magic Lamp) / squashEnabled
//    ("scale"); applied now through org.kde.kwin.Effects load/unloadEffect
//  - Glass (Settings > Displays): kwinrc [Effect-shelf-glass] Quality, read again by the effect at once
//  - Window title bar double-click action: kwinrc [Windows] TitlebarDoubleClickCommand (Maximize = Zoom, Minimize,
//    Nothing), applied by a KWin reconfigure. Server-side title bars (shelf-decoration) follow it.
class WindowManagerBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(WindowManager)
    QML_SINGLETON
    Q_PROPERTY(QString minimizeEffect READ minimizeEffect NOTIFY changed)   // "genie" | "scale" | "none"
    Q_PROPERTY(QString titlebarDoubleClick READ titlebarDoubleClick NOTIFY changed)   // "zoom" | "minimize" | "none"
    Q_PROPERTY(bool separateSpaces READ separateSpaces NOTIFY changed)   // kwinrc [Windows] PerOutputVirtualDesktops, live with a reconfigure

    Q_PROPERTY(QString glassQuality READ glassQuality NOTIFY changed)    // "auto" | "full" | "reduced" | "off"
    Q_PROPERTY(int glassNow READ glassNow NOTIFY changed)                // what is drawn: 2 full, 1 reduced, 0 off; -1 no answer

public:
    // kwin(method, arg): org.kde.kwin.Effects <method>(arg) for load/unload/isEffectLoaded, or "reconfigure" on /KWin, or
    // "glass" for the level shelf-glass draws at.
    // Returns -1 when KWin didn't answer, else the bool reply (1 for void methods).
    using KWinCall = std::function<int(const QString &method, const QString &arg)>;
    explicit WindowManagerBackend(QObject *parent);
    WindowManagerBackend(KWinCall kwin, bool notify, QObject *parent);   // tests
    static WindowManagerBackend *create(QQmlEngine *, QJSEngine *);

    QString minimizeEffect() const;
    QString titlebarDoubleClick() const;
    Q_INVOKABLE void setMinimizeEffect(const QString &effect);
    Q_INVOKABLE void setTitlebarDoubleClick(const QString &action);
    QString glassQuality() const;
    int glassNow() const;
    Q_INVOKABLE void setGlassQuality(const QString &level);
    bool separateSpaces() const;
    Q_INVOKABLE void setSeparateSpaces(bool on);

Q_SIGNALS:
    void changed();

private:
    KWinCall m_kwin;
    bool m_notify = true;
};
