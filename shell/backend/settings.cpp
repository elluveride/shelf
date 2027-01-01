#include "settings.h"
#include "musicservice.h"
#include "ownart.h"

#include <algorithm>
#include <cmath>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

// the NotificationApps/... part of a snapshot (its own change signal: Settings rebuilds the app list on it)
static QVariantMap notificationAppsSnapshot(const QVariantMap &all)
{
    QVariantMap out;
    for (auto it = all.cbegin(); it != all.cend(); ++it)
        if (it.key().startsWith(QStringLiteral("NotificationApps/")))
            out.insert(it.key(), it.value());
    return out;
}

static QString defaultFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/shelf/shell.conf");
}

ShellSettings::ShellSettings(QObject *parent)
    : ShellSettings(defaultFile(), parent)
{
}

ShellSettings::ShellSettings(const QString &file, QObject *parent)
    : QObject(parent), m_s(file)
{
    m_snapshot = snapshot();
    m_lastDark = darkNow();
    m_lastFocus = activeFocusId();
    // QSettings replaces the file on every write (new inode), which drops a file watch: watch the directory too and
    // re-add the file after each event. Bursts of events (write + rename) collapse into one reload.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(60);
    connect(&m_debounce, &QTimer::timeout, this, &ShellSettings::reload);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    watch();
    m_autoTimer.setInterval(60 * 1000);
    connect(&m_autoTimer, &QTimer::timeout, this, &ShellSettings::checkSchedules);
    updateAutoTimer();
}

void ShellSettings::checkSchedules()
{
    if (darkNow() != m_lastDark || activeFocusId() != m_lastFocus) {
        m_lastDark = darkNow();
        m_lastFocus = activeFocusId();
        Q_EMIT changed();
    }
}

ShellSettings *ShellSettings::create(QQmlEngine *, QJSEngine *)
{
    static ShellSettings *instance = new ShellSettings(nullptr);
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
    const bool appsChanged = notificationAppsSnapshot(now) != notificationAppsSnapshot(m_snapshot);
    m_snapshot = now;
    m_lastDark = darkNow();
    m_lastFocus = activeFocusId();
    updateAutoTimer();
    if (pinsChanged)
        Q_EMIT dockPinsChanged();
    if (appsChanged)
        Q_EMIT notificationAppsChanged();
    Q_EMIT changed();
}

void ShellSettings::put(const QString &key, const QVariant &value) { putAll({{key, value}}); }

// several keys as one change (an invalid value removes the key)
void ShellSettings::putAll(const QVariantMap &values)
{
    bool any = false;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (!it.value().isValid()) {
            const QStringList before = m_s.allKeys();
            m_s.remove(it.key());   // a key or a whole group
            any = any || m_s.allKeys() != before;
        } else if (!m_s.contains(it.key()) || m_s.value(it.key()) != it.value()) {
            any = true;
            m_s.setValue(it.key(), it.value());
        }
    }
    if (!any)
        return;
    m_s.sync();
    m_snapshot = snapshot();   // our own write: the watcher's reload() then finds nothing new
    m_lastDark = darkNow();
    m_lastFocus = activeFocusId();
    updateAutoTimer();
    Q_EMIT changed();
}

void ShellSettings::updateAutoTimer()
{
    if (appearance() == u"auto" || anyFocusSchedule())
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
QString ShellSettings::menuBarAutohide() const
{
    const QString when = m_s.value(QStringLiteral("MenuBar/autohide")).toString();
    return when == u"always" || when == u"desktop" || when == u"never" ? when : QStringLiteral("fullscreen");
}
void ShellSettings::setMenuBarAutohide(const QString &when)
{
    put(QStringLiteral("MenuBar/autohide"), when == u"always" || when == u"desktop" || when == u"never" ? when : QStringLiteral("fullscreen"));
}
bool ShellSettings::menuBarBackground() const { return m_s.value(QStringLiteral("MenuBar/background"), false).toBool(); }
void ShellSettings::setMenuBarBackground(bool on) { put(QStringLiteral("MenuBar/background"), on); }
bool ShellSettings::menuBarChevron() const { return m_s.value(QStringLiteral("MenuBar/chevron"), false).toBool(); }
void ShellSettings::setMenuBarChevron(bool on) { put(QStringLiteral("MenuBar/chevron"), on); }
bool ShellSettings::clock24h() const { return m_s.value(QStringLiteral("MenuBar/clock24h"), false).toBool(); }
void ShellSettings::setClock24h(bool on) { put(QStringLiteral("MenuBar/clock24h"), on); }
bool ShellSettings::clockDate() const { return m_s.value(QStringLiteral("MenuBar/clockDate"), true).toBool(); }
void ShellSettings::setClockDate(bool on) { put(QStringLiteral("MenuBar/clockDate"), on); }
bool ShellSettings::clockDay() const { return m_s.value(QStringLiteral("MenuBar/clockDay"), true).toBool(); }
void ShellSettings::setClockDay(bool on) { put(QStringLiteral("MenuBar/clockDay"), on); }
bool ShellSettings::clockAmPm() const { return m_s.value(QStringLiteral("MenuBar/clockAmPm"), true).toBool(); }
void ShellSettings::setClockAmPm(bool on) { put(QStringLiteral("MenuBar/clockAmPm"), on); }
bool ShellSettings::clockSeconds() const { return m_s.value(QStringLiteral("MenuBar/clockSeconds"), false).toBool(); }
void ShellSettings::setClockSeconds(bool on) { put(QStringLiteral("MenuBar/clockSeconds"), on); }
int ShellSettings::recentItemsCount() const
{
    bool ok = false;
    const int n = m_s.value(QStringLiteral("MenuBar/recentItems"), 10).toInt(&ok);
    return ok ? std::clamp(n, 0, 50) : 10;
}
void ShellSettings::setRecentItemsCount(int n) { put(QStringLiteral("MenuBar/recentItems"), std::clamp(n, 0, 50)); }

QString ShellSettings::appearance() const
{
    const QString m = m_s.value(QStringLiteral("Appearance/mode"), QStringLiteral("dark")).toString();
    return m == u"light" || m == u"auto" ? m : QStringLiteral("dark");
}

void ShellSettings::setAppearance(const QString &mode)
{
    put(QStringLiteral("Appearance/mode"), mode == u"light" || mode == u"auto" ? mode : QStringLiteral("dark"));
}

// the names in the file are read by every app (shelfkit/src/scrollcore.cpp)
QString ShellSettings::scrollBars() const
{
    const QString v = m_s.value(QStringLiteral("Scroll/bars")).toString();
    return v == u"scrolling" || v == u"always" ? v : QStringLiteral("auto");
}

void ShellSettings::setScrollBars(const QString &when)
{
    put(QStringLiteral("Scroll/bars"), when == u"scrolling" || when == u"always" ? when : QStringLiteral("auto"));
}

QString ShellSettings::appsView() const
{
    return m_s.value(QStringLiteral("Apps/view")).toString() == u"list" ? QStringLiteral("list") : QStringLiteral("grid");
}

void ShellSettings::setAppsView(const QString &view)
{
    put(QStringLiteral("Apps/view"), view == u"list" ? view : QStringLiteral("grid"));
}

QString ShellSettings::scrollClick() const
{
    return m_s.value(QStringLiteral("Scroll/click")).toString() == u"spot" ? QStringLiteral("spot") : QStringLiteral("page");
}

void ShellSettings::setScrollClick(const QString &what)
{
    put(QStringLiteral("Scroll/click"), what == u"spot" ? what : QStringLiteral("page"));
}

static const QStringList &iconStyles()
{
    static const QStringList names{QStringLiteral("dark-auto"), QStringLiteral("dark-always"), QStringLiteral("clear-light"), QStringLiteral("clear-dark"),
                                   QStringLiteral("clear-auto"), QStringLiteral("tinted-light"), QStringLiteral("tinted-dark"), QStringLiteral("tinted-auto")};
    return names;
}

QString ShellSettings::iconStyle() const
{
    const QString s = m_s.value(QStringLiteral("Appearance/iconStyle"), QStringLiteral("default")).toString();
    return iconStyles().contains(s) ? s : QStringLiteral("default");
}

QString ShellSettings::iconMode() const
{
    const QString mode = iconStyle().section(u'-', 1);
    return mode == u"always" ? QStringLiteral("dark") : mode.isEmpty() ? QStringLiteral("light") : mode;
}

QString ShellSettings::iconSet() const { return m_s.value(QStringLiteral("Appearance/iconSet")).toString(); }
void ShellSettings::setIconSet(const QString &theme) { put(QStringLiteral("Appearance/iconSet"), theme.contains(u'/') || theme.startsWith(u'.') ? QString() : theme); }

void ShellSettings::setIconStyle(const QString &style)
{
    put(QStringLiteral("Appearance/iconStyle"),
        iconStyles().contains(style) ? style : QStringLiteral("default"));
}

static const QStringList &accentNames()
{
    // the 9 Tokens.accentPresets keys (thisMac = Golden Gate's wallpaper-derived colour), plus macOS's default
    // "Multicolor"
    static const QStringList names{QStringLiteral("multicolor"), QStringLiteral("blue"), QStringLiteral("purple"),
                                   QStringLiteral("pink"), QStringLiteral("red"), QStringLiteral("orange"),
                                   QStringLiteral("yellow"), QStringLiteral("green"), QStringLiteral("graphite"),
                                   QStringLiteral("thisMac")};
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

static QString presetOrNone(const QString &name)
{
    return name != u"multicolor" && accentNames().contains(name) ? name : QString();
}
QString ShellSettings::highlightColor() const { return presetOrNone(m_s.value(QStringLiteral("Appearance/highlight")).toString()); }
void ShellSettings::setHighlightColor(const QString &name) { put(QStringLiteral("Appearance/highlight"), presetOrNone(name)); }
QString ShellSettings::folderColor() const { return presetOrNone(m_s.value(QStringLiteral("Appearance/folderColor")).toString()); }
void ShellSettings::setFolderColor(const QString &name) { put(QStringLiteral("Appearance/folderColor"), presetOrNone(name)); }

// the default is no key at all: a file from before is the same file again
QString ShellSettings::font() const { return m_s.value(QStringLiteral("Appearance/font")).toString(); }
void ShellSettings::setFont(const QString &family) { put(QStringLiteral("Appearance/font"), family.isEmpty() ? QVariant() : family); }
QString ShellSettings::fontFixed() const { return m_s.value(QStringLiteral("Appearance/fontFixed")).toString(); }
void ShellSettings::setFontFixed(const QString &family) { put(QStringLiteral("Appearance/fontFixed"), family.isEmpty() ? QVariant() : family); }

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

bool ShellSettings::wallpaperOnAllSpaces() const { return m_s.value(QStringLiteral("Desktop/wallpaperOnAllSpaces"), true).toBool(); }
void ShellSettings::setWallpaperOnAllSpaces(bool on) { put(QStringLiteral("Desktop/wallpaperOnAllSpaces"), on); }
QVariantMap ShellSettings::spaceWallpapers() const
{
    QVariantMap out;
    const QStringList list = m_s.value(QStringLiteral("Desktop/spaceWallpapers")).toStringList();   // "<id>=<name>"
    for (const QString &e : list)
        if (const qsizetype at = e.indexOf(u'='); at > 0)
            out.insert(e.left(at), e.mid(at + 1));
    return out;
}
void ShellSettings::setSpaceWallpaper(const QString &space, const QString &name)
{
    QVariantMap all = spaceWallpapers();
    if (space.isEmpty() || space.contains(u'=') || all.value(space).toString() == name)
        return;
    if (name.isEmpty())
        all.remove(space);
    else
        all.insert(space, name);
    QStringList list;
    for (auto it = all.cbegin(); it != all.cend(); ++it)
        list << it.key() + u'=' + it.value().toString();
    put(QStringLiteral("Desktop/spaceWallpapers"), list);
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

int ShellSettings::engineFps() const { return std::clamp(m_s.value(QStringLiteral("Desktop/engineFps"), 30).toInt(), 10, 240); }
void ShellSettings::setEngineFps(int fps) { put(QStringLiteral("Desktop/engineFps"), std::clamp(fps, 10, 240)); }
bool ShellSettings::engineSound() const { return m_s.value(QStringLiteral("Desktop/engineSound"), false).toBool(); }
void ShellSettings::setEngineSound(bool on) { put(QStringLiteral("Desktop/engineSound"), on); }
bool ShellSettings::engineReacts() const { return m_s.value(QStringLiteral("Desktop/engineReacts"), false).toBool(); }
void ShellSettings::setEngineReacts(bool on) { put(QStringLiteral("Desktop/engineReacts"), on); }

QString ShellSettings::clickWallpaperReveal() const
{
    return m_s.value(QStringLiteral("Desktop/clickWallpaperReveal")).toString() == u"always" ? QStringLiteral("always")
                                                                                             : QStringLiteral("stage");
}

void ShellSettings::setClickWallpaperReveal(const QString &v)
{
    put(QStringLiteral("Desktop/clickWallpaperReveal"), v == u"always" ? v : QStringLiteral("stage"));
}

static const QStringList kHotCornerKeys = {QStringLiteral("topLeft"), QStringLiteral("topRight"),
                                           QStringLiteral("bottomLeft"), QStringLiteral("bottomRight")};
static const QStringList kHotCornerActions = {QStringLiteral("mission-control"), QStringLiteral("app-windows"),
                                              QStringLiteral("desktop"), QStringLiteral("notification-center"),
                                              QStringLiteral("apps"), QStringLiteral("screen-saver"), QStringLiteral("lock")};

QVariantMap ShellSettings::hotCorners() const
{
    QVariantMap out;
    for (const QString &k : kHotCornerKeys) {
        const QString a = m_s.value(QStringLiteral("HotCorners/") + k).toString();
        out.insert(k, kHotCornerActions.contains(a) ? a : QString());
    }
    return out;
}

void ShellSettings::setHotCorner(const QString &corner, const QString &action)
{
    if (!kHotCornerKeys.contains(corner))
        return;
    put(QStringLiteral("HotCorners/") + corner, kHotCornerActions.contains(action) ? action : QString());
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

// Off until the owner turns it on: it plays inside the lock screen
bool ShellSettings::screenSaverEnabled() const { return m_s.value(QStringLiteral("ScreenSaver/enabled"), false).toBool(); }
void ShellSettings::setScreenSaverEnabled(bool on) { put(QStringLiteral("ScreenSaver/enabled"), on); }
bool ShellSettings::screenSaverClock() const { return m_s.value(QStringLiteral("ScreenSaver/clock"), true).toBool(); }
void ShellSettings::setScreenSaverClock(bool on) { put(QStringLiteral("ScreenSaver/clock"), on); }
QString ShellSettings::screenSaverDisplays() const
{
    return m_s.value(QStringLiteral("ScreenSaver/displays")).toString() == u"main" ? QStringLiteral("main") : QStringLiteral("all");
}
void ShellSettings::setScreenSaverDisplays(const QString &which)
{
    put(QStringLiteral("ScreenSaver/displays"), which == u"main" ? which : QStringLiteral("all"));
}
QString ShellSettings::screenSaverWallpaper() const
{
    const QString w = m_s.value(QStringLiteral("ScreenSaver/wallpaper")).toString();
    return w.contains(u'/') ? QString() : w;
}
void ShellSettings::setScreenSaverWallpaper(const QString &name)
{
    if (!name.contains(u'/'))
        put(QStringLiteral("ScreenSaver/wallpaper"), name);
}
QString ShellSettings::screenSaverVariant() const
{
    const QString v = m_s.value(QStringLiteral("ScreenSaver/variant")).toString();
    return v == u"light" || v == u"dark" || v == u"time" ? v : QStringLiteral("desktop");
}
void ShellSettings::setScreenSaverVariant(const QString &v)
{
    put(QStringLiteral("ScreenSaver/variant"), v == u"light" || v == u"dark" || v == u"time" ? v : QStringLiteral("desktop"));
}

// ---------------------------------------------------------------- Accessibility, Focus, Menu Bar, Spotlight
bool ShellSettings::reduceMotion() const { return m_s.value(QStringLiteral("Accessibility/reduceMotion"), false).toBool(); }
void ShellSettings::setReduceMotion(bool on) { put(QStringLiteral("Accessibility/reduceMotion"), on); }
bool ShellSettings::voiceOver() const { return m_s.value(QStringLiteral("Accessibility/voiceOver"), false).toBool(); }
void ShellSettings::setVoiceOver(bool on) { put(QStringLiteral("Accessibility/voiceOver"), on); }
bool ShellSettings::speakSelection() const { return m_s.value(QStringLiteral("Accessibility/speakSelection"), false).toBool(); }
void ShellSettings::setSpeakSelection(bool on) { put(QStringLiteral("Accessibility/speakSelection"), on); }
int ShellSettings::speechRate() const { return std::clamp(m_s.value(QStringLiteral("Accessibility/speechRate"), 0).toInt(), -100, 100); }
void ShellSettings::setSpeechRate(int rate) { put(QStringLiteral("Accessibility/speechRate"), std::clamp(rate, -100, 100)); }
bool ShellSettings::hoverText() const { return m_s.value(QStringLiteral("Accessibility/hoverText"), false).toBool(); }
void ShellSettings::setHoverText(bool on) { put(QStringLiteral("Accessibility/hoverText"), on); }
int ShellSettings::hoverTextSize() const { return std::clamp(m_s.value(QStringLiteral("Accessibility/hoverTextSize"), 32).toInt(), 20, 96); }
void ShellSettings::setHoverTextSize(int pt) { put(QStringLiteral("Accessibility/hoverTextSize"), std::clamp(pt, 20, 96)); }
bool ShellSettings::autoPlayImages() const { return m_s.value(QStringLiteral("Accessibility/autoPlayImages"), true).toBool(); }
void ShellSettings::setAutoPlayImages(bool on) { put(QStringLiteral("Accessibility/autoPlayImages"), on); }
bool ShellSettings::reduceTransparency() const { return m_s.value(QStringLiteral("Accessibility/reduceTransparency"), false).toBool(); }
void ShellSettings::setReduceTransparency(bool on) { put(QStringLiteral("Accessibility/reduceTransparency"), on); }
bool ShellSettings::onlyPresent() const { return m_s.value(QStringLiteral("State/onlyPresent"), false).toBool(); }
bool ShellSettings::flatGlass() const { return m_s.value(QStringLiteral("State/flatGlass"), false).toBool(); }
void ShellSettings::setFlatGlass(bool on)
{
    if (on != flatGlass())   // on most computers the key never appears
        put(QStringLiteral("State/flatGlass"), on);
}
bool ShellSettings::differentiateWithoutColor() const { return m_s.value(QStringLiteral("Accessibility/differentiateWithoutColor"), false).toBool(); }
void ShellSettings::setDifferentiateWithoutColor(bool on) { put(QStringLiteral("Accessibility/differentiateWithoutColor"), on); }
bool ShellSettings::increaseContrast() const { return m_s.value(QStringLiteral("Accessibility/increaseContrast"), false).toBool(); }
void ShellSettings::setIncreaseContrast(bool on) { put(QStringLiteral("Accessibility/increaseContrast"), on); }

static const QString kDnd = QStringLiteral("dnd");
static QString focusKey(const QString &id, const char *option) { return QStringLiteral("FocusModes/%1/%2").arg(id, QLatin1String(option)); }
// where a mode keeps its allowed apps / the end of the scheduled stretch it was turned off in
static QString focusAppsKey(const QString &id) { return id == kDnd ? QStringLiteral("Focus/allowedApps") : focusKey(id, "apps"); }
static QString focusSkipKey(const QString &id) { return id == kDnd ? QStringLiteral("Focus/skipUntil") : focusKey(id, "skipUntil"); }

bool ShellSettings::doNotDisturb() const { return m_s.value(QStringLiteral("Focus/doNotDisturb"), false).toBool(); }
void ShellSettings::setDoNotDisturb(bool on)
{
    if (on)
        setActiveFocus(kDnd);
    else
        put(QStringLiteral("Focus/doNotDisturb"), false);
}
bool ShellSettings::focusScheduleEnabled() const { return m_s.value(QStringLiteral("Focus/scheduleEnabled"), false).toBool(); }
void ShellSettings::setFocusScheduleEnabled(bool on) { putAll({{QStringLiteral("Focus/scheduleEnabled"), on}, {focusSkipKey(kDnd), {}}}); }

static bool validHhMm(const QString &s) { return s.size() == 5 && QTime::fromString(s, QStringLiteral("HH:mm")).isValid(); }

QString ShellSettings::focusScheduleFrom() const
{
    const QString v = m_s.value(QStringLiteral("Focus/scheduleFrom")).toString();
    return validHhMm(v) ? v : QStringLiteral("22:00");
}

void ShellSettings::setFocusScheduleFrom(const QString &hhmm)
{
    if (validHhMm(hhmm))
        put(QStringLiteral("Focus/scheduleFrom"), hhmm);
}

QString ShellSettings::focusScheduleTo() const
{
    const QString v = m_s.value(QStringLiteral("Focus/scheduleTo")).toString();
    return validHhMm(v) ? v : QStringLiteral("07:00");
}

void ShellSettings::setFocusScheduleTo(const QString &hhmm)
{
    if (validHhMm(hhmm))
        put(QStringLiteral("Focus/scheduleTo"), hhmm);
}

bool ShellSettings::inSchedule(const QString &from, const QString &to, QTime time)
{
    const QTime f = QTime::fromString(from, QStringLiteral("HH:mm")), t = QTime::fromString(to, QStringLiteral("HH:mm"));
    if (!f.isValid() || !t.isValid() || f == t)
        return false;
    return f < t ? (time >= f && time < t) : (time >= f || time < t);
}

bool ShellSettings::doNotDisturbActive() const { return activeFocusId() == kDnd; }

QDateTime ShellSettings::scheduleEnd(const QString &from, const QString &to, const QString &days, const QDateTime &now)
{
    if (!inSchedule(from, to, now.time()))
        return {};
    const QTime f = QTime::fromString(from, QStringLiteral("HH:mm")), t = QTime::fromString(to, QStringLiteral("HH:mm"));
    const bool wraps = f > t;
    const QDate started = wraps && now.time() < t ? now.date().addDays(-1) : now.date();
    if (!days.isEmpty() && !days.contains(QString::number(started.dayOfWeek())))
        return {};
    return QDateTime(wraps ? started.addDays(1) : started, t);
}

QStringList ShellSettings::focusIds() const
{
    QStringList ids = m_s.childGroups(QStringLiteral("FocusModes"));
    std::sort(ids.begin(), ids.end(), [this](const QString &a, const QString &b) {   // in the order they were added
        const int x = m_s.value(focusKey(a, "order")).toInt(), y = m_s.value(focusKey(b, "order")).toInt();
        return x != y ? x < y : a < b;
    });
    return ids;
}

QVariantMap ShellSettings::focusMode(const QString &id) const
{
    if (id.isEmpty() || (id != kDnd && !m_s.contains(focusKey(id, "name"))))
        return {};
    QVariantList apps;
    const QStringList entries = m_s.value(focusAppsKey(id)).toStringList();
    for (const QString &e : entries)
        if (!e.isEmpty())
            apps << QVariantMap{{QStringLiteral("key"), e.section(u'|', 0, 0)}, {QStringLiteral("name"), e.section(u'|', 1)}};
    QVariantMap m{{QStringLiteral("id"), id}, {QStringLiteral("apps"), apps}};
    const auto set = [&m](const char *k, const QVariant &v) { m.insert(QLatin1String(k), v); };
    if (id == kDnd) {
        set("name", tr("Do Not Disturb"));
        set("icon", QStringLiteral("moon.fill"));
        set("color", QStringLiteral("indigo"));
        set("scheduleEnabled", focusScheduleEnabled());
        set("from", focusScheduleFrom());
        set("to", focusScheduleTo());
        set("days", QStringLiteral("1234567"));
        return m;
    }
    const auto text = [this, &id](const char *k, const char *fallback) {
        const QString v = m_s.value(focusKey(id, k)).toString();
        return v.isEmpty() ? QString::fromLatin1(fallback) : v;
    };
    const QString from = text("from", "09:00"), to = text("to", "17:00");
    set("name", text("name", "Focus"));
    set("icon", text("icon", "star"));
    set("color", text("color", "blue"));
    set("scheduleEnabled", m_s.value(focusKey(id, "scheduleEnabled"), false).toBool());
    set("from", validHhMm(from) ? from : QStringLiteral("09:00"));
    set("to", validHhMm(to) ? to : QStringLiteral("17:00"));
    set("days", text("days", "1234567"));
    return m;
}

QVariantList ShellSettings::focusModes() const
{
    QVariantList out;
    const QStringList ids = focusIds();
    for (const QString &id : ids)
        if (const QVariantMap m = focusMode(id); !m.isEmpty())
            out << m;
    return out;
}

bool ShellSettings::anyFocusSchedule() const
{
    if (focusScheduleEnabled())
        return true;
    const QStringList ids = focusIds();
    return std::any_of(ids.cbegin(), ids.cend(), [this](const QString &id) { return m_s.value(focusKey(id, "scheduleEnabled")).toBool(); });
}

static QDateTime runningUntil(const QVariantMap &mode, const QDateTime &now)
{
    if (!mode.value(QStringLiteral("scheduleEnabled")).toBool())
        return {};
    return ShellSettings::scheduleEnd(mode.value(QStringLiteral("from")).toString(), mode.value(QStringLiteral("to")).toString(),
                                      mode.value(QStringLiteral("days")).toString(), now);
}

QString ShellSettings::focusAt(const QDateTime &now) const
{
    const QString manual = m_s.value(QStringLiteral("Focus/active")).toString();
    if (!manual.isEmpty() && !focusMode(manual).isEmpty())
        return manual;
    if (doNotDisturb())
        return kDnd;
    const QStringList ids = focusIds() << kDnd;
    for (const QString &id : ids) {
        if (!runningUntil(focusMode(id), now).isValid())
            continue;
        const QDateTime skip = QDateTime::fromString(m_s.value(focusSkipKey(id)).toString(), Qt::ISODate);
        if (!skip.isValid() || now >= skip)
            return id;
    }
    return {};
}

QStringList ShellSettings::focusAllowedApps() const
{
    QStringList out;
    const QVariantList apps = activeFocus().value(QStringLiteral("apps")).toList();
    for (const QVariant &a : apps)
        out << a.toMap().value(QStringLiteral("key")).toString() << a.toMap().value(QStringLiteral("name")).toString();
    out.removeAll(QString());
    return out;
}

void ShellSettings::setActiveFocus(const QString &id)
{
    if (!id.isEmpty() && focusMode(id).isEmpty())
        return;
    QVariantMap v{{QStringLiteral("Focus/doNotDisturb"), id == kDnd},
                  {QStringLiteral("Focus/active"), id.isEmpty() || id == kDnd ? QVariant() : QVariant(id)}};
    const QDateTime now = QDateTime::currentDateTime();
    const QStringList ids = focusIds() << kDnd;
    for (const QString &m : ids)   // off, or another one: the schedules running now don't bring theirs back
        if (const QDateTime end = runningUntil(focusMode(m), now); end.isValid() && m != id)
            v.insert(focusSkipKey(m), end.toString(Qt::ISODate));
    putAll(v);
}

static QString cleanFocusName(const QString &name)
{
    return name.simplified().left(40);
}

QString ShellSettings::addFocus(const QString &rawName, const QString &icon, const QString &color)
{
    const QString name = cleanFocusName(rawName);
    if (name.isEmpty())
        return {};
    QString base;
    for (const QChar c : name.toLower())
        base += (c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9') ? c : u'-';
    while (base.startsWith(u'-'))
        base.remove(0, 1);
    if (base.isEmpty() || base == kDnd)
        base = QStringLiteral("focus");
    const QStringList ids = focusIds();
    QString id = base;
    for (int i = 2; ids.contains(id); ++i)
        id = QStringLiteral("%1-%2").arg(base).arg(i);
    int order = 0;
    for (const QString &o : ids)
        order = std::max(order, m_s.value(focusKey(o, "order")).toInt());
    putAll({{focusKey(id, "name"), name}, {focusKey(id, "icon"), icon}, {focusKey(id, "color"), color}, {focusKey(id, "order"), order + 1}});
    return id;
}

void ShellSettings::setFocusOption(const QString &id, const QString &option, const QVariant &value)
{
    if (id == kDnd || focusMode(id).isEmpty())
        return;
    QVariant v = value.toString();
    if (option == u"name")
        v = cleanFocusName(value.toString());
    else if (option == u"scheduleEnabled")
        v = value.toBool();
    else if (option == u"days") {
        QString days;
        for (char d = '1'; d <= '7'; ++d)
            if (value.toString().contains(QLatin1Char(d)))
                days += QLatin1Char(d);
        v = days;
    } else if (option == u"from" || option == u"to") {
        if (!validHhMm(value.toString()))
            return;
    } else if (option != u"icon" && option != u"color") {
        return;
    }
    if (v.toString().isEmpty())
        return;
    QVariantMap m{{focusKey(id, option.toLatin1().constData()), v}};
    if (option == u"scheduleEnabled" || option == u"from" || option == u"to" || option == u"days")
        m.insert(focusSkipKey(id), {});   // a changed schedule applies from now on
    putAll(m);
}

void ShellSettings::removeFocus(const QString &id)
{
    if (id.isEmpty() || id == kDnd)
        return;
    QVariantMap v{{QStringLiteral("FocusModes/") + id, {}}};
    if (m_s.value(QStringLiteral("Focus/active")).toString() == id)
        v.insert(QStringLiteral("Focus/active"), {});
    putAll(v);
}

void ShellSettings::setFocusApp(const QString &id, const QString &rawKey, const QString &name, bool allowed)
{
    const QString key = notificationAppKey(rawKey).remove(u'|');
    if (key.isEmpty() || focusMode(id).isEmpty())
        return;
    QStringList l = m_s.value(focusAppsKey(id)).toStringList();
    l.removeIf([&key](const QString &e) { return e.isEmpty() || e.section(u'|', 0, 0) == key; });
    if (allowed)
        l << key + u'|' + name.simplified().left(120);
    putAll({{focusAppsKey(id), l.isEmpty() ? QVariant() : QVariant(l)}});
}

void ShellSettings::putList(const QString &key, const QString &id, bool remove)
{
    QStringList l = m_s.value(key).toStringList();
    l.removeAll(QString());
    if (remove)
        l.removeAll(id);
    else if (!id.isEmpty() && !l.contains(id))
        l << id;
    put(key, l);
}

QStringList ShellSettings::menuBarHidden() const
{
    QStringList l = m_s.value(QStringLiteral("MenuBar/hidden")).toStringList();
    l.removeAll(QString());
    return l;
}

void ShellSettings::setMenuBarShown(const QString &id, bool shown) { putList(QStringLiteral("MenuBar/hidden"), id, shown); }

QStringList ShellSettings::menuBarOrder() const
{
    QStringList l = m_s.value(QStringLiteral("MenuBar/order")).toStringList();
    l.removeAll(QString());
    return l;
}

void ShellSettings::setMenuBarOrder(const QStringList &ids) { put(QStringLiteral("MenuBar/order"), ids); }

bool ShellSettings::controlGallerySuggestions() const
{
    return m_s.value(QStringLiteral("ControlCenter/gallerySuggestions"), true).toBool();
}

void ShellSettings::setControlGallerySuggestions(bool on) { put(QStringLiteral("ControlCenter/gallerySuggestions"), on); }

QStringList ShellSettings::spotlightDisabled() const
{
    QStringList l = m_s.value(QStringLiteral("Spotlight/disabled")).toStringList();
    l.removeAll(QString());
    return l;
}

void ShellSettings::setSpotlightResultsShown(const QString &id, bool shown) { putList(QStringLiteral("Spotlight/disabled"), id, shown); }

// ---------------------------------------------------------------- Sound
QStringList ShellSettings::alertSounds()
{
    // without an imported pack the packages' own, if they brought them (tools/placeholders.py)
    static const bool own = QFileInfo::exists(ownArtDir() + QStringLiteral("/sounds/chime.wav"))
        && !QFileInfo::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/sounds/shelf/stereo/shelf-basso.oga"));
    if (own)
        return {QStringLiteral("chime"), QStringLiteral("drop"), QStringLiteral("knock"), QStringLiteral("marimba"),
                QStringLiteral("pluck"), QStringLiteral("pulse"), QStringLiteral("ripple"), QStringLiteral("wood")};
    return {QStringLiteral("basso"), QStringLiteral("blow"), QStringLiteral("bottle"), QStringLiteral("frog"),
            QStringLiteral("funk"), QStringLiteral("glass"), QStringLiteral("hero"), QStringLiteral("morse"),
            QStringLiteral("ping"), QStringLiteral("pop"), QStringLiteral("purr"), QStringLiteral("sosumi"),
            QStringLiteral("submarine"), QStringLiteral("tink")};
}

QString ShellSettings::alertSound() const
{
    const QString v = m_s.value(QStringLiteral("Sound/alertSound")).toString();
    return alertSounds().contains(v) ? v : QString();
}

void ShellSettings::setAlertSound(const QString &id) { put(QStringLiteral("Sound/alertSound"), alertSounds().contains(id) ? id : QString()); }

qreal ShellSettings::alertVolume() const
{
    bool ok = false;
    const qreal v = m_s.value(QStringLiteral("Sound/alertVolume")).toReal(&ok);
    return ok ? std::clamp(v, 0.0, 1.0) : 1.0;
}

void ShellSettings::setAlertVolume(qreal v) { put(QStringLiteral("Sound/alertVolume"), std::round(std::clamp(v, 0.0, 1.0) * 100) / 100); }

QString ShellSettings::soundEffectsDevice() const { return m_s.value(QStringLiteral("Sound/effectsDevice")).toString(); }

void ShellSettings::setSoundEffectsDevice(const QString &sink)
{
    // a sink name is a plain token (alsa_output.pci-0000_07_00.6.analog-stereo); never an option or a path
    const bool sane = !sink.startsWith(u'-') && !sink.contains(u'/') && !sink.contains(u' ');
    put(QStringLiteral("Sound/effectsDevice"), sane ? sink : QString());
}

bool ShellSettings::startupSound() const { return m_s.value(QStringLiteral("Sound/startupSound"), false).toBool(); }
void ShellSettings::setStartupSound(bool on) { put(QStringLiteral("Sound/startupSound"), on); }
bool ShellSettings::uiSounds() const { return m_s.value(QStringLiteral("Sound/uiSounds"), true).toBool(); }
void ShellSettings::setUiSounds(bool on) { put(QStringLiteral("Sound/uiSounds"), on); }
// on by default: the shell has always ticked on volume keys (macOS ships it off)
bool ShellSettings::volumeFeedback() const { return m_s.value(QStringLiteral("Sound/volumeFeedback"), true).toBool(); }
void ShellSettings::setVolumeFeedback(bool on) { put(QStringLiteral("Sound/volumeFeedback"), on); }

QVariantMap ShellSettings::soundPlan(const QString &id) const
{
    QVariantMap plan{{QStringLiteral("play"), true}, {QStringLiteral("id"), id}, {QStringLiteral("volume"), alertVolume()},
                     {QStringLiteral("device"), soundEffectsDevice()}};
    if (id == u"notification" || id == u"alert") {
        if (!alertSound().isEmpty())
            plan[QStringLiteral("id")] = alertSound();
    } else if (id.startsWith(u'/')) {
        // an app's own sound-file: alert volume and device still apply
    } else if (id == u"volume-tick") {
        plan[QStringLiteral("play")] = volumeFeedback();
        plan[QStringLiteral("volume")] = 1.0;   // feedback plays at the new output volume itself
    } else if (id == u"login") {
        plan[QStringLiteral("play")] = startupSound();
        plan[QStringLiteral("volume")] = 1.0;
    } else {
        plan[QStringLiteral("play")] = uiSounds();
    }
    if (plan.value(QStringLiteral("volume")).toReal() <= 0)
        plan[QStringLiteral("play")] = false;
    return plan;
}

QStringList ShellSettings::playerArguments(const QString &player, const QString &file, qreal volume, const QString &device)
{
    volume = std::clamp(volume, 0.0, 1.0);
    QStringList args;
    if (player == u"paplay") {
        args << QStringLiteral("--volume=%1").arg(int(std::lround(volume * 65536)));
        if (!device.isEmpty())
            args << QStringLiteral("--device=") + device;
    } else {   // pw-play / pw-cat
        args << QStringLiteral("--volume=%1").arg(volume, 0, 'f', 2);
        if (!device.isEmpty())
            args << QStringLiteral("--target=") + device;
    }
    args << file;
    return args;
}

// ---------------------------------------------------------------- Dock
bool ShellSettings::desktopItems() const { return m_s.value(QStringLiteral("Desktop/showItems"), true).toBool(); }
void ShellSettings::setDesktopItems(bool on) { put(QStringLiteral("Desktop/showItems"), on); }
bool ShellSettings::dockIndicators() const { return m_s.value(QStringLiteral("Dock/indicators"), true).toBool(); }
void ShellSettings::setDockIndicators(bool on) { put(QStringLiteral("Dock/indicators"), on); }
bool ShellSettings::dockLaunchAnimation() const { return m_s.value(QStringLiteral("Dock/launchAnimation"), true).toBool(); }
void ShellSettings::setDockLaunchAnimation(bool on) { put(QStringLiteral("Dock/launchAnimation"), on); }
QString ShellSettings::dockPosition() const
{
    const QString v = m_s.value(QStringLiteral("Dock/position")).toString();
    return v == u"left" || v == u"right" ? v : QStringLiteral("bottom");
}
void ShellSettings::setDockPosition(const QString &edge)
{
    if (edge == u"left" || edge == u"right" || edge == u"bottom")
        put(QStringLiteral("Dock/position"), edge);
}
bool ShellSettings::dockAutohide() const { return m_s.value(QStringLiteral("Dock/autohide"), false).toBool(); }
void ShellSettings::setDockAutohide(bool on) { put(QStringLiteral("Dock/autohide"), on); }
bool ShellSettings::dockMinimizeToApp() const { return m_s.value(QStringLiteral("Dock/minimizeToApp"), false).toBool(); }
void ShellSettings::setDockMinimizeToApp(bool on) { put(QStringLiteral("Dock/minimizeToApp"), on); }
bool ShellSettings::dockShowRecents() const { return m_s.value(QStringLiteral("Dock/showRecents"), true).toBool(); }
void ShellSettings::setDockShowRecents(bool on) { put(QStringLiteral("Dock/showRecents"), on); }
QStringList ShellSettings::dockRecents() const { return m_s.value(QStringLiteral("Dock/recents")).toStringList(); }
void ShellSettings::setDockRecents(const QStringList &ids)
{
    if (ids == dockRecents() && m_s.contains(QStringLiteral("Dock/recents")))
        return;
    put(QStringLiteral("Dock/recents"), ids);
}

// ---------------------------------------------------------------- Notifications
QString ShellSettings::notificationPreviews() const
{
    const QString v = m_s.value(QStringLiteral("Notifications/previews"), QStringLiteral("unlocked")).toString();
    return v == u"always" || v == u"never" ? v : QStringLiteral("unlocked");
}

void ShellSettings::setNotificationPreviews(const QString &mode)
{
    put(QStringLiteral("Notifications/previews"), mode == u"always" || mode == u"never" ? mode : QStringLiteral("unlocked"));
}

bool ShellSettings::notificationsWhenLocked() const
{
    return m_s.value(QStringLiteral("Notifications/whenLocked"), true).toBool();
}

void ShellSettings::setNotificationsWhenLocked(bool on)
{
    put(QStringLiteral("Notifications/whenLocked"), on);
}

bool ShellSettings::notificationsWhenAsleep() const { return m_s.value(QStringLiteral("Notifications/whenAsleep"), false).toBool(); }
void ShellSettings::setNotificationsWhenAsleep(bool on) { put(QStringLiteral("Notifications/whenAsleep"), on); }
bool ShellSettings::notificationsWhenSharing() const { return m_s.value(QStringLiteral("Notifications/whenSharing"), true).toBool(); }
void ShellSettings::setNotificationsWhenSharing(bool on) { put(QStringLiteral("Notifications/whenSharing"), on); }

QString ShellSettings::notificationAppKey(const QString &raw)
{
    QString k = raw.trimmed();
    if (k.endsWith(QStringLiteral(".desktop")))
        k.chop(8);
    for (QChar &c : k)
        if (c == u'/' || c == u'\\' || c == u'=' || c == u'[' || c == u']' || c.isSpace())
            c = u'_';
    return k.left(120);
}

static const QStringList &appOptions()
{
    static const QStringList o{QStringLiteral("allow"), QStringLiteral("style"), QStringLiteral("sound"),
                               QStringLiteral("center"), QStringLiteral("previews"), QStringLiteral("badges")};
    return o;
}

QVariantMap ShellSettings::notificationPolicy(const QString &rawKey) const
{
    const QString base = QStringLiteral("NotificationApps/") + notificationAppKey(rawKey) + u'/';
    auto boolean = [&](const char *opt) {
        const QVariant v = m_s.value(base + QLatin1String(opt), true);
        return v.toString() != u"false" && v.toString() != u"0";   // INI booleans can arrive as strings
    };
    QString style = m_s.value(base + QStringLiteral("style"), QStringLiteral("banners")).toString();
    if (style != u"alerts" && style != u"none")
        style = QStringLiteral("banners");
    return {{QStringLiteral("allow"), boolean("allow")}, {QStringLiteral("style"), style},
            {QStringLiteral("sound"), boolean("sound")}, {QStringLiteral("center"), boolean("center")},
            {QStringLiteral("previews"), boolean("previews")}, {QStringLiteral("badges"), boolean("badges")}};
}

QString ShellSettings::musicService() const
{
    const QString s = m_s.value(QStringLiteral("Music/service")).toString();
    return MusicService::kAll.contains(s) ? s : QStringLiteral("youtube");
}

bool ShellSettings::musicServiceOpen() const { return m_s.value(QStringLiteral("Music/service")).toString() == u"ask"; }

void ShellSettings::setMusicService(const QString &service)
{
    if (!MusicService::kAll.contains(service))
        return;
    const bool before = !musicServiceOpen() && musicService() != u"none";   // there was a Music, where he wanted it
    if (service != musicService() || musicServiceOpen())
        put(QStringLiteral("Music/service"), service);
    // "none" leaves the pin where it is (the Dock shows no app that isn't there), so Music comes back to its old place
    if (!before && service != u"none" && !isPinned(MusicService::kApp))
        pin(MusicService::kApp, int(dockPins().indexOf(QStringLiteral("org.shelf.appstore"))));
}

bool ShellSettings::songBanners() const { return m_s.value(QStringLiteral("Music/songBanners"), false).toBool(); }
void ShellSettings::setSongBanners(bool on) { put(QStringLiteral("Music/songBanners"), on); }

QString ShellSettings::miniPlayerPlace() const { return m_s.value(QStringLiteral("Music/miniPlayer")).toString(); }
void ShellSettings::setMiniPlayerPlace(const QString &place) { put(QStringLiteral("Music/miniPlayer"), place); }

QVariantList ShellSettings::notificationApps() const
{
    QVariantList out;
    const QStringList keys = m_s.childGroups(QStringLiteral("NotificationApps"));
    for (const QString &k : keys) {
        QVariantMap m = notificationPolicy(k);
        m.insert(QStringLiteral("key"), k);
        const QString name = m_s.value(QStringLiteral("NotificationApps/") + k + QStringLiteral("/name")).toString();
        m.insert(QStringLiteral("name"), name.isEmpty() ? k : name);
        m.insert(QStringLiteral("icon"), m_s.value(QStringLiteral("NotificationApps/") + k + QStringLiteral("/icon")).toString());
        out << m;
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("name")).toString().compare(b.toMap().value(QStringLiteral("name")).toString(),
                                                                         Qt::CaseInsensitive) < 0;
    });
    return out;
}

bool ShellSettings::noteNotificationApp(const QString &rawKey, const QString &name, const QString &icon)
{
    const QString k = notificationAppKey(rawKey);
    if (k.isEmpty())
        return false;
    const QString base = QStringLiteral("NotificationApps/") + k + u'/';
    const QString n = name.left(120), i = icon.left(512);
    const bool known = m_s.contains(base + QStringLiteral("name"));
    if (known && m_s.value(base + QStringLiteral("name")).toString() == n
        && (i.isEmpty() || m_s.value(base + QStringLiteral("icon")).toString() == i))
        return false;
    m_s.setValue(base + QStringLiteral("name"), n);
    if (!i.isEmpty() || !known)
        m_s.setValue(base + QStringLiteral("icon"), i);
    m_s.sync();
    m_snapshot = snapshot();
    Q_EMIT notificationAppsChanged();
    Q_EMIT changed();
    return true;
}

void ShellSettings::setNotificationAppOption(const QString &rawKey, const QString &option, const QVariant &value)
{
    const QString k = notificationAppKey(rawKey);
    if (k.isEmpty() || !appOptions().contains(option))
        return;
    QVariant v = value;
    if (option == u"style") {
        const QString st = value.toString();
        v = st == u"alerts" || st == u"none" ? st : QStringLiteral("banners");
    } else {
        v = value.toBool();
    }
    const QString key = QStringLiteral("NotificationApps/") + k + u'/' + option;
    if (m_s.contains(key) && m_s.value(key) == v)
        return;
    m_s.setValue(key, v);
    m_s.sync();
    m_snapshot = snapshot();
    Q_EMIT notificationAppsChanged();
    Q_EMIT changed();
}

void ShellSettings::forgetNotificationApp(const QString &rawKey)
{
    const QString k = notificationAppKey(rawKey);
    if (k.isEmpty())
        return;
    m_s.remove(QStringLiteral("NotificationApps/") + k);
    m_s.sync();
    m_snapshot = snapshot();
    Q_EMIT notificationAppsChanged();
    Q_EMIT changed();
}
