// Activity Monitor's number formats (pure, tested in tests/proc_metrics_test.cpp).
#pragma once

#include <QLocale>
#include <QString>

#include <algorithm>
#include <cmath>

// CPU Time column: "1.47", "42.38", "1:30.56", "10:02.52", "1:02:03.45" (hundredths of a second)
inline QString formatCpuTime(double seconds)
{
    const qint64 cs = std::llround(std::max(0.0, seconds) * 100.0);
    const qint64 h = cs / 360000, m = (cs / 6000) % 60, s = (cs / 100) % 60, frac = cs % 100;
    const QString tail = QStringLiteral("%1.%2").arg(s, (h || m) ? 2 : 1, 10, QLatin1Char('0')).arg(frac, 2, 10, QLatin1Char('0'));
    if (h)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(tail);
    if (m)
        return QStringLiteral("%1:%2").arg(m).arg(tail);
    return tail;
}

// Byte sizes in Activity Monitor style: binary multiples with KB/MB/GB labels ("16.00 GB", "12.3 MB", "901 KB", "0 bytes")
inline QString formatBytes(quint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 bytes").arg(bytes);
    static const char *const units[] = {"KB", "MB", "GB", "TB", "PB"};
    double v = double(bytes) / 1024.0;
    int i = 0;
    while (v >= 1024.0 && i < 4) {
        v /= 1024.0;
        ++i;
    }
    return QStringLiteral("%1 %2").arg(v, 0, 'f', std::min(i, 2)).arg(QLatin1String(units[i]));
}

inline QString formatRate(double bytesPerSecond)
{
    return formatBytes(quint64(std::llround(std::max(0.0, bytesPerSecond))));   // the label says "/sec"
}

inline QString formatCount(quint64 n)
{
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(n);   // "2,928"
}

inline QString formatPercent(double percent)   // summary panel: "2.04%"
{
    return QStringLiteral("%1%").arg(percent, 0, 'f', 2);
}

inline QString formatPercentColumn(double percent)   // % CPU column: "4.7"
{
    return QString::number(percent, 'f', 1);
}

inline QString formatDuration(double hours)   // "8:39"
{
    const qint64 minutes = std::llround(std::max(0.0, hours) * 60);
    return QStringLiteral("%1:%2").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
}
