#include "filechooser.h"

#include <QLoggingCategory>

#include "panelrequest.h"
#include "portal.h"

Q_LOGGING_CATEGORY(lcFileChooser, "shelf.portal.filechooser", QtInfoMsg)

FileChooserPortal::FileChooserPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
    PortalTypes::registerTypes();
}

uint FileChooserPortal::OpenFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                                 const QString &title, const QVariantMap &options, const QDBusMessage &message,
                                 QVariantMap &results)
{
    Q_UNUSED(results)
    start(FileChooser::Mode::Open, handle, app_id, parent_window, title, options, message);
    return 2;
}

uint FileChooserPortal::SaveFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                                 const QString &title, const QVariantMap &options, const QDBusMessage &message,
                                 QVariantMap &results)
{
    Q_UNUSED(results)
    start(FileChooser::Mode::Save, handle, app_id, parent_window, title, options, message);
    return 2;
}

uint FileChooserPortal::SaveFiles(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                                  const QString &title, const QVariantMap &options, const QDBusMessage &message,
                                  QVariantMap &results)
{
    Q_UNUSED(results)
    start(FileChooser::Mode::SaveFiles, handle, app_id, parent_window, title, options, message);
    return 2;
}

void FileChooserPortal::start(FileChooser::Mode mode, const QDBusObjectPath &handle, const QString &appId,
                              const QString &parent, const QString &title, const QVariantMap &options,
                              const QDBusMessage &message)
{
    qCInfo(lcFileChooser) << "request" << int(mode) << appId << parent << title << options.keys();
    message.setDelayedReply(true);
    auto *request = new PanelRequest(FileChooser::parse(mode, title, options), appId, this);
    auto *dbusRequest = new PortalRequest(handle, request);
    connect(dbusRequest, &PortalRequest::closeRequested, request, &PanelRequest::close);
    connect(request, &PanelRequest::done, this, [message, request](uint response, const QVariantMap &results) {
        qCInfo(lcFileChooser) << "response" << response << results.value(QStringLiteral("uris"));
        Portal::reply(message, response, results);
        if (!request->property("_shelfPanel").toBool())   // else it goes with its window (panelhost.cpp), whose bindings still read it
            request->deleteLater();
    });
    m_host->showFilePanel(request, parent, request->request().modal);
}
