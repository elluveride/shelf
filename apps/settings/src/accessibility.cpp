#include "accessibility.h"
#include "kdeconfig.h"
#include "pointertheme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QProcess>
#include <QStandardPaths>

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
    tellPointer();
    Q_EMIT changed();
}

void AccessibilityBackend::tellPointer() const
{
    if (!m_notify)
        return;
    auto m = QDBusMessage::createSignal(u"/KGlobalSettings"_s, u"org.kde.KGlobalSettings"_s, u"notifyChange"_s);
    m << 5 << 0;   // CursorChanged: the only thing that makes KWin read kcminputrc again
    QDBusConnection::sessionBus().send(m);
}

static const QString s_black = u"#000000"_s, s_white = u"#ffffff"_s;

QString AccessibilityBackend::pointerFill() const { return KdeConfig::read(u"kcminputrc"_s, u"Shelf"_s, u"pointerFill"_s, s_black); }
QString AccessibilityBackend::pointerOutline() const { return KdeConfig::read(u"kcminputrc"_s, u"Shelf"_s, u"pointerOutline"_s, s_white); }

bool AccessibilityBackend::setPointerColours(const QString &fill, const QString &outline)
{
    const QColor f(fill), o(outline);
    if (!f.isValid() || !o.isValid())
        return false;
    const QString file = u"kcminputrc"_s;
    const QString icons = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/icons"_s;
    QString theme;
    if (f.name() == s_black && o.name() == s_white) {
        KdeConfig::remove(file, u"Mouse"_s, u"cursorTheme"_s, false);
        // Plasma's own login has another default: say "Shelf" only where the session doesn't
        if (KdeConfig::read(file, u"Mouse"_s, u"cursorTheme"_s) != u"Shelf")
            KdeConfig::write(file, u"Mouse"_s, u"cursorTheme"_s, u"Shelf"_s, m_notify);
        KdeConfig::remove(file, u"Shelf"_s, u"pointerFill"_s, false);
        KdeConfig::remove(file, u"Shelf"_s, u"pointerOutline"_s, false);
    } else {
        const QString source = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"icons/Shelf"_s, QStandardPaths::LocateDirectory);
        theme = source.isEmpty() ? QString() : PointerTheme::create(source, icons, f, o);
        if (theme.isEmpty())
            return false;
        KdeConfig::write(file, u"Mouse"_s, u"cursorTheme"_s, theme, m_notify);
        KdeConfig::write(file, u"Shelf"_s, u"pointerFill"_s, f.name(), false);
        KdeConfig::write(file, u"Shelf"_s, u"pointerOutline"_s, o.name(), false);
    }
    tellPointer();
    PointerTheme::removeOthers(icons, theme);
    Q_EMIT changed();
    return true;
}

bool AccessibilityBackend::effectOn(const QString &effect) const
{
    if (m_effects) {
        const int live = m_effects(u"isEffectLoaded"_s, effect);
        if (live >= 0)
            return live == 1;
    }
    return KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, effect + u"Enabled"_s, u"true"_s) == u"true";
}

void AccessibilityBackend::setEffect(const QString &effect, bool on)
{
    if (on == effectOn(effect))
        return;
    KdeConfig::write(u"kwinrc"_s, u"Plugins"_s, effect + u"Enabled"_s, on, m_notify);
    if (m_effects)
        m_effects(on ? u"loadEffect"_s : u"unloadEffect"_s, effect);
    Q_EMIT changed();
}

bool AccessibilityBackend::zoomEnabled() const { return effectOn(u"zoom"_s); }
void AccessibilityBackend::setZoomEnabled(bool on) { setEffect(u"zoom"_s, on); }
bool AccessibilityBackend::shakeToLocate() const { return effectOn(u"shakecursor"_s); }
void AccessibilityBackend::setShakeToLocate(bool on) { setEffect(u"shakecursor"_s, on); }

// kwinrc [Effect-zoom] PointerAxisGestureModifiers is text ("Ctrl"; a number is ignored); KWin's own default is Ctrl+Meta
static const QList<std::pair<QString, QString>> s_scrollKeys{{u"ctrl"_s, u"Ctrl"_s}, {u"alt"_s, u"Alt"_s}, {u"meta"_s, u"Meta"_s}};

QString AccessibilityBackend::scrollZoom() const
{
    if (!zoomEnabled())
        return {};
    const QString set = KdeConfig::read(u"kwinrc"_s, u"Effect-zoom"_s, u"PointerAxisGestureModifiers"_s);
    for (const auto &[id, key] : s_scrollKeys)
        if (set == key)
            return id;
    return {};
}

void AccessibilityBackend::setScrollZoom(const QString &modifier)
{
    QString key;
    for (const auto &[id, k] : s_scrollKeys)
        if (id == modifier)
            key = k;
    if (key.isEmpty())
        KdeConfig::remove(u"kwinrc"_s, u"Effect-zoom"_s, u"PointerAxisGestureModifiers"_s, m_notify);
    else
        KdeConfig::write(u"kwinrc"_s, u"Effect-zoom"_s, u"PointerAxisGestureModifiers"_s, key, m_notify);
    if (!key.isEmpty() && !zoomEnabled())
        setEffect(u"zoom"_s, true);
    if (m_effects)   // also after loading: only this reads the file again
        m_effects(u"reconfigureEffect"_s, u"zoom"_s);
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

void AccessibilityBackend::playVoiceSample(const QString &text, int rate)
{
    if (const QString say = QStandardPaths::findExecutable(u"spd-say"_s); !say.isEmpty())
        QProcess::startDetached(say, {u"--application-name"_s, u"shelf"_s, u"--rate"_s, QString::number(rate), u"--"_s, text});
}
