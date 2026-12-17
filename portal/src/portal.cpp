#include "portal.h"

#include <QDBusConnection>

PortalRequest::PortalRequest(const QDBusObjectPath &handle, QObject *parent)
    : QObject(parent)
    , m_path(handle.path())
{
    new PortalRequestAdaptor(this);
    if (!m_path.isEmpty())
        m_registered = QDBusConnection::sessionBus().registerObject(m_path, this, QDBusConnection::ExportAdaptors);
}

PortalRequest::~PortalRequest()
{
    if (m_registered)
        QDBusConnection::sessionBus().unregisterObject(m_path);
}

namespace Portal
{

void reply(const QDBusMessage &call, uint response, const QVariantMap &results)
{
    QDBusMessage r = call.createReply(QVariantList{QVariant::fromValue(response), QVariant::fromValue(results)});
    QDBusConnection::sessionBus().send(r);
}

} // namespace Portal
