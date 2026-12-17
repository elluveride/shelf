#include "keysender.h"

#include "keychord.h"

KeySender::KeySender(QObject *parent)
    : QWaylandClientExtensionTemplate<KeySender>(4)   // keyboard_key needs v4
{
    setParent(parent);
    connect(this, &QWaylandClientExtension::activeChanged, this, [this] {
        if (isActive())
            authenticate(QStringLiteral("Shelf"), QStringLiteral("Menu bar commands for apps without their own menus"));
    });
    initialize();
}

KeySender::~KeySender()
{
    if (isActive() && QtWayland::org_kde_kwin_fake_input::version() >= 5)
        destroy();
}

bool KeySender::send(const QString &chord)
{
    const QList<int> keys = KeyChord::parse(chord);
    if (keys.isEmpty() || !isActive() || QtWayland::org_kde_kwin_fake_input::version() < 4)
        return false;
    for (int k : keys)
        keyboard_key(uint32_t(k), 1);   // WL_KEYBOARD_KEY_STATE_PRESSED
    for (auto it = keys.crbegin(); it != keys.crend(); ++it)
        keyboard_key(uint32_t(*it), 0);
    return true;
}
