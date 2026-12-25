#include "accessibility.h"
#include "kdeconfig.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>

#include <algorithm>

using namespace Qt::StringLiterals;

static int kwinEffects(const QString &method, const QString &effect)
{
    auto msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/Effects"_s, u"org.kde.kwin.Effects"_s, method);
    msg << effect;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    if (reply.type() != QDBusMessage::ReplyMessage)
        return -1;
    return reply.arguments().isEmpty() ? 1 : int(reply.arguments().constFirst().toBool());
}

AccessibilityBackend::AccessibilityBackend(QObject *parent)
    : AccessibilityBackend(kwinEffects, true, parent)
{
}

AccessibilityBackend::AccessibilityBackend(EffectsCall effects, bool notify, QObject *parent)
    : QObject(parent), m_effects(std::move(effects)), m_notify(notify)
{
}

AccessibilityBackend *AccessibilityBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new AccessibilityBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

int AccessibilityBackend::cursorSize() const
{
    const int px = KdeConfig::read(u"kcminputrc"_s, u"Mouse"_s, u"cursorSize"_s, u"24"_s).toInt();
    return px > 0 ? px : 24;
}

void AccessibilityBackend::setCursorSize(int px)
{
    px = std::clamp(px, 16, 128);
    if (px == cursorSize())
        return;
    KdeConfig::write(u"kcminputrc"_s, u"Mouse"_s, u"cursorSize"_s, px, m_notify);
    Q_EMIT changed();
}

bool AccessibilityBackend::zoomEnabled() const
{
    if (m_effects) {
        const int live = m_effects(u"isEffectLoaded"_s, u"zoom"_s);
        if (live >= 0)
            return live == 1;
    }
    return KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"zoomEnabled"_s, u"true"_s) == u"true";
}

void AccessibilityBackend::setZoomEnabled(bool on)
{
    if (on == zoomEnabled())
        return;
    KdeConfig::write(u"kwinrc"_s, u"Plugins"_s, u"zoomEnabled"_s, on, m_notify);
    if (m_effects)
        m_effects(on ? u"loadEffect"_s : u"unloadEffect"_s, u"zoom"_s);
    Q_EMIT changed();
}

QString AccessibilityBackend::zoomInShortcut() const
{
    const QString s = KdeConfig::prettyShortcut(KdeConfig::read(u"kglobalshortcutsrc"_s, u"kwin"_s, u"view_zoom_in"_s));
    return s.isEmpty() ? u"⌘+"_s : s;   // KWin's default Meta++
}

QString AccessibilityBackend::zoomOutShortcut() const
{
    const QString s = KdeConfig::prettyShortcut(KdeConfig::read(u"kglobalshortcutsrc"_s, u"kwin"_s, u"view_zoom_out"_s));
    return s.isEmpty() ? u"⌘−"_s : s;
}

bool AccessibilityBackend::kdeAnimationsReduced() const
{
    return KdeConfig::has(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s)
        && KdeConfig::read(u"kdeglobals"_s, u"KDE"_s, u"AnimationDurationFactor"_s).toDouble() == 0.0;
}

void AccessibilityBackend::setKdeReduceMotion(bool on)
{
    const QString file = u"kdeglobals"_s;
    if (on == kdeAnimationsReduced())
        return;
    if (on) {
        if (KdeConfig::has(file, u"KDE"_s, u"AnimationDurationFactor"_s))
            KdeConfig::write(file, u"Shelf"_s, u"SavedAnimationDurationFactor"_s,
                             KdeConfig::read(file, u"KDE"_s, u"AnimationDurationFactor"_s), false);
        KdeConfig::write(file, u"KDE"_s, u"AnimationDurationFactor"_s, 0, m_notify);
    } else {
        const QString saved = KdeConfig::read(file, u"Shelf"_s, u"SavedAnimationDurationFactor"_s);
        if (!saved.isEmpty() && saved.toDouble() > 0) {
            KdeConfig::write(file, u"KDE"_s, u"AnimationDurationFactor"_s, saved, m_notify);
        } else {
            KdeConfig::remove(file, u"KDE"_s, u"AnimationDurationFactor"_s, m_notify);
            // the session default (/etc/xdg) may itself be 0: then an explicit 1 is needed to really turn motion on
            if (kdeAnimationsReduced())
                KdeConfig::write(file, u"KDE"_s, u"AnimationDurationFactor"_s, 1, m_notify);
        }
        KdeConfig::remove(file, u"Shelf"_s, u"SavedAnimationDurationFactor"_s, false);
    }
    Q_EMIT changed();
}
