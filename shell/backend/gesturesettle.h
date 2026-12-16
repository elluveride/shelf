#pragma once
#include <QList>
#include <QPair>

// Release rule for gesture-driven open/close (Apps pinch here; Mission Control's QML uses the same numbers): a flick
// faster than flickPerSecond (progress/s over the last windowMs) wins in its direction, otherwise the view stays open
// past halfway. Fingers that rested before lifting carry no velocity (samples older than windowMs are ignored).
namespace GestureSettle
{
inline bool stayOpen(const QList<QPair<qint64, double>> &samples, qint64 nowMs, double progress,
                     double flickPerSecond = 1.6, qint64 windowMs = 80)
{
    QList<QPair<qint64, double>> recent;
    for (const auto &s : samples)
        if (nowMs - s.first <= windowMs)
            recent << s;
    double vel = 0;
    if (recent.size() > 1 && recent.last().first > recent.first().first)
        vel = (recent.last().second - recent.first().second) * 1000.0 / double(recent.last().first - recent.first().first);
    if (vel > flickPerSecond)
        return true;
    if (vel < -flickPerSecond)
        return false;
    return progress >= 0.5;
}
}
