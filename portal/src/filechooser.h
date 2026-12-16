#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QVariantMap>

#include "filechooserrequest.h"

class PanelHost;

// org.freedesktop.impl.portal.FileChooser: OpenFile / SaveFile / SaveFiles answered by Shelf's Open/Save panels.
// Each call gets a delayed reply that is sent when the panel closes; requests run concurrently (one panel each).
class FileChooserPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
public:
    FileChooserPortal(QObject *parent, PanelHost *host);

public Q_SLOTS:
    uint OpenFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                  const QString &title, const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint SaveFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                  const QString &title, const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint SaveFiles(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                   const QString &title, const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);

private:
    void start(FileChooser::Mode mode, const QDBusObjectPath &handle, const QString &appId, const QString &parent,
               const QString &title, const QVariantMap &options, const QDBusMessage &message);
    PanelHost *m_host;
};
