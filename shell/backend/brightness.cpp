#include "brightness.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace Brightness {

Outputs parseKScreen(const QByteArray &json)
{
    Outputs out;
    const QJsonArray outputs = QJsonDocument::fromJson(json).object().value(QStringLiteral("outputs")).toArray();
    int bestPriority = 1 << 30;
    for (const QJsonValue &v : outputs) {
        const QJsonObject o = v.toObject();
        if (!o.value(QStringLiteral("enabled")).toBool() || !o.value(QStringLiteral("brightness")).isDouble())
            continue;
        const QString name = o.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        const int priority = o.value(QStringLiteral("priority")).toInt(1 << 29);
        const double b = std::clamp(o.value(QStringLiteral("brightness")).toDouble(), 0.0, 1.0);
        if (priority < bestPriority) {   // the main display (priority 1) leads and gives the slider its value
            bestPriority = priority;
            out.names.prepend(name);
            out.value = b;
        } else
            out.names << name;
    }
    return out;
}

QStringList kscreenArgs(const QStringList &outputs, double value)
{
    const int pct = int(std::lround(std::clamp(value, 0.0, 1.0) * 100));
    QStringList args;
    for (const QString &n : outputs)
        args << QStringLiteral("output.%1.brightness.%2").arg(n).arg(pct);
    return args;
}

}
