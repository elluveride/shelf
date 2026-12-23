#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

#include <functional>

// Control Center > Night Shift on KWin's Night Light (org.kde.KWin.NightLight; the schedule itself belongs to Settings >
// Displays > Night Shift). A click changes what the screen does now and leaves the schedule alone, as on macOS:
//  - warm because of the schedule -> paused (KWin's inhibit) until that night is over or the next click
//  - not warm -> warm now: the pause ends, or Night Light runs constantly until the next click brings the schedule back
class NightLight : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)   // KWin answers and the displays can do it
    Q_PROPERTY(bool on READ on NOTIFY changed)

public:
    struct Config {
        bool active = false;      // kwinrc [NightColor] Active
        bool constant = false;    // Mode=Constant
        bool operator==(const Config &) const = default;
    };
    struct Step {
        enum Kind { Pause, Resume, Write } kind = Write;
        Config config;            // Write: what to store
        bool pause = false;       // Write: and pause, because it is night by the schedule
        bool operator==(const Step &) const = default;
    };
    explicit NightLight(QObject *parent = nullptr);

    bool available() const { return m_live.value(QStringLiteral("available")).toBool(); }
    bool on() const { return isOn(m_live); }
    Q_INVOKABLE void toggle();

    static bool isOn(const QVariantMap &live);
    // what a click does. `before`: the config a click replaced by the constant mode, if that is what runs now
    static Step next(const QVariantMap &live, const Config &now, const Config &before);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onPropertiesChanged(const QString &iface, const QVariantMap &values, const QStringList &invalidated);

private:
    void refresh();
    void pause();
    void resume();
    QVariantMap m_live;
    uint m_cookie = 0;
    bool m_paused = false;
};
