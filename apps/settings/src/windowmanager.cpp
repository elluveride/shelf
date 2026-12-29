#include "windowmanager.h"
#include "kdeconfig.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

static int kwinCall(const QString &method, const QString &arg)
{
    QDBusMessage msg;
    if (method == u"glass") {
        msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/ShelfGlass"_s, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        msg << u"org.shelf.Glass"_s << u"Quality"_s;
        const QDBusMessage r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 1000);
        return r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty() ? r.arguments().constFirst().value<QDBusVariant>().variant().toInt() : -1;
    }
    if (method == u"reconfigure") {
        msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s, u"reconfigure"_s);
    } else {
        msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/Effects"_s, u"org.kde.kwin.Effects"_s, method);
        msg << arg;
    }
    const QDBusMessage r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    if (r.type() != QDBusMessage::ReplyMessage)
        return -1;
    return r.arguments().isEmpty() ? 1 : int(r.arguments().constFirst().toBool());
}

WindowManagerBackend::WindowManagerBackend(QObject *parent)
    : WindowManagerBackend(kwinCall, true, parent)
{
}

WindowManagerBackend::WindowManagerBackend(KWinCall kwin, bool notify, QObject *parent)
    : QObject(parent), m_kwin(std::move(kwin)), m_notify(notify)
{
}

WindowManagerBackend *WindowManagerBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new WindowManagerBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QString WindowManagerBackend::minimizeEffect() const
{
    // Shelf's own effect (kwin/effects/genie: the Dock's Genie mesh, or Scale); the Shelf session kwinrc enables it.
    if (KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"shelf-genieEnabled"_s, u"false"_s) == u"true")
        return KdeConfig::read(u"kwinrc"_s, u"Effect-shelf-genie"_s, u"Mode"_s, u"genie"_s) == u"scale" ? u"scale"_s : u"genie"_s;
    // Outside it, KWin's defaults: Squash on, Magic Lamp off
    if (KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"magiclampEnabled"_s, u"false"_s) == u"true")
        return u"genie"_s;
    if (KdeConfig::read(u"kwinrc"_s, u"Plugins"_s, u"squashEnabled"_s, u"true"_s) == u"true")
        return u"scale"_s;
    return u"none"_s;
}

void WindowManagerBackend::setMinimizeEffect(const QString &effect)
{
    if (!(effect == u"genie" || effect == u"scale" || effect == u"none") || effect == minimizeEffect())
        return;
    const bool on = effect != u"none";
    // Both macOS animations are modes of shelf-genie; KWin's magiclamp/squash stay off so two minimise
    // animations never fight over the window.
    KdeConfig::write(u"kwinrc"_s, u"Plugins"_s, u"shelf-genieEnabled"_s, on, m_notify);
    if (on)
        KdeConfig::write(u"kwinrc"_s, u"Effect-shelf-genie"_s, u"Mode"_s, effect, m_notify);
    KdeConfig::write(u"kwinrc"_s, u"Plugins"_s, u"magiclampEnabled"_s, false, m_notify);
    KdeConfig::write(u"kwinrc"_s, u"Plugins"_s, u"squashEnabled"_s, false, m_notify);
    if (m_kwin) {
        m_kwin(u"unloadEffect"_s, u"magiclamp"_s);
        m_kwin(u"unloadEffect"_s, u"squash"_s);
        if (on) {
            m_kwin(u"loadEffect"_s, u"shelf-genie"_s);
            m_kwin(u"reconfigureEffect"_s, u"shelf-genie"_s);   // already loaded: re-read Mode
        } else {
            m_kwin(u"unloadEffect"_s, u"shelf-genie"_s);
        }
    }
    Q_EMIT changed();
}

QString WindowManagerBackend::titlebarDoubleClick() const
{
    const QString c = KdeConfig::read(u"kwinrc"_s, u"Windows"_s, u"TitlebarDoubleClickCommand"_s, u"Maximize"_s);
    if (c == u"Minimize")
        return u"minimize"_s;
    if (c == u"Nothing")
        return u"none"_s;
    return u"zoom"_s;   // Maximize, and KDE's other actions (Shade, Close, ...) shown as the macOS default
}

void WindowManagerBackend::setTitlebarDoubleClick(const QString &action)
{
    const QString cmd = action == u"minimize" ? u"Minimize"_s : action == u"none" ? u"Nothing"_s : action == u"zoom" ? u"Maximize"_s : QString();
    if (cmd.isEmpty() || action == titlebarDoubleClick())
        return;
    KdeConfig::write(u"kwinrc"_s, u"Windows"_s, u"TitlebarDoubleClickCommand"_s, cmd, m_notify);
    if (m_kwin)
        m_kwin(u"reconfigure"_s, QString());
    Q_EMIT changed();
}

QString WindowManagerBackend::glassQuality() const
{
    const QString q = KdeConfig::read(u"kwinrc"_s, u"Effect-shelf-glass"_s, u"Quality"_s, u"auto"_s).toLower();
    return q == u"full" || q == u"reduced" || q == u"off" ? q : u"auto"_s;
}

int WindowManagerBackend::glassNow() const { return m_kwin ? m_kwin(u"glass"_s, QString()) : -1; }

void WindowManagerBackend::setGlassQuality(const QString &level)
{
    if (!(level == u"auto" || level == u"full" || level == u"reduced" || level == u"off") || level == glassQuality())
        return;
    KdeConfig::write(u"kwinrc"_s, u"Effect-shelf-glass"_s, u"Quality"_s, level, m_notify);
    if (m_kwin)
        m_kwin(u"reconfigureEffect"_s, u"shelf-glass"_s);
    Q_EMIT changed();
}

bool WindowManagerBackend::separateSpaces() const
{
    return KdeConfig::read(u"kwinrc"_s, u"Windows"_s, u"PerOutputVirtualDesktops"_s, u"false"_s) == u"true";
}

void WindowManagerBackend::setSeparateSpaces(bool on)
{
    if (on == separateSpaces())
        return;
    KdeConfig::write(u"kwinrc"_s, u"Windows"_s, u"PerOutputVirtualDesktops"_s, on, m_notify);
    if (m_kwin)
        m_kwin(u"reconfigure"_s, {});
    Q_EMIT changed();
}
