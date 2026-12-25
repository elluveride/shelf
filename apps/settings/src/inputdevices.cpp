#include "inputdevices.h"
#include "kdeconfig.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

class KWinInputBus : public InputBus
{
public:
    QStringList devices() override
    {
        auto msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/org/kde/KWin/InputDevice"_s,
                                                  u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        msg << u"org.kde.KWin.InputDeviceManager"_s << u"devicesSysNames"_s;
        const QDBusMessage r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
            return {};
        return r.arguments().constFirst().value<QDBusVariant>().variant().toStringList();
    }
    QVariantMap properties(const QString &sys) override
    {
        auto msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/org/kde/KWin/InputDevice/"_s + sys,
                                                  u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
        msg << u"org.kde.KWin.InputDevice"_s;
        const QDBusMessage r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
            return {};
        return qdbus_cast<QVariantMap>(r.arguments().constFirst());
    }
    bool set(const QString &sys, const QString &property, const QVariant &value) override
    {
        auto msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/org/kde/KWin/InputDevice/"_s + sys,
                                                  u"org.freedesktop.DBus.Properties"_s, u"Set"_s);
        msg << u"org.kde.KWin.InputDevice"_s << property << QVariant::fromValue(QDBusVariant(value));
        return QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000).type() == QDBusMessage::ReplyMessage;
    }
};

class FixtureInputBus : public InputBus
{
public:
    explicit FixtureInputBus(const QString &file)
    {
        QFile f(file);
        if (f.open(QIODevice::ReadOnly))
            m_data = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    }
    QStringList devices() override { return m_data.keys(); }
    QVariantMap properties(const QString &sys) override { return m_data.value(sys).toMap(); }
    bool set(const QString &sys, const QString &property, const QVariant &value) override
    {
        QVariantMap p = m_data.value(sys).toMap();
        p[property] = value;
        m_data[sys] = p;
        return true;
    }

private:
    QVariantMap m_data;
};

// the libinput "supports<X>" flag that guards a property, if any
QString supportFlag(const QString &property)
{
    static const QHash<QString, QString> map{
        {u"pointerAcceleration"_s, u"supportsPointerAcceleration"_s},
        {u"pointerAccelerationProfileFlat"_s, u"supportsPointerAccelerationProfileFlat"_s},
        {u"pointerAccelerationProfileAdaptive"_s, u"supportsPointerAccelerationProfileAdaptive"_s},
        {u"naturalScroll"_s, u"supportsNaturalScroll"_s},
        {u"leftHanded"_s, u"supportsLeftHanded"_s},
        {u"clickMethodClickfinger"_s, u"supportsClickMethodClickfinger"_s},
        {u"clickMethodAreas"_s, u"supportsClickMethodAreas"_s},
        {u"disableWhileTyping"_s, u"supportsDisableWhileTyping"_s},
        {u"middleEmulation"_s, u"supportsMiddleEmulation"_s},
    };
    return map.value(property);
}

} // namespace

std::unique_ptr<InputBus> InputBus::kwin() { return std::make_unique<KWinInputBus>(); }
std::unique_ptr<InputBus> InputBus::fixture(const QString &jsonFile) { return std::make_unique<FixtureInputBus>(jsonFile); }

static std::unique_ptr<InputBus> defaultBus()
{
    const QString fixture = qEnvironmentVariable("SHELF_SETTINGS_INPUT_FIXTURE");
    return fixture.isEmpty() ? InputBus::kwin() : InputBus::fixture(fixture);
}

InputDevices::InputDevices(QObject *parent)
    : InputDevices(defaultBus(), true, parent)
{
}

InputDevices::InputDevices(std::unique_ptr<InputBus> bus, bool notify, QObject *parent)
    : QObject(parent), m_bus(std::move(bus)), m_notify(notify)
{
    refresh();
}

InputDevices::~InputDevices() = default;

InputDevices *InputDevices::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new InputDevices(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

bool InputDevices::isTouchpad(const QVariantMap &p) { return p.value(u"touchpad"_s).toBool(); }

bool InputDevices::isMouse(const QVariantMap &p)
{
    return p.value(u"pointer"_s).toBool() && !isTouchpad(p) && !p.value(u"tabletTool"_s).toBool()
        && !p.value(u"touch"_s).toBool() && p.value(u"enabled"_s, true).toBool();
}

void InputDevices::refresh()
{
    m_mice.clear();
    m_touchpads.clear();
    m_props.clear();
    const QStringList devs = m_bus->devices();
    m_available = !devs.isEmpty();
    for (const QString &d : devs) {
        const QVariantMap p = m_bus->properties(d);
        m_props.insert(d, p);
        if (isTouchpad(p))
            m_touchpads << d;
        else if (isMouse(p))
            m_mice << d;
    }
    // representative mouse: a real pointer (not a keyboard's pointer half, not a virtual device) first
    auto rank = [this](const QString &d) {
        const QVariantMap &p = m_props[d];
        return (p.value(u"isVirtual"_s).toBool() ? 2 : 0) + (p.value(u"keyboard"_s).toBool() ? 1 : 0);
    };
    std::stable_sort(m_mice.begin(), m_mice.end(), [&](const QString &a, const QString &b) { return rank(a) < rank(b); });
    m_mouse = m_mice.isEmpty() ? QVariantMap() : m_props.value(m_mice.constFirst());
    m_touchpad = m_touchpads.isEmpty() ? QVariantMap() : m_props.value(m_touchpads.constFirst());
    Q_EMIT changed();
}

QStringList InputDevices::mouseNames() const
{
    QStringList names;
    for (const QString &d : m_mice) {
        const QVariantMap &p = m_props[d];
        const QString n = p.value(u"name"_s).toString();
        if (!p.value(u"isVirtual"_s).toBool() && !p.value(u"keyboard"_s).toBool() && !names.contains(n))
            names << n;
    }
    return names;
}

int InputDevices::apply(const QStringList &devices, const QString &property, const QVariant &value)
{
    const QString flag = supportFlag(property);
    int n = 0;
    for (const QString &d : devices) {
        const QVariantMap &p = m_props[d];
        if (!flag.isEmpty() && !p.value(flag).toBool())
            continue;
        if (!p.contains(property))
            continue;
        // keep KWin's D-Bus type: a JS number 0 arrives as int, but pointerAcceleration is a double ('d')
        QVariant typed = value;
        if (!typed.convert(p.value(property).metaType()))
            continue;
        if (m_bus->set(d, property, typed))
            ++n;
    }
    refresh();
    return n;
}

int InputDevices::setMouse(const QString &property, const QVariant &value) { return apply(m_mice, property, value); }
int InputDevices::setTouchpad(const QString &property, const QVariant &value) { return apply(m_touchpads, property, value); }

int InputDevices::doubleClickInterval() const
{
    const int ms = KdeConfig::read(u"kdeglobals"_s, u"KDE"_s, u"DoubleClickInterval"_s, u"400"_s).toInt();
    return ms > 0 ? ms : 400;
}

void InputDevices::setDoubleClickInterval(int ms)
{
    ms = std::clamp(ms, 150, 2000);
    if (ms == doubleClickInterval())
        return;
    KdeConfig::write(u"kdeglobals"_s, u"KDE"_s, u"DoubleClickInterval"_s, ms, m_notify);
    Q_EMIT changed();
}
