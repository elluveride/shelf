#pragma once
#include <QDBusArgument>
#include <QVariant>

// Values other programs put on the bus: reading one that has another type than expected makes libdbus abort or crash the
// whole shell, so its signature is compared first.
inline bool dbusHolds(const QVariant &v, QLatin1StringView signature)
{
    return v.userType() == qMetaTypeId<QDBusArgument>() && v.value<QDBusArgument>().currentSignature() == signature;
}
