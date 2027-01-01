#pragma once
#include <QObject>
#include <QTimer>

#include <functional>

// Settings > Notifications > "when display is sleeping": a new banner lights the display up for a moment. Nobody else would turn
// it off again (to PowerDevil nothing has happened), so this does, unless someone is at the computer by then.
// The logic only; displaylink.h is the real display and the real hand on the mouse, a test is another.
class DisplayWake : public QObject
{
    Q_OBJECT
public:
    static constexpr int kHoldMs = 5000;    // a monitor needs up to three seconds to show anything: the banner's time starts later
    static constexpr int kStayMs = 12'000;

    // mayLight: the setting is on, and the banner would be seen (not behind a lock screen that shows none)
    explicit DisplayWake(std::function<bool()> mayLight, QObject *parent = nullptr, int stayMs = kStayMs);
    void arrived(uint id, bool quiet);      // NotificationsModel::arrived
    void setAsleep(bool asleep);            // every display is off
    void setUsed();                         // mouse or keyboard
    bool lit() const { return m_dark.isActive(); }

Q_SIGNALS:
    void light();
    void dark();
    void lateBanner(uint id);

private:
    std::function<bool()> m_mayLight;
    QTimer m_dark;
    bool m_asleep = false;
    uint m_newest = 0;
};
