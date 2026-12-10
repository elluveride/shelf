#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>
#include <QTime>
#include <QTimer>
#include <QVariantMap>

// Persistent shell preferences (~/.config/shelf/shell.conf). Small, explicit properties. System Settings
// (shelf-settings) compiles this same class and edits the same file: every write syncs at once, and each instance
// watches the file, so a change made in one process reaches the others live (changed() / dockPinsChanged()).
class ShellSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList dockPins READ dockPins WRITE setDockPins NOTIFY dockPinsChanged)
    Q_PROPERTY(bool dockMagnification READ dockMagnification WRITE setDockMagnification NOTIFY changed)
    // Dock icon size and magnified size in pt; 0 = the token default (Tokens.dockIconSize / dockMagnifiedMax)
    Q_PROPERTY(int dockSize READ dockSize WRITE setDockSize NOTIFY changed)
    Q_PROPERTY(int dockMagnifiedSize READ dockMagnifiedSize WRITE setDockMagnifiedSize NOTIFY changed)
    Q_PROPERTY(bool menuBarBackground READ menuBarBackground WRITE setMenuBarBackground NOTIFY changed)
    Q_PROPERTY(bool batteryPercentage READ batteryPercentage WRITE setBatteryPercentage NOTIFY changed)
    // "dark" (Shelf's default), "light", or "auto" (Light by day, Dark at night; see darkAt)
    Q_PROPERTY(QString appearance READ appearance WRITE setAppearance NOTIFY changed)
    // The appearance in effect right now (resolves "auto")
    Q_PROPERTY(bool darkNow READ darkNow NOTIFY changed)
    // System Settings > Appearance > Icon & widget style, as on macOS 26+: "default" (Apple's default: normal
    // icons in both appearances), "dark-auto" (dark icons when the appearance is Dark), "dark-always"
    Q_PROPERTY(QString iconStyle READ iconStyle WRITE setIconStyle NOTIFY changed)
    // Theme colour: "multicolor" (macOS default: apps choose; Shelf surfaces use blue) or a Tokens.accentPresets key
    Q_PROPERTY(QString accentColor READ accentColor WRITE setAccentColor NOTIFY changed)
    // Liquid Glass slider (0 = clear .. 1 = tinted); -1 = never set (keep Tokens' default)
    Q_PROPERTY(qreal glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY changed)
    // Desktop picture: an asset-pack wallpaper set name (AssetPaths.wallpapers()), and which frame of a dynamic
    // set to show: "auto" (follow the appearance), "light" or "dark"
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY changed)
    Q_PROPERTY(QString wallpaperVariant READ wallpaperVariant WRITE setWallpaperVariant NOTIFY changed)
    Q_PROPERTY(bool lockScreenClockVisible READ lockScreenClockVisible WRITE setLockScreenClockVisible NOTIFY changed)
    Q_PROPERTY(QString lockScreenClockWeight READ lockScreenClockWeight WRITE setLockScreenClockWeight NOTIFY changed)
    Q_PROPERTY(bool lockScreenMessageEnabled READ lockScreenMessageEnabled WRITE setLockScreenMessageEnabled NOTIFY changed)
    Q_PROPERTY(QString lockScreenMessage READ lockScreenMessage WRITE setLockScreenMessage NOTIFY changed)
    // Settings > Accessibility > Display / Motion: bound to Tokens.reduceMotion / reduceTransparency /
    // increaseContrast by the shell and every Shelf QML app (Increase contrast also implies reduced transparency)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY changed)
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency WRITE setReduceTransparency NOTIFY changed)
    Q_PROPERTY(bool increaseContrast READ increaseContrast WRITE setIncreaseContrast NOTIFY changed)
    // Settings > Focus: manual Do Not Disturb plus an optional daily schedule ("HH:mm", may wrap midnight).
    // doNotDisturbActive = what the notification server obeys right now.
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY changed)
    Q_PROPERTY(bool focusScheduleEnabled READ focusScheduleEnabled WRITE setFocusScheduleEnabled NOTIFY changed)
    Q_PROPERTY(QString focusScheduleFrom READ focusScheduleFrom WRITE setFocusScheduleFrom NOTIFY changed)
    Q_PROPERTY(QString focusScheduleTo READ focusScheduleTo WRITE setFocusScheduleTo NOTIFY changed)
    Q_PROPERTY(bool doNotDisturbActive READ doNotDisturbActive NOTIFY changed)
    // Settings > Menu Bar > Menu Bar Controls: status items the user unticked (battery, wifi, spotlight, focus, jarvis)
    Q_PROPERTY(QStringList menuBarHidden READ menuBarHidden NOTIFY changed)
    // Settings > Menu Bar: "Show suggestions in Control Gallery"
    Q_PROPERTY(bool controlGallerySuggestions READ controlGallerySuggestions WRITE setControlGallerySuggestions NOTIFY changed)
    // Settings > Spotlight > Results: result kinds switched off (apps, calculator, jarvis)
    Q_PROPERTY(QStringList spotlightDisabled READ spotlightDisabled NOTIFY changed)

public:
    explicit ShellSettings(QObject *parent = nullptr);
    // tests point it at a temp file
    ShellSettings(const QString &file, QObject *parent);
    static ShellSettings *create(QQmlEngine *, QJSEngine *);

    static QStringList defaultPins();
    // Auto appearance: Dark from 19:00 to 07:00 (macOS uses sunset/sunrise; Shelf has no location service)
    static bool darkAt(const QString &mode, QTime time);

    QStringList dockPins() const;
    void setDockPins(const QStringList &pins);
    Q_INVOKABLE void pin(const QString &appId, int index = -1);
    Q_INVOKABLE void unpin(const QString &appId);
    Q_INVOKABLE void movePin(const QString &appId, int toIndex);
    Q_INVOKABLE bool isPinned(const QString &appId) const { return dockPins().contains(appId); }

    bool dockMagnification() const;
    void setDockMagnification(bool on);
    int dockSize() const;
    void setDockSize(int pt);
    int dockMagnifiedSize() const;
    void setDockMagnifiedSize(int pt);
    bool menuBarBackground() const;
    bool batteryPercentage() const;
    void setBatteryPercentage(bool on);
    void setMenuBarBackground(bool on);
    QString appearance() const;
    void setAppearance(const QString &mode);
    bool darkNow() const { return darkAt(appearance(), QTime::currentTime()); }
    QString iconStyle() const;
    void setIconStyle(const QString &style);
    QString accentColor() const;
    void setAccentColor(const QString &name);
    qreal glassOpacity() const;
    void setGlassOpacity(qreal v);
    QString wallpaper() const;
    void setWallpaper(const QString &name);
    QString wallpaperVariant() const;
    void setWallpaperVariant(const QString &v);
    bool lockScreenClockVisible() const;
    void setLockScreenClockVisible(bool visible);
    QString lockScreenClockWeight() const;
    void setLockScreenClockWeight(const QString &weight);
    bool lockScreenMessageEnabled() const;
    void setLockScreenMessageEnabled(bool enabled);
    QString lockScreenMessage() const;
    void setLockScreenMessage(const QString &message);

    bool reduceMotion() const;
    void setReduceMotion(bool on);
    bool reduceTransparency() const;
    void setReduceTransparency(bool on);
    bool increaseContrast() const;
    void setIncreaseContrast(bool on);
    bool doNotDisturb() const;
    void setDoNotDisturb(bool on);
    bool focusScheduleEnabled() const;
    void setFocusScheduleEnabled(bool on);
    QString focusScheduleFrom() const;
    void setFocusScheduleFrom(const QString &hhmm);
    QString focusScheduleTo() const;
    void setFocusScheduleTo(const QString &hhmm);
    bool doNotDisturbActive() const;
    // is `time` inside the daily window [from, to)? Wraps midnight; from == to or a bad time = never
    static bool inSchedule(const QString &from, const QString &to, QTime time);
    QStringList menuBarHidden() const;
    Q_INVOKABLE bool menuBarShows(const QString &id) const { return !menuBarHidden().contains(id); }
    Q_INVOKABLE void setMenuBarShown(const QString &id, bool shown);
    bool controlGallerySuggestions() const;
    void setControlGallerySuggestions(bool on);
    QStringList spotlightDisabled() const;
    Q_INVOKABLE void setSpotlightResultsShown(const QString &id, bool shown);

    // Re-reads the file (another process wrote it); emits changed()/dockPinsChanged() only if something differs.
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void dockPinsChanged();
    void changed();

private:
    void put(const QString &key, const QVariant &value);
    QVariantMap snapshot() const;
    void watch();
    void updateAutoTimer();
    QSettings m_s;
    QFileSystemWatcher m_watch;
    QTimer m_debounce;
    QTimer m_autoTimer;   // re-evaluates darkNow (appearance "auto") and the Focus schedule every minute
    bool m_lastDark = true;
    bool m_lastDnd = false;
    void putList(const QString &key, const QString &id, bool remove);
    QVariantMap m_snapshot;
};
