#include "hotcorners.h"
#include "desktopreveal.h"

#include "effect/effect.h"
#include "effect/effecthandler.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace KWin
{

HotCorners::HotCorners(Effect *effect, DesktopReveal *reveal)
    : QObject(effect)
    , m_effect(effect)
    , m_reveal(reveal)
    , m_path(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf"))
{
    // QSettings rewrites the file (new inode): watch the directory too and re-add the file when it reappears
    const QString dir = QFileInfo(m_path).absolutePath();
    QDir().mkpath(dir);
    m_watch.addPath(dir);
    if (QFileInfo::exists(m_path))
        m_watch.addPath(m_path);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, this, &HotCorners::reload);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (QFileInfo::exists(m_path) && !m_watch.files().contains(m_path))
            m_watch.addPath(m_path);
        reload();
    });
    reload();
}

HotCorners::~HotCorners()
{
    for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it)
        effects->unreserveElectricBorder(ElectricBorder(it.key()), m_effect);
}

void HotCorners::reload()
{
    const QSettings s(m_path, QSettings::IniFormat);
    const std::pair<const char *, ElectricBorder> corners[] = {
        {"HotCorners/topLeft", ElectricTopLeft}, {"HotCorners/topRight", ElectricTopRight},
        {"HotCorners/bottomLeft", ElectricBottomLeft}, {"HotCorners/bottomRight", ElectricBottomRight}};
    for (const auto &[key, border] : corners) {
        const QString action = s.value(QLatin1String(key)).toString();
        const QString old = m_actions.value(border);
        if (action == old)
            continue;
        if (!old.isEmpty())
            effects->unreserveElectricBorder(border, m_effect);
        if (action.isEmpty() || action == u"none") {
            m_actions.remove(border);
        } else {
            m_actions.insert(border, action);
            effects->reserveElectricBorder(border, m_effect);
        }
    }
}

static void call(const QString &service, const QString &path, const QString &iface, const QString &method,
                 const QVariantList &args = {})
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, method);
    m.setArguments(args);
    QDBusConnection::sessionBus().asyncCall(m);
}

bool HotCorners::activate(ElectricBorder border)
{
    const QString a = m_actions.value(border);
    if (a.isEmpty() || effects->isScreenLocked())   // a hand still pushing into the corner that just locked the screen
        return false;
    const QString accel = QStringLiteral("org.kde.kglobalaccel"), comp = QStringLiteral("/component/kwin"),
                  compIface = QStringLiteral("org.kde.kglobalaccel.Component");
    const QString shell = QStringLiteral("org.shelf.Shell"), shellPath = QStringLiteral("/Shell");
    if (a == u"mission-control")
        call(accel, comp, compIface, QStringLiteral("invokeShortcut"), {QStringLiteral("Shelf Mission Control")});
    else if (a == u"app-windows")
        call(accel, comp, compIface, QStringLiteral("invokeShortcut"), {QStringLiteral("Shelf App Expose")});
    else if (a == u"desktop")
        m_reveal->setRevealed(!m_reveal->revealed());
    else if (a == u"notification-center")
        call(shell, shellPath, shell, QStringLiteral("ToggleNotificationCenter"));
    else if (a == u"apps")
        call(shell, shellPath, shell, QStringLiteral("ToggleApps"));
    else if (a == u"lock")
        call(QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"),
             QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("Lock"));
    else if (a == u"screen-saver")
        call(shell, shellPath, shell, QStringLiteral("Session"), {QStringLiteral("screensaver")});
    else
        return false;
    return true;
}
}
