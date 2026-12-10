#include "packagekitbackend.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace appstore
{

PackageKitBackend::PackageKitBackend(QObject *parent)
    : PackageBackend(parent)
{
    m_reason = daemonPresent() ? tr("Arch repository apps through PackageKit aren't supported yet.")
                               : tr("PackageKit is not installed, so only Flatpak apps are available.");
}

bool PackageKitBackend::daemonPresent()
{
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    const QString name = u"org.freedesktop.PackageKit"_s;
    if (bus.interface()->isServiceRegistered(name))
        return true;
    const QDBusReply<QStringList> act = bus.interface()->activatableServiceNames();
    return act.isValid() && act.value().contains(name);
}

void PackageKitBackend::listInstalled()
{
    QTimer::singleShot(0, this, [this] { Q_EMIT installedListed({}); });
}

void PackageKitBackend::start(Operation, const QString &id, const QString &, const QString &)
{
    QTimer::singleShot(0, this, [this, id] { Q_EMIT finished(id, false, m_reason); });
}

} // namespace appstore
