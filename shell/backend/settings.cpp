#include "settings.h"

#include <algorithm>
#include <cmath>

#include <QDir>
#include <QFileInfo>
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
    m_snapshot = snapshot();
    m_lastDark = darkNow();
    // QSettings replaces the file on every write (new inode), which drops a file watch: watch the directory too and
    // re-add the file after each event. Bursts of events (write + rename) collapse into one reload.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(60);
    connect(&m_debounce, &QTimer::timeout, this, &ShellSettings::reload);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    watch();
    m_autoTimer.setInterval(60 * 1000);
    connect(&m_autoTimer, &QTimer::timeout, this, [this] {
        if (darkNow() != m_lastDark) {
            m_lastDark = darkNow();
            Q_EMIT changed();
        }
    });
    updateAutoTimer();
}

ShellSettings *ShellSettings::create(QQmlEngine *, QJSEngine *)
{
    static ShellSettings *instance = new ShellSettings;
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

void ShellSettings::watch()
{
    const QString file = m_s.fileName();
    const QString dir = QFileInfo(file).absolutePath();
    QDir().mkpath(dir);
    if (!m_watch.directories().contains(dir))
        m_watch.addPath(dir);
    if (QFileInfo::exists(file) && !m_watch.files().contains(file))
        m_watch.addPath(file);
}

QVariantMap ShellSettings::snapshot() const
{
    QVariantMap m;
    const QStringList keys = m_s.allKeys();
    for (const QString &k : keys)
        m.insert(k, m_s.value(k));
    return m;
}

void ShellSettings::reload()
{
    m_s.sync();   // re-reads the file when another process changed it
    watch();
    const QVariantMap now = snapshot();
    if (now == m_snapshot)
        return;
    const bool pinsChanged = now.value(QStringLiteral("Dock/pins")) != m_snapshot.value(QStringLiteral("Dock/pins"));
    m_snapshot = now;
    m_lastDark = darkNow();
    updateAutoTimer();
    if (pinsChanged)
        Q_EMIT dockPinsChanged();
    Q_EMIT changed();
}

void ShellSettings::put(const QString &key, const QVariant &value)
{
    if (m_s.contains(key) && m_s.value(key) == value)
        return;
    m_s.setValue(key, value);
    m_s.sync();
    m_snapshot = snapshot();   // our own write: the watcher's reload() then finds nothing new
    m_lastDark = darkNow();
    updateAutoTimer();
    Q_EMIT changed();
}

void ShellSettings::updateAutoTimer()
{
    if (appearance() == u"auto")
        m_autoTimer.start();
    else
        m_autoTimer.stop();
}

bool ShellSettings::darkAt(const QString &mode, QTime time)
{
    if (mode == u"light")
        return false;
    if (mode == u"auto")
        return time < QTime(7, 0) || time >= QTime(19, 0);
    return true;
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
    m_snapshot = snapshot();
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
void ShellSettings::setDockMagnification(bool on) { put(QStringLiteral("Dock/magnification"), on); }
int ShellSettings::dockSize() const { return std::max(0, m_s.value(QStringLiteral("Dock/size"), 0).toInt()); }
void ShellSettings::setDockSize(int pt) { put(QStringLiteral("Dock/size"), std::max(0, pt)); }
int ShellSettings::dockMagnifiedSize() const { return std::max(0, m_s.value(QStringLiteral("Dock/magnifiedSize"), 0).toInt()); }
void ShellSettings::setDockMagnifiedSize(int pt) { put(QStringLiteral("Dock/magnifiedSize"), std::max(0, pt)); }
// macOS default: off (ref 03 shows a bare battery); when on, Golden Gate draws the number inside the body
bool ShellSettings::batteryPercentage() const { return m_s.value(QStringLiteral("MenuBar/batteryPercentage"), false).toBool(); }
void ShellSettings::setBatteryPercentage(bool on) { put(QStringLiteral("MenuBar/batteryPercentage"), on); }
bool ShellSettings::menuBarBackground() const { return m_s.value(QStringLiteral("MenuBar/background"), false).toBool(); }
void ShellSettings::setMenuBarBackground(bool on) { put(QStringLiteral("MenuBar/background"), on); }

QString ShellSettings::appearance() const
{
    const QString m = m_s.value(QStringLiteral("Appearance/mode"), QStringLiteral("dark")).toString();
    return m == u"light" || m == u"auto" ? m : QStringLiteral("dark");
}

void ShellSettings::setAppearance(const QString &mode)
{
    put(QStringLiteral("Appearance/mode"), mode == u"light" || mode == u"auto" ? mode : QStringLiteral("dark"));
}

QString ShellSettings::iconStyle() const
{
    const QString s = m_s.value(QStringLiteral("Appearance/iconStyle"), QStringLiteral("default")).toString();
    return s == u"dark-auto" || s == u"dark-always" ? s : QStringLiteral("default");
}

void ShellSettings::setIconStyle(const QString &style)
{
    put(QStringLiteral("Appearance/iconStyle"),
        style == u"dark-auto" || style == u"dark-always" ? style : QStringLiteral("default"));
}

static const QStringList &accentNames()
{
    // the 8 Tokens.accentPresets keys, plus macOS's default "Multicolor"
    static const QStringList names{QStringLiteral("multicolor"), QStringLiteral("blue"), QStringLiteral("purple"),
                                   QStringLiteral("pink"), QStringLiteral("red"), QStringLiteral("orange"),
                                   QStringLiteral("yellow"), QStringLiteral("green"), QStringLiteral("graphite")};
    return names;
}

QString ShellSettings::accentColor() const
{
    const QString a = m_s.value(QStringLiteral("Appearance/accent"), QStringLiteral("multicolor")).toString();
    return accentNames().contains(a) ? a : QStringLiteral("multicolor");
}

void ShellSettings::setAccentColor(const QString &name)
{
    put(QStringLiteral("Appearance/accent"), accentNames().contains(name) ? name : QStringLiteral("multicolor"));
}

qreal ShellSettings::glassOpacity() const
{
    bool ok = false;
    const qreal v = m_s.value(QStringLiteral("Appearance/glassOpacity")).toReal(&ok);
    return ok ? std::clamp(v, 0.0, 1.0) : -1;
}

void ShellSettings::setGlassOpacity(qreal v)
{
    // two decimals are plenty and keep slider drags from rewriting the file with float noise
    put(QStringLiteral("Appearance/glassOpacity"), std::round(std::clamp(v, 0.0, 1.0) * 100) / 100);
}

QString ShellSettings::wallpaper() const
{
    const QString w = m_s.value(QStringLiteral("Desktop/wallpaper"), QStringLiteral("golden-gate")).toString();
    return w.isEmpty() || w.contains(u'/') ? QStringLiteral("golden-gate") : w;
}

void ShellSettings::setWallpaper(const QString &name)
{
    if (!name.isEmpty() && !name.contains(u'/'))
        put(QStringLiteral("Desktop/wallpaper"), name);
}

QString ShellSettings::wallpaperVariant() const
{
    const QString v = m_s.value(QStringLiteral("Desktop/wallpaperVariant"), QStringLiteral("auto")).toString();
    return v == u"light" || v == u"dark" ? v : QStringLiteral("auto");
}

void ShellSettings::setWallpaperVariant(const QString &v)
{
    put(QStringLiteral("Desktop/wallpaperVariant"), v == u"light" || v == u"dark" ? v : QStringLiteral("auto"));
}

bool ShellSettings::lockScreenClockVisible() const
{
    return m_s.value(QStringLiteral("LockScreen/clockVisible"), true).toBool();
}

void ShellSettings::setLockScreenClockVisible(bool visible)
{
    put(QStringLiteral("LockScreen/clockVisible"), visible);
}

QString ShellSettings::lockScreenClockWeight() const
{
    const QString weight = m_s.value(QStringLiteral("LockScreen/clockWeight"), QStringLiteral("light")).toString();
    return QStringList{QStringLiteral("light"), QStringLiteral("regular"), QStringLiteral("medium"),
                       QStringLiteral("semibold"), QStringLiteral("bold")}
        .contains(weight) ? weight : QStringLiteral("light");
}

void ShellSettings::setLockScreenClockWeight(const QString &weight)
{
    const QStringList allowed{QStringLiteral("light"), QStringLiteral("regular"), QStringLiteral("medium"),
                              QStringLiteral("semibold"), QStringLiteral("bold")};
    put(QStringLiteral("LockScreen/clockWeight"), allowed.contains(weight) ? weight : QStringLiteral("light"));
}

bool ShellSettings::lockScreenMessageEnabled() const
{
    return m_s.value(QStringLiteral("LockScreen/messageEnabled"), false).toBool();
}

void ShellSettings::setLockScreenMessageEnabled(bool enabled)
{
    put(QStringLiteral("LockScreen/messageEnabled"), enabled);
}

QString ShellSettings::lockScreenMessage() const
{
    return m_s.value(QStringLiteral("LockScreen/message")).toString().left(120);
}

void ShellSettings::setLockScreenMessage(const QString &message)
{
    QString clean = message;
    clean.replace(u'\n', u' ');
    clean.replace(u'\r', u' ');
    put(QStringLiteral("LockScreen/message"), clean.left(120));
}
