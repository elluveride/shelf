#include "worldclock.h"

#include <QLocale>
#include <QSet>

using namespace Qt::StringLiterals;

namespace {
struct City {
    const char *name, *region, *zone;
};

// Major cities, including ones whose zone is named after another city (Cupertino -> Los_Angeles).
const City kCities[] = {
    {"Cupertino", "United States", "America/Los_Angeles"}, {"San Francisco", "United States", "America/Los_Angeles"},
    {"Los Angeles", "United States", "America/Los_Angeles"}, {"Seattle", "United States", "America/Los_Angeles"},
    {"Vancouver", "Canada", "America/Vancouver"},         {"Phoenix", "United States", "America/Phoenix"},
    {"Denver", "United States", "America/Denver"},        {"Salt Lake City", "United States", "America/Denver"},
    {"Chicago", "United States", "America/Chicago"},      {"Dallas", "United States", "America/Chicago"},
    {"Houston", "United States", "America/Chicago"},      {"Mexico City", "Mexico", "America/Mexico_City"},
    {"New York", "United States", "America/New_York"},    {"Washington, D.C.", "United States", "America/New_York"},
    {"Boston", "United States", "America/New_York"},      {"Miami", "United States", "America/New_York"},
    {"Atlanta", "United States", "America/New_York"},     {"Toronto", "Canada", "America/Toronto"},
    {"Montreal", "Canada", "America/Toronto"},            {"Anchorage", "United States", "America/Anchorage"},
    {"Honolulu", "United States", "Pacific/Honolulu"},    {"Bogotá", "Colombia", "America/Bogota"},
    {"Lima", "Peru", "America/Lima"},                     {"Santiago", "Chile", "America/Santiago"},
    {"Buenos Aires", "Argentina", "America/Argentina/Buenos_Aires"}, {"São Paulo", "Brazil", "America/Sao_Paulo"},
    {"Rio de Janeiro", "Brazil", "America/Sao_Paulo"},    {"Reykjavík", "Iceland", "Atlantic/Reykjavik"},
    {"London", "United Kingdom", "Europe/London"},        {"Dublin", "Ireland", "Europe/Dublin"},
    {"Lisbon", "Portugal", "Europe/Lisbon"},              {"Madrid", "Spain", "Europe/Madrid"},
    {"Barcelona", "Spain", "Europe/Madrid"},              {"Paris", "France", "Europe/Paris"},
    {"Brussels", "Belgium", "Europe/Brussels"},           {"Amsterdam", "Netherlands", "Europe/Amsterdam"},
    {"Berlin", "Germany", "Europe/Berlin"},               {"Munich", "Germany", "Europe/Berlin"},
    {"Frankfurt", "Germany", "Europe/Berlin"},            {"Zurich", "Switzerland", "Europe/Zurich"},
    {"Geneva", "Switzerland", "Europe/Zurich"},           {"Vienna", "Austria", "Europe/Vienna"},
    {"Rome", "Italy", "Europe/Rome"},                     {"Milan", "Italy", "Europe/Rome"},
    {"Copenhagen", "Denmark", "Europe/Copenhagen"},       {"Oslo", "Norway", "Europe/Oslo"},
    {"Stockholm", "Sweden", "Europe/Stockholm"},          {"Helsinki", "Finland", "Europe/Helsinki"},
    {"Warsaw", "Poland", "Europe/Warsaw"},                {"Prague", "Czechia", "Europe/Prague"},
    {"Budapest", "Hungary", "Europe/Budapest"},           {"Athens", "Greece", "Europe/Athens"},
    {"Istanbul", "Türkiye", "Europe/Istanbul"},           {"Kyiv", "Ukraine", "Europe/Kyiv"},
    {"Moscow", "Russia", "Europe/Moscow"},                {"Cairo", "Egypt", "Africa/Cairo"},
    {"Lagos", "Nigeria", "Africa/Lagos"},                 {"Nairobi", "Kenya", "Africa/Nairobi"},
    {"Johannesburg", "South Africa", "Africa/Johannesburg"}, {"Cape Town", "South Africa", "Africa/Johannesburg"},
    {"Casablanca", "Morocco", "Africa/Casablanca"},       {"Tel Aviv", "Israel", "Asia/Jerusalem"},
    {"Jerusalem", "Israel", "Asia/Jerusalem"},            {"Riyadh", "Saudi Arabia", "Asia/Riyadh"},
    {"Dubai", "United Arab Emirates", "Asia/Dubai"},      {"Tehran", "Iran", "Asia/Tehran"},
    {"Karachi", "Pakistan", "Asia/Karachi"},              {"Mumbai", "India", "Asia/Kolkata"},
    {"New Delhi", "India", "Asia/Kolkata"},               {"Bengaluru", "India", "Asia/Kolkata"},
    {"Kathmandu", "Nepal", "Asia/Kathmandu"},             {"Dhaka", "Bangladesh", "Asia/Dhaka"},
    {"Bangkok", "Thailand", "Asia/Bangkok"},              {"Ho Chi Minh City", "Vietnam", "Asia/Ho_Chi_Minh"},
    {"Jakarta", "Indonesia", "Asia/Jakarta"},             {"Singapore", "Singapore", "Asia/Singapore"},
    {"Kuala Lumpur", "Malaysia", "Asia/Kuala_Lumpur"},    {"Manila", "Philippines", "Asia/Manila"},
    {"Hong Kong", "China", "Asia/Hong_Kong"},             {"Beijing", "China", "Asia/Shanghai"},
    {"Shanghai", "China", "Asia/Shanghai"},               {"Taipei", "Taiwan", "Asia/Taipei"},
    {"Seoul", "South Korea", "Asia/Seoul"},               {"Tokyo", "Japan", "Asia/Tokyo"},
    {"Osaka", "Japan", "Asia/Tokyo"},                     {"Perth", "Australia", "Australia/Perth"},
    {"Adelaide", "Australia", "Australia/Adelaide"},      {"Brisbane", "Australia", "Australia/Brisbane"},
    {"Sydney", "Australia", "Australia/Sydney"},          {"Melbourne", "Australia", "Australia/Melbourne"},
    {"Auckland", "New Zealand", "Pacific/Auckland"},
};

QString cityOfZone(const QByteArray &zone)
{
    return QString::fromLatin1(zone.mid(zone.lastIndexOf('/') + 1)).replace(u'_', u' ');
}
} // namespace

WorldClock::WorldClock(QObject *parent)
    : QObject(parent)
{
}

WorldClock *WorldClock::create(QQmlEngine *, QJSEngine *)
{
    static WorldClock *instance = new WorldClock(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

const QVariantList &WorldClock::cityTable()
{
    static const QVariantList table = [] {
        QVariantList out;
        for (const City &c : kCities)
            out << QVariantMap{{u"name"_s, QString::fromUtf8(c.name)}, {u"region"_s, QString::fromUtf8(c.region)},
                               {u"zone"_s, QString::fromLatin1(c.zone)}};
        return out;
    }();
    return table;
}

QVariantList WorldClock::defaultCities()
{
    return {QVariantMap{{u"name"_s, u"Cupertino"_s}, {u"zone"_s, u"America/Los_Angeles"_s}},
            QVariantMap{{u"name"_s, u"Tokyo"_s}, {u"zone"_s, u"Asia/Tokyo"_s}},
            QVariantMap{{u"name"_s, u"Sydney"_s}, {u"zone"_s, u"Australia/Sydney"_s}},
            QVariantMap{{u"name"_s, u"Paris"_s}, {u"zone"_s, u"Europe/Paris"_s}}};
}

QString WorldClock::offsetLabel(int minutes)
{
    const QChar sign = minutes < 0 ? u'-' : u'+';
    const int a = qAbs(minutes);
    if (a % 60)
        return QStringLiteral("%1%2:%3HRS").arg(sign).arg(a / 60).arg(a % 60, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1%2HRS").arg(sign).arg(a / 60);
}

QVariantMap WorldClock::infoAt(const QByteArray &zone, const QDateTime &utc, const QTimeZone &local, const QLocale &locale)
{
    const QTimeZone tz(zone);
    if (!tz.isValid())
        return {{u"valid"_s, false}, {u"zone"_s, QString::fromLatin1(zone)}};
    const QDateTime there = utc.toTimeZone(tz);
    const QDateTime here = utc.toTimeZone(local);
    const int offset = (tz.offsetFromUtc(utc) - local.offsetFromUtc(utc)) / 60;
    const qint64 days = here.date().daysTo(there.date());
    const QTime t = there.time();
    // 12/24 h from the locale's short time format ("h:mm AP" vs "HH:mm")
    const QString fmt = locale.timeFormat(QLocale::ShortFormat);
    const bool twelve = fmt.contains(u"ap"_s, Qt::CaseInsensitive);
    const QString time = twelve ? QStringLiteral("%1:%2").arg(t.hour() % 12 == 0 ? 12 : t.hour() % 12)
                                     .arg(t.minute(), 2, 10, QLatin1Char('0'))
                                : QStringLiteral("%1:%2").arg(t.hour(), 2, 10, QLatin1Char('0')).arg(t.minute(), 2, 10, QLatin1Char('0'));
    return {{u"valid"_s, true},
            {u"zone"_s, QString::fromLatin1(zone)},
            {u"hours"_s, t.hour()},
            {u"minutes"_s, t.minute()},
            {u"seconds"_s, t.second()},
            {u"time"_s, time},
            {u"ampm"_s, twelve ? (t.hour() < 12 ? locale.amText() : locale.pmText()) : QString()},
            {u"offsetMinutes"_s, offset},
            {u"offset"_s, offsetLabel(offset)},
            {u"day"_s, days > 0 ? u"Tomorrow"_s : days < 0 ? u"Yesterday"_s : u"Today"_s},
            {u"daytime"_s, t.hour() >= 6 && t.hour() < 18},
            {u"abbreviation"_s, tz.abbreviation(utc)}};
}

QVariantMap WorldClock::info(const QString &zone) const
{
    return infoAt(zone.toLatin1(), QDateTime::currentDateTimeUtc(), QTimeZone::systemTimeZone());
}

QVariantList WorldClock::citiesFrom(const QVariant &configured) const
{
    QVariantList out;
    for (const QVariant &v : configured.toList()) {
        const QVariantMap c = v.toMap();
        const QByteArray zone = c.value(u"zone"_s).toString().toLatin1();
        if (zone.isEmpty() || !QTimeZone(zone).isValid())
            continue;
        out << QVariantMap{{u"name"_s, c.value(u"name"_s).toString().isEmpty() ? cityOfZone(zone) : c.value(u"name"_s)},
                           {u"zone"_s, QString::fromLatin1(zone)}};
        if (out.size() == maxCities())
            break;
    }
    // a World Clock always shows a city: unset (or emptied) = the defaults
    return out.isEmpty() ? defaultCities() : out;
}

QVariantList WorldClock::search(const QString &query, int limit) const
{
    const QString q = query.trimmed();
    if (q.isEmpty())
        return {};
    QVariantList prefix, inner;
    QSet<QString> seen;   // name|zone
    for (const QVariant &v : cityTable()) {
        const QVariantMap c = v.toMap();
        const QString name = c.value(u"name"_s).toString();
        const int at = name.indexOf(q, 0, Qt::CaseInsensitive);
        if (at < 0)
            continue;
        (at == 0 ? prefix : inner) << c;
        seen.insert(name.toLower());
    }
    QVariantList zones;
    for (const QByteArray &id : QTimeZone::availableTimeZoneIds()) {
        if (!id.contains('/') || id.startsWith("Etc/") || id.startsWith("SystemV/") || id.startsWith("US/"))
            continue;
        const QString city = cityOfZone(id);
        if (seen.contains(city.toLower()) || !city.contains(q, Qt::CaseInsensitive))
            continue;
        seen.insert(city.toLower());
        const QString area = QString::fromLatin1(id.left(id.indexOf('/')));
        zones << QVariantMap{{u"name"_s, city}, {u"region"_s, area}, {u"zone"_s, QString::fromLatin1(id)}};
    }
    QVariantList out = prefix + inner + zones;
    if (out.size() > limit)
        out = out.mid(0, limit);
    return out;
}
