#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

#include <memory>

// KWin's libinput devices (org.kde.KWin /org/kde/KWin/InputDevice/<sysName>, interface org.kde.KWin.InputDevice).
// Setting a property applies it at once and KWin saves it to kcminputrc itself. Abstract for tests and for
// screenshot fixtures (SHELF_SETTINGS_INPUT_FIXTURE=<json {sysName: {property: value}}>).
class InputBus
{
public:
    virtual ~InputBus() = default;
    virtual QStringList devices() = 0;
    virtual QVariantMap properties(const QString &sysName) = 0;
    virtual bool set(const QString &sysName, const QString &property, const QVariant &value) = 0;
    static std::unique_ptr<InputBus> kwin();
    static std::unique_ptr<InputBus> fixture(const QString &jsonFile);
};

// Settings > Mouse / Trackpad. A setting is written to every device of that kind that supports it (macOS has one
// setting per kind, not per device); the values shown come from the first real one (mice over virtual pointers).
// Double-click speed is kdeglobals [KDE] DoubleClickInterval (Qt and KDE apps read it).
class InputDevices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)   // KWin answered
    Q_PROPERTY(bool hasMouse READ hasMouse NOTIFY changed)
    Q_PROPERTY(bool hasTouchpad READ hasTouchpad NOTIFY changed)
    Q_PROPERTY(QVariantMap mouse READ mouse NOTIFY changed)        // representative mouse's properties (+ "name")
    Q_PROPERTY(QVariantMap touchpad READ touchpad NOTIFY changed)
    Q_PROPERTY(QStringList mouseNames READ mouseNames NOTIFY changed)
    Q_PROPERTY(int doubleClickInterval READ doubleClickInterval NOTIFY changed)

public:
    explicit InputDevices(QObject *parent = nullptr);
    InputDevices(std::unique_ptr<InputBus> bus, bool notify, QObject *parent);   // tests
    ~InputDevices() override;
    static InputDevices *create(QQmlEngine *, QJSEngine *);

    // device classification on a property map
    static bool isMouse(const QVariantMap &p);      // pointer, not a touchpad / tablet
    static bool isTouchpad(const QVariantMap &p);

    bool available() const { return m_available; }
    bool hasMouse() const { return !m_mice.isEmpty(); }
    bool hasTouchpad() const { return !m_touchpads.isEmpty(); }
    QVariantMap mouse() const { return m_mouse; }
    QVariantMap touchpad() const { return m_touchpad; }
    QStringList mouseNames() const;
    int doubleClickInterval() const;

    // property = a KWin InputDevice property (pointerAcceleration, naturalScroll, leftHanded, scrollFactor,
    // pointerAccelerationProfileFlat, tapToClick, clickMethodClickfinger, ...); returns devices written
    Q_INVOKABLE int setMouse(const QString &property, const QVariant &value);
    Q_INVOKABLE int setTouchpad(const QString &property, const QVariant &value);
    Q_INVOKABLE void setDoubleClickInterval(int ms);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    int apply(const QStringList &devices, const QString &property, const QVariant &value);
    std::unique_ptr<InputBus> m_bus;
    bool m_notify = true;
    bool m_available = false;
    QStringList m_mice, m_touchpads;
    QHash<QString, QVariantMap> m_props;
    QVariantMap m_mouse, m_touchpad;
};
