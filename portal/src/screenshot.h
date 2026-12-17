#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QImage>
#include <QVariantMap>

class PanelHost;

// org.freedesktop.impl.portal.Screenshot: captures through KWin's ScreenShot2 (no KDE UI). An interactive request
// first asks in a Shelf alert what to capture (entire screen / a window, pointer on/off); KWin's own window picker
// (a crosshair, not a dialog) chooses the window. PickColor uses KWin's colour picker.
// KWin hands ScreenShot2 only to binaries named in a desktop file with X-KDE-DBUS-Restricted-Interfaces
// (portal/org.shelf.portal.desktop).
class ScreenshotPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Screenshot")
    Q_PROPERTY(uint version READ version CONSTANT)
public:
    ScreenshotPortal(QObject *parent, PanelHost *host);
    uint version() const { return 2; }

    // ScreenShot2 metadata + raw pixels -> image (public for tests)
    static QImage imageFrom(const QVariantMap &metadata, const QByteArray &pixels);
    // where a capture is written: <cache>/shelf/portal-screenshots/Screenshot <yyyy-MM-dd> at <hh.mm.ss>.png
    static QString targetPath(const QDateTime &when);

public Q_SLOTS:
    uint Screenshot(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                    const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint PickColor(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                   const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);

private:
    void capture(const QDBusMessage &call, bool window, bool pointer);
    PanelHost *m_host;
};
