#include "settings.h"

#include <QStandardPaths>

static QString defaultFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf");
}

ShellSettings::ShellSettings(QObject *parent)
    : ShellSettings(defaultFile(), parent)
{
}

ShellSettings::ShellSettings(const QString &file, QObject *parent)
    : QObject(parent), m_s(file, QSettings::IniFormat)
{
}

ShellSettings *ShellSettings::create(QQmlEngine *, QJSEngine *)
{
    static ShellSettings *instance = new ShellSettings;
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QStringList ShellSettings::defaultPins()
{
    // macOS-like first-run Dock; third-party ids only show when installed (Dock filters unknown ids).
    return {QStringLiteral("org.shelf.finder"), QStringLiteral("apps"), QStringLiteral("org.mozilla.firefox"),
            QStringLiteral("org.shelf.terminal"), QStringLiteral("org.shelf.textedit"), QStringLiteral("org.shelf.preview"),
            QStringLiteral("org.shelf.calculator"), QStringLiteral("org.shelf.activitymonitor"),
            QStringLiteral("org.shelf.appstore"), QStringLiteral("org.shelf.settings")};
}

QStringList ShellSettings::dockPins() const
{
    if (!m_s.contains(QStringLiteral("Dock/pins")))
        return defaultPins();
    return m_s.value(QStringLiteral("Dock/pins")).toStringList();
}

void ShellSettings::setDockPins(const QStringList &pins)
{
    QStringList clean;
    for (const QString &p : pins)   // no duplicates, Finder always first (it can't be removed on macOS)
        if (!p.isEmpty() && !clean.contains(p))
            clean << p;
    clean.removeAll(QStringLiteral("org.shelf.finder"));
    clean.prepend(QStringLiteral("org.shelf.finder"));
    if (clean == dockPins() && m_s.contains(QStringLiteral("Dock/pins")))
        return;
    m_s.setValue(QStringLiteral("Dock/pins"), clean);
    m_s.sync();
    Q_EMIT dockPinsChanged();
}

void ShellSettings::pin(const QString &appId, int index)
{
    QStringList p = dockPins();
    if (p.contains(appId))
        return;
    if (index < 0 || index > p.size())
        p.append(appId);
    else
        p.insert(index, appId);
    setDockPins(p);
}

void ShellSettings::unpin(const QString &appId)
{
    QStringList p = dockPins();
    p.removeAll(appId);
    setDockPins(p);
}

void ShellSettings::movePin(const QString &appId, int toIndex)
{
    QStringList p = dockPins();
    const qsizetype from = p.indexOf(appId);
    if (from < 0)
        return;
    p.removeAt(from);
    p.insert(std::clamp<qsizetype>(toIndex, 1, p.size()), appId);   // index 0 stays Finder
    setDockPins(p);
}

bool ShellSettings::dockMagnification() const { return m_s.value(QStringLiteral("Dock/magnification"), false).toBool(); }
void ShellSettings::setDockMagnification(bool on)
{
    m_s.setValue(QStringLiteral("Dock/magnification"), on);
    Q_EMIT changed();
}
// macOS default: off (ref 03 shows a bare battery); when on, Golden Gate draws the number inside the body
bool ShellSettings::batteryPercentage() const { return m_s.value(QStringLiteral("MenuBar/batteryPercentage"), false).toBool(); }
void ShellSettings::setBatteryPercentage(bool on)
{
    m_s.setValue(QStringLiteral("MenuBar/batteryPercentage"), on);
    Q_EMIT changed();
}
bool ShellSettings::menuBarBackground() const { return m_s.value(QStringLiteral("MenuBar/background"), false).toBool(); }
void ShellSettings::setMenuBarBackground(bool on)
{
    m_s.setValue(QStringLiteral("MenuBar/background"), on);
    Q_EMIT changed();
}

QString ShellSettings::appearance() const
{
    const QString m = m_s.value(QStringLiteral("Appearance/mode"), QStringLiteral("dark")).toString();
    return m == QStringLiteral("light") ? m : QStringLiteral("dark");
}

void ShellSettings::setAppearance(const QString &mode)
{
    const QString m = mode == QStringLiteral("light") ? mode : QStringLiteral("dark");
    if (m == appearance() && m_s.contains(QStringLiteral("Appearance/mode")))
        return;
    m_s.setValue(QStringLiteral("Appearance/mode"), m);
    m_s.sync();
    Q_EMIT changed();
}

QString ShellSettings::iconStyle() const
{
    const QString s = m_s.value(QStringLiteral("Appearance/iconStyle"), QStringLiteral("default")).toString();
    return s == u"dark-auto" || s == u"dark-always" ? s : QStringLiteral("default");
}

void ShellSettings::setIconStyle(const QString &style)
{
    const QString s = style == u"dark-auto" || style == u"dark-always" ? style : QStringLiteral("default");
    if (s == iconStyle() && m_s.contains(QStringLiteral("Appearance/iconStyle")))
        return;
    m_s.setValue(QStringLiteral("Appearance/iconStyle"), s);
    m_s.sync();
    Q_EMIT changed();
}
