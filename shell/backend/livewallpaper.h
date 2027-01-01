#pragma once
#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QTimer>

// Plays a Wallpaper Engine wallpaper (docs/wallpaper-engine.md): linux-wallpaperengine draws on a layer surface of its own on
// every display, and Main.qml makes the desktop above it see-through while `showing`. The still picture stays until the
// player has drawn, comes back when it ends, and is what the lock screen, Mission Control and the menu bar's colours use.
class LiveWallpaper : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool showing READ showing NOTIFY showingChanged)
    Q_PROPERTY(int stillRevision READ stillRevision NOTIFY stillChanged)
public:
    static constexpr int kTries = 3;
    explicit LiveWallpaper(QObject *parent = nullptr);
    ~LiveWallpaper() override;
    bool showing() const { return m_showing; }
    int stillRevision() const { return m_stillRevision; }
    // any name; one that isn't Wallpaper Engine's stops the player
    Q_INVOKABLE void play(const QString &wallpaper, const QStringList &screens, int fps, bool sound, bool reacts);
    static QStringList arguments(const QString &dir, const QString &assets, QStringList screens, int fps, bool sound, bool reacts, const QString &shot);

Q_SIGNALS:
    void showingChanged();
    void stillChanged();

private:
    void start();
    void stop();
    void lookForFrame();
    void ended();
    void setShowing(bool on);
    QString m_name, m_shot, m_said;
    QStringList m_screens;
    int m_fps = 30, m_failed = 0, m_stillRevision = 0;
    qint64 m_shotSize = -1;
    bool m_sound = false, m_reacts = false, m_showing = false;
    QProcess *m_player = nullptr;
    QTimer m_soon, m_look;
};
