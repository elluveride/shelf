#pragma once
#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QTimeZone>
#include <QVariantList>

// World Clock widget data (macOS Clock > World Clock): cities the user picks in the widget's Edit sheet, each an
// IANA time zone handled by Qt's QTimeZone. Cities are stored per widget in its config ("cities": [{name, zone}]);
// an unset list means macOS's defaults (Cupertino, Tokyo, Sydney, Paris).
class WorldClock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList defaultCities READ defaultCities CONSTANT)
    Q_PROPERTY(int maxCities READ maxCities CONSTANT)

public:
    explicit WorldClock(QObject *parent = nullptr);
    static WorldClock *create(QQmlEngine *, QJSEngine *);

    // the built-in city list: [{name, region, zone}] (cities whose name isn't the zone's own city, plus the big ones)
    static const QVariantList &cityTable();
    static QVariantList defaultCities();
    static int maxCities() { return 6; }

    // Time in `zone` at `utc`, relative to `local`: {valid, zone, hours, minutes, seconds, time ("9:41"), ampm ("AM",
    // "" in 24 h locales), offsetMinutes (zone - local), offset ("+3HRS", "-5:30HRS", "+0HRS"), day ("Today" |
    // "Tomorrow" | "Yesterday"), daytime (06:00-18:00), abbreviation}
    static QVariantMap infoAt(const QByteArray &zone, const QDateTime &utc, const QTimeZone &local,
                              const QLocale &locale = QLocale());
    static QString offsetLabel(int minutes);

    // QML: info for now in the system zone
    Q_INVOKABLE QVariantMap info(const QString &zone) const;
    // a widget's cities: its config list's valid entries (max maxCities), else (unset / empty) the defaults
    Q_INVOKABLE QVariantList citiesFrom(const QVariant &configured) const;
    // city search for the Edit sheet: the table first (prefix matches before substring ones), then IANA zones whose
    // city part matches ("Ulaanbaatar" from Asia/Ulaanbaatar), at most `limit`
    Q_INVOKABLE QVariantList search(const QString &query, int limit = 12) const;
};
