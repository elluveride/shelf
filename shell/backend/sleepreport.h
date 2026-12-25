#pragma once
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

// What Shelf says about the last sleep. tools/shelf-sleep-check reads it from the journal; these are the words.
namespace SleepReport
{
inline constexpr int FreshSecs = 5 * 60;   // a refused sleep takes less than a minute, two tries that both hang on a program less than two
inline QString tr(const char *s) { return QCoreApplication::translate("SleepReport", s); }

// Before the next one: empty unless the computer never came back from the last
inline QString warning(const QByteArray &json, const QLocale &l = QLocale())
{
    const QJsonObject last = QJsonDocument::fromJson(json).object().value(QLatin1String("last")).toObject();
    if (last.value(QLatin1String("how")).toString() != QLatin1String("lost"))
        return {};
    const QDate day = QDateTime::fromSecsSinceEpoch(qint64(last.value(QLatin1String("time")).toDouble())).date();
    return tr("The last time, on %1, it didn’t wake up. Save your work first.").arg(l.toString(day, QStringLiteral("MMMM d")));
}

// Right after one: empty unless the computer stayed on. If the journal has nothing about this one (it was stopped before
// systemd-sleep ran), `last` is an older one: that says nothing about now.
inline QString refusal(const QByteArray &json, const QDateTime &now = QDateTime::currentDateTime())
{
    const QJsonObject last = QJsonDocument::fromJson(json).object().value(QLatin1String("last")).toObject();
    if (last.value(QLatin1String("how")).toString() != QLatin1String("refused")
        || qAbs(qint64(last.value(QLatin1String("time")).toDouble()) - now.toSecsSinceEpoch()) > FreshSecs)
        return {};
    return last.value(QLatin1String("why")).toString().contains(QLatin1String("wake up"))
        ? tr("Something woke it on the way. Try again, or unplug game controllers first.")
        : tr("A device or a program didn’t stop in time.");
}
}
