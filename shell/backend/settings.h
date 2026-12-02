#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>

// Persistent shell preferences (~/.config/shelf/shell.conf). Small, explicit properties; System Settings (M4)
// edits the same file. Writes are immediate (QSettings syncs on its own).
class ShellSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList dockPins READ dockPins WRITE setDockPins NOTIFY dockPinsChanged)
    Q_PROPERTY(bool dockMagnification READ dockMagnification WRITE setDockMagnification NOTIFY changed)
    Q_PROPERTY(bool menuBarBackground READ menuBarBackground WRITE setMenuBarBackground NOTIFY changed)
    Q_PROPERTY(bool batteryPercentage READ batteryPercentage WRITE setBatteryPercentage NOTIFY changed)
    // "dark" (Shelf's default), "light"; "auto" (follow time of day) comes with Settings > Appearance
    Q_PROPERTY(QString appearance READ appearance WRITE setAppearance NOTIFY changed)
    // System Settings > Appearance > Icon & widget style, as on macOS 26+: "default" (Apple's default: normal
    // icons in both appearances), "dark-auto" (dark icons when the appearance is Dark), "dark-always"
    Q_PROPERTY(QString iconStyle READ iconStyle WRITE setIconStyle NOTIFY changed)

public:
    explicit ShellSettings(QObject *parent = nullptr);
    // tests point it at a temp file
    ShellSettings(const QString &file, QObject *parent);
    static ShellSettings *create(QQmlEngine *, QJSEngine *);

    static QStringList defaultPins();

    QStringList dockPins() const;
    void setDockPins(const QStringList &pins);
    Q_INVOKABLE void pin(const QString &appId, int index = -1);
    Q_INVOKABLE void unpin(const QString &appId);
    Q_INVOKABLE void movePin(const QString &appId, int toIndex);
    Q_INVOKABLE bool isPinned(const QString &appId) const { return dockPins().contains(appId); }

    bool dockMagnification() const;
    void setDockMagnification(bool on);
    bool menuBarBackground() const;
    bool batteryPercentage() const;
    void setBatteryPercentage(bool on);
    void setMenuBarBackground(bool on);
    QString appearance() const;
    void setAppearance(const QString &mode);
    QString iconStyle() const;
    void setIconStyle(const QString &style);

Q_SIGNALS:
    void dockPinsChanged();
    void changed();

private:
    QSettings m_s;
};
