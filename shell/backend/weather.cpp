#include "weather.h"
#include "startup.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrlQuery>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/weather.json"_s;
}

QString cachePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/weather.json"_s;
}

QJsonObject readJson(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool writeJson(const QString &file, const QJsonObject &o)
{
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return f.commit();
}

// "2026-12-10T06:00" (location-local, no zone) -> a QDateTime we only compare with other local times
QDateTime localTime(const QString &s)
{
    QDateTime t = QDateTime::fromString(s, Qt::ISODate);
    t.setTimeZone(QTimeZone::UTC);   // treat as a naive wall-clock value
    return t;
}

int roundTemp(double v) { return int(std::lround(v)); }

QString hourLabel(const QDateTime &t, bool use24h)
{
    const int h = t.time().hour();
    if (use24h)
        return QString::number(h).rightJustified(2, u'0');
    return QString::number(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? u" AM"_s : u" PM"_s);
}

QString coordKey(double lat, double lon)
{
    return QString::number(lat, 'f', 3) + u',' + QString::number(lon, 'f', 3);
}

} // namespace

WeatherService::WeatherService(QObject *parent)
    : WeatherService(configPath(), cachePath(), parent)
{
}

WeatherService::WeatherService(const QString &configFile, const QString &cacheFile, QObject *parent)
    : QObject(parent), m_configFile(configFile), m_cacheFile(cacheFile)
{
    const QLocale l;
    m_fahrenheit = localeUsesFahrenheit(l);
    const QString tf = l.timeFormat(QLocale::ShortFormat);
    m_use24h = !tf.contains(u"ap"_s, Qt::CaseInsensitive);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &WeatherService::refresh);
    m_tick.setInterval(60 * 1000);   // cheap: re-parses a few KB; keeps "now", the hourly row and stale in step
    connect(&m_tick, &QTimer::timeout, this, &WeatherService::reparse);
    loadLocation();
    loadCache();
}

static WeatherService *s_running = nullptr;

WeatherService *WeatherService::running() { return s_running; }

WeatherService *WeatherService::create(QQmlEngine *, QJSEngine *)
{
    static WeatherService *instance = s_running = new WeatherService(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

bool WeatherService::localeUsesFahrenheit(const QLocale &l)
{
    if (l.language() == QLocale::C)   // LANG=C: Open-Meteo's default
        return false;
    return l.measurementSystem() == QLocale::ImperialUSSystem;
}

// WMO 4677 codes as Open-Meteo uses them (https://open-meteo.com/en/docs, "WMO Weather interpretation codes").
QString WeatherService::symbolFor(int code, bool day)
{
    switch (code) {
    case 0: case 1: return day ? u"sun.max.fill"_s : u"moon.stars.fill"_s;
    case 2: return day ? u"cloud.sun.fill"_s : u"cloud.moon.fill"_s;
    case 3: return u"cloud.fill"_s;
    case 45: case 48: return u"cloud.fog.fill"_s;
    case 51: case 53: case 55: return u"cloud.drizzle.fill"_s;
    case 56: case 57: case 66: case 67: return u"cloud.sleet.fill"_s;
    case 61: case 63: return u"cloud.rain.fill"_s;
    case 65: case 82: return u"cloud.heavyrain.fill"_s;
    case 80: case 81: return day ? u"cloud.sun.rain.fill"_s : u"cloud.moon.rain.fill"_s;
    case 71: case 73: case 75: case 77: case 85: case 86: return u"cloud.snow.fill"_s;
    case 95: return u"cloud.bolt.fill"_s;
    case 96: case 99: return u"cloud.bolt.rain.fill"_s;
    }
    return u"cloud.fill"_s;
}

QString WeatherService::conditionFor(int code, bool day)
{
    switch (code) {
    case 0: return day ? u"Sunny"_s : u"Clear"_s;
    case 1: return day ? u"Mostly Sunny"_s : u"Mostly Clear"_s;
    case 2: return u"Partly Cloudy"_s;
    case 3: return u"Cloudy"_s;
    case 45: return u"Foggy"_s;
    case 48: return u"Freezing Fog"_s;
    case 51: case 53: return u"Drizzle"_s;
    case 55: return u"Heavy Drizzle"_s;
    case 56: case 57: return u"Freezing Drizzle"_s;
    case 61: return u"Light Rain"_s;
    case 63: return u"Rain"_s;
    case 65: return u"Heavy Rain"_s;
    case 66: case 67: return u"Freezing Rain"_s;
    case 71: return u"Light Snow"_s;
    case 73: return u"Snow"_s;
    case 75: return u"Heavy Snow"_s;
    case 77: return u"Snow Grains"_s;
    case 80: case 81: return u"Showers"_s;
    case 82: return u"Heavy Showers"_s;
    case 85: case 86: return u"Snow Showers"_s;
    case 95: return u"Thunderstorms"_s;
    case 96: case 99: return u"Hail"_s;
    }
    return u"Unknown"_s;
}

QString WeatherService::skyFor(int code, bool day)
{
    if (code <= 1)
        return day ? u"clear"_s : u"night"_s;
    if (code == 2)
        return day ? u"partly"_s : u"night"_s;
    if (code == 3 || code == 45 || code == 48)
        return day ? u"cloudy"_s : u"cloudyNight"_s;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86)
        return day ? u"snow"_s : u"cloudyNight"_s;
    return day ? u"rain"_s : u"cloudyNight"_s;   // drizzle, rain, showers, storms
}

WeatherService::Forecast WeatherService::parseForecast(const QByteArray &json, const QDateTime &now, bool use24h, int hours)
{
    Forecast f;
    QJsonParseError err;
    const QJsonObject o = QJsonDocument::fromJson(json, &err).object();
    if (err.error != QJsonParseError::NoError || o.isEmpty()) {
        f.error = u"Bad response"_s;
        return f;
    }
    if (o.value(u"error"_s).toBool()) {
        f.error = o.value(u"reason"_s).toString(u"Weather service error"_s);
        return f;
    }
    const QJsonObject hourly = o.value(u"hourly"_s).toObject(), daily = o.value(u"daily"_s).toObject();
    const QJsonArray hTime = hourly.value(u"time"_s).toArray(), hTemp = hourly.value(u"temperature_2m"_s).toArray(),
                     hCode = hourly.value(u"weather_code"_s).toArray(), hDay = hourly.value(u"is_day"_s).toArray();
    const QJsonArray dTime = daily.value(u"time"_s).toArray(), dCode = daily.value(u"weather_code"_s).toArray(),
                     dMax = daily.value(u"temperature_2m_max"_s).toArray(), dMin = daily.value(u"temperature_2m_min"_s).toArray();
    if (hTime.isEmpty() || hTemp.size() != hTime.size() || dTime.isEmpty() || dMax.size() != dTime.size()) {
        f.error = u"Incomplete forecast"_s;
        return f;
    }
    // the location's wall clock now, as a naive value comparable with the JSON's times
    QDateTime localNow = now.toUTC().addSecs(o.value(u"utc_offset_seconds"_s).toInt());
    localNow.setTimeZone(QTimeZone::UTC);
    const QDateTime hourStart(localNow.date(), QTime(localNow.time().hour(), 0), QTimeZone::UTC);

    int first = -1;
    for (int i = 0; i < hTime.size(); ++i)
        if (localTime(hTime.at(i).toString()) == hourStart) { first = i; break; }
    if (first < 0) {   // the cached forecast no longer covers now
        f.error = u"Forecast expired"_s;
        return f;
    }
    for (int i = first; i < hTime.size() && f.hourly.size() < hours; ++i) {
        const int code = hCode.at(i).toInt();
        const bool isDay = hDay.at(i).toInt(1) != 0;
        f.hourly.append(QVariantMap{{u"label"_s, i == first ? u"Now"_s : hourLabel(localTime(hTime.at(i).toString()), use24h)},
                                    {u"temp"_s, roundTemp(hTemp.at(i).toDouble())},
                                    {u"symbol"_s, symbolFor(code, isDay)}, {u"isDay"_s, isDay}});
    }

    // current conditions: the "current" block while it's fresh, else the hour we're in (offline cache)
    const QJsonObject cur = o.value(u"current"_s).toObject();
    double temp = hTemp.at(first).toDouble();
    int code = hCode.at(first).toInt();
    bool isDay = hDay.at(first).toInt(1) != 0;
    if (!cur.isEmpty()) {
        const QDateTime ct = localTime(cur.value(u"time"_s).toString());
        if (ct.isValid() && std::abs(ct.secsTo(localNow)) <= 90 * 60) {
            temp = cur.value(u"temperature_2m"_s).toDouble(temp);
            code = cur.value(u"weather_code"_s).toInt(code);
            isDay = cur.value(u"is_day"_s).toInt(isDay) != 0;
        }
    }

    // "Now" shows the current conditions (the hour's own is_day can lag sunrise / sunset by up to an hour)
    if (!f.hourly.isEmpty()) {
        QVariantMap now0 = f.hourly.first().toMap();
        now0[u"temp"_s] = roundTemp(temp);
        now0[u"symbol"_s] = symbolFor(code, isDay);
        now0[u"isDay"_s] = isDay;
        f.hourly[0] = now0;
    }

    // daily rows from today on
    int today = -1;
    for (int i = 0; i < dTime.size(); ++i)
        if (QDate::fromString(dTime.at(i).toString(), Qt::ISODate) == localNow.date()) { today = i; break; }
    if (today < 0) {
        f.error = u"Forecast expired"_s;
        return f;
    }
    double lo = 1e9, hi = -1e9;
    for (int i = today; i < dTime.size(); ++i) {
        const QDate d = QDate::fromString(dTime.at(i).toString(), Qt::ISODate);
        const int dc = dCode.at(i).toInt();
        const double mn = dMin.at(i).toDouble(), mx = dMax.at(i).toDouble();
        lo = std::min(lo, mn);
        hi = std::max(hi, mx);
        f.daily.append(QVariantMap{{u"label"_s, i == today ? u"Today"_s : QLocale(QLocale::English).dayName(d.dayOfWeek(), QLocale::ShortFormat)},
                                   {u"low"_s, roundTemp(mn)}, {u"high"_s, roundTemp(mx)},
                                   {u"symbol"_s, symbolFor(dc, true)}, {u"condition"_s, conditionFor(dc, true)}});
    }
    f.weekLow = std::floor(lo);
    f.weekHigh = std::ceil(hi);
    f.current = QVariantMap{{u"temp"_s, roundTemp(temp)}, {u"code"_s, code}, {u"isDay"_s, isDay},
                            {u"symbol"_s, symbolFor(code, isDay)}, {u"condition"_s, conditionFor(code, isDay)},
                            {u"sky"_s, skyFor(code, isDay)},
                            {u"high"_s, roundTemp(dMax.at(today).toDouble())}, {u"low"_s, roundTemp(dMin.at(today).toDouble())}};
    f.ok = true;
    return f;
}

QVariantList WeatherService::parseGeocoding(const QByteArray &json)
{
    QVariantList out;
    const QJsonArray results = QJsonDocument::fromJson(json).object().value(u"results"_s).toArray();
    for (const QJsonValue &v : results) {
        const QJsonObject r = v.toObject();
        if (!r.contains(u"latitude"_s) || !r.contains(u"longitude"_s) || r.value(u"name"_s).toString().isEmpty())
            continue;
        QStringList region;
        for (const QString &k : {u"admin1"_s, u"country"_s}) {
            const QString s = r.value(k).toString();
            if (!s.isEmpty() && !region.contains(s) && s != r.value(u"name"_s).toString())
                region.append(s);
        }
        out.append(QVariantMap{{u"name"_s, r.value(u"name"_s).toString()}, {u"region"_s, region.join(u", "_s)},
                               {u"latitude"_s, r.value(u"latitude"_s).toDouble()},
                               {u"longitude"_s, r.value(u"longitude"_s).toDouble()},
                               {u"timezone"_s, r.value(u"timezone"_s).toString()}});
    }
    return out;
}

QUrl WeatherService::forecastUrl(const Location &loc, bool fahrenheit)
{
    QUrl u(u"https://api.open-meteo.com/v1/forecast"_s);
    QUrlQuery q;
    q.addQueryItem(u"latitude"_s, QString::number(loc.latitude, 'f', 4));
    q.addQueryItem(u"longitude"_s, QString::number(loc.longitude, 'f', 4));
    q.addQueryItem(u"current"_s, u"temperature_2m,weather_code,is_day"_s);
    q.addQueryItem(u"hourly"_s, u"temperature_2m,weather_code,is_day"_s);
    q.addQueryItem(u"daily"_s, u"weather_code,temperature_2m_max,temperature_2m_min"_s);
    q.addQueryItem(u"timezone"_s, loc.timezone.isEmpty() ? u"auto"_s : loc.timezone);
    q.addQueryItem(u"forecast_days"_s, u"7"_s);
    if (fahrenheit)
        q.addQueryItem(u"temperature_unit"_s, u"fahrenheit"_s);
    u.setQuery(q);
    return u;
}

QUrl WeatherService::geocodingUrl(const QString &query)
{
    QUrl u(u"https://geocoding-api.open-meteo.com/v1/search"_s);
    QUrlQuery q;
    q.addQueryItem(u"name"_s, query.trimmed());
    q.addQueryItem(u"count"_s, u"8"_s);
    q.addQueryItem(u"language"_s, u"en"_s);
    q.addQueryItem(u"format"_s, u"json"_s);
    u.setQuery(q);
    return u;
}

void WeatherService::loadLocation()
{
    const QJsonObject o = readJson(m_configFile);
    m_loc = {};
    if (o.value(u"name"_s).toString().isEmpty() || !o.contains(u"latitude"_s))
        return;
    m_loc.name = o.value(u"name"_s).toString();
    m_loc.region = o.value(u"region"_s).toString();
    m_loc.timezone = o.value(u"timezone"_s).toString();
    m_loc.latitude = o.value(u"latitude"_s).toDouble();
    m_loc.longitude = o.value(u"longitude"_s).toDouble();
}

void WeatherService::saveLocation() const
{
    if (!m_loc.valid()) {
        QFile::remove(m_configFile);
        return;
    }
    writeJson(m_configFile, QJsonObject{{u"version"_s, 1}, {u"name"_s, m_loc.name}, {u"region"_s, m_loc.region},
                                        {u"timezone"_s, m_loc.timezone}, {u"latitude"_s, m_loc.latitude},
                                        {u"longitude"_s, m_loc.longitude}});
}

bool WeatherService::loadCache()
{
    m_raw.clear();
    m_fetched = {};
    const QJsonObject o = readJson(m_cacheFile);
    if (m_loc.valid() && o.value(u"location"_s).toString() == coordKey(m_loc.latitude, m_loc.longitude)
        && o.value(u"fahrenheit"_s).toBool() == m_fahrenheit) {
        m_raw = QJsonDocument(o.value(u"forecast"_s).toObject()).toJson(QJsonDocument::Compact);
        m_fetched = QDateTime::fromString(o.value(u"fetched"_s).toString(), Qt::ISODate);
    }
    reparse();
    return m_forecast.ok;
}

void WeatherService::storeForecast(const QByteArray &json, const QDateTime &fetchedUtc)
{
    const Forecast f = parseForecast(json, now(), m_use24h);
    if (!f.ok) {
        m_error = f.error;
        return;
    }
    m_error.clear();
    m_raw = json;
    m_fetched = fetchedUtc;
    if (!m_demo)
        writeJson(m_cacheFile, QJsonObject{{u"version"_s, 1}, {u"location"_s, coordKey(m_loc.latitude, m_loc.longitude)},
                                           {u"fahrenheit"_s, m_fahrenheit},
                                           {u"fetched"_s, fetchedUtc.toUTC().toString(Qt::ISODate)},
                                           {u"forecast"_s, QJsonDocument::fromJson(json).object()}});
    reparse();
}

void WeatherService::reparse()
{
    m_forecast = m_raw.isEmpty() ? Forecast{} : parseForecast(m_raw, now(), m_use24h);
    Q_EMIT forecastChanged();
}

QNetworkAccessManager *WeatherService::net()
{
    if (!m_net) {
        m_net = new QNetworkAccessManager(this);
        m_net->setTransferTimeout(15000);
    }
    return m_net;
}

void WeatherService::acquire()
{
    if (m_users++ == 0) {
        m_tick.start();
        reparse();
        schedule();
    }
}

void WeatherService::release()
{
    if (m_users > 0 && --m_users == 0) {
        m_tick.stop();
        m_timer.stop();
    }
}

void WeatherService::schedule()
{
    if (!m_users || !m_loc.valid() || m_demo)
        return;
    if (needsRefresh(m_fetched, now())) {
        if (!m_reply)
            Startup::later(this, "weather", [this] { refresh(); });   // reads all certificates first: 40 ms
        return;
    }
    m_timer.start(int(std::max<qint64>(1000, (RefreshSecs - m_fetched.secsTo(now())) * 1000)));
}

void WeatherService::clockJumped()
{
    if (!m_users)
        return;
    reparse();
    schedule();
}

void WeatherService::refresh()
{
    if (!m_loc.valid() || m_reply || m_demo)
        return;
    QNetworkRequest req(forecastUrl(m_loc, m_fahrenheit));
    req.setHeader(QNetworkRequest::UserAgentHeader, u"Shelf (desktop weather widget)"_s);
    m_reply = net()->get(req);
    const QString key = coordKey(m_loc.latitude, m_loc.longitude);
    Q_EMIT loadingChanged();
    connect(m_reply, &QNetworkReply::finished, this, [this, r = m_reply.data(), key] {
        r->deleteLater();
        const bool current = key == coordKey(m_loc.latitude, m_loc.longitude);
        if (r == m_reply)
            m_reply = nullptr;
        if (current) {
            if (r->error() == QNetworkReply::NoError) {
                storeForecast(r->readAll(), QDateTime::currentDateTimeUtc());
            } else {
                // offline etc.: keep the cached forecast (shown as stale) and retry sooner
                m_error = r->error() == QNetworkReply::OperationCanceledError ? u"Timed out"_s : r->errorString();
                reparse();
            }
        }
        if (m_users && m_loc.valid())
            m_timer.start((m_error.isEmpty() ? RefreshSecs : RetrySecs) * 1000);
        Q_EMIT loadingChanged();
    });
}

void WeatherService::search(const QString &query)
{
    if (m_search) {
        m_search->disconnect(this);
        m_search->abort();
        m_search->deleteLater();
        m_search = nullptr;
    }
    m_searchError.clear();
    if (query.trimmed().size() < 2) {
        m_results.clear();
        Q_EMIT resultsChanged();
        return;
    }
    QNetworkRequest req(geocodingUrl(query));
    req.setHeader(QNetworkRequest::UserAgentHeader, u"Shelf (desktop weather widget)"_s);
    m_search = net()->get(req);
    Q_EMIT resultsChanged();
    connect(m_search, &QNetworkReply::finished, this, [this, r = m_search.data()] {
        r->deleteLater();
        if (r != m_search)
            return;
        m_search = nullptr;
        if (r->error() == QNetworkReply::NoError) {
            m_results = parseGeocoding(r->readAll());
        } else {
            m_results.clear();
            m_searchError = u"Can't reach the weather service. Check your internet connection."_s;
        }
        Q_EMIT resultsChanged();
    });
}

void WeatherService::setLocation(const QVariantMap &place)
{
    Location l;
    l.name = place.value(u"name"_s).toString();
    l.region = place.value(u"region"_s).toString();
    l.timezone = place.value(u"timezone"_s).toString();
    l.latitude = place.value(u"latitude"_s).toDouble();
    l.longitude = place.value(u"longitude"_s).toDouble();
    if (!l.valid())
        return;
    m_demo = false;
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_loc = l;
    saveLocation();
    m_error.clear();
    Q_EMIT locationChanged();
    loadCache();   // same place as before: keep its forecast; else empty until the fetch lands
    if (needsRefresh(m_fetched, now()))
        refresh();
    else
        schedule();
}

void WeatherService::clearLocation()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_loc = {};
    m_demo = false;
    saveLocation();
    m_timer.stop();
    m_raw.clear();
    m_fetched = {};
    m_error.clear();
    Q_EMIT locationChanged();
    reparse();
    Q_EMIT loadingChanged();
}

void WeatherService::useDemoData()
{
    QFile f(u":/shelf/weather-demo.json"_s);
    if (m_loc.valid() || !f.open(QIODevice::ReadOnly))
        return;
    m_demo = true;
    m_loc = {u"Cupertino"_s, u"California, United States"_s, u"America/Los_Angeles"_s, 37.323, -122.032};
    Q_EMIT locationChanged();
    // shift the fixture's dates so it always covers "now"
    QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const int offset = o.value(u"utc_offset_seconds"_s).toInt();
    const QDate fixtureDay = QDate::fromString(o.value(u"daily"_s).toObject().value(u"time"_s).toArray().at(0).toString(), Qt::ISODate);
    const QDate today = now().addSecs(offset).date();
    const qint64 shift = fixtureDay.daysTo(today);
    auto shiftArray = [shift](QJsonArray a, bool dates) {
        for (int i = 0; i < a.size(); ++i) {
            if (dates)
                a[i] = QDate::fromString(a.at(i).toString(), Qt::ISODate).addDays(shift).toString(Qt::ISODate);
            else
                a[i] = QDateTime::fromString(a.at(i).toString(), Qt::ISODate).addDays(shift).toString(u"yyyy-MM-ddTHH:mm"_s);
        }
        return a;
    };
    QJsonObject h = o.value(u"hourly"_s).toObject(), d = o.value(u"daily"_s).toObject();
    h[u"time"_s] = shiftArray(h.value(u"time"_s).toArray(), false);
    d[u"time"_s] = shiftArray(d.value(u"time"_s).toArray(), true);
    o[u"hourly"_s] = h;
    o[u"daily"_s] = d;
    o.remove(u"current"_s);
    storeForecast(QJsonDocument(o).toJson(QJsonDocument::Compact), now());
}

QVariantMap WeatherService::report() const
{
    if (!hasLocation())
        return {{u"error"_s, u"no location"_s}};
    QVariantMap r{{u"city"_s, city()}, {u"region"_s, region()}, {u"fahrenheit"_s, m_fahrenheit}};
    if (!hasData()) {
        r[u"error"_s] = m_error.isEmpty() ? u"no forecast yet"_s : m_error;
        return r;
    }
    r.insert({{u"stale"_s, stale()}, {u"updated"_s, m_fetched.toLocalTime().toString(Qt::ISODate)}, {u"current"_s, current()}, {u"hourly"_s, hourly()},
              {u"daily"_s, daily()}, {u"weekLow"_s, weekLow()}, {u"weekHigh"_s, weekHigh()}});
    return r;
}

QString WeatherLink::Forecast()
{
    WeatherService *w = m_service ? m_service : WeatherService::create(nullptr, nullptr);
    const auto text = [w] { return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(w->report())).toJson(QJsonDocument::Compact)); };
    if (!w->hasLocation())
        return text();
    if (WeatherService::needsRefresh(w->updated(), w->now()))
        w->refresh();
    if (!w->loading() || !calledFromDBus())
        return text();
    setDelayedReply(true);
    auto *once = new QObject(this);
    connect(w, &WeatherService::loadingChanged, once, [w, once, text, call = message(), bus = connection()]() mutable {
        if (w->loading())
            return;
        bus.send(call.createReply(text()));
        once->disconnect();
        once->deleteLater();
        QObject::disconnect(w, nullptr, once, nullptr);
    });
    return {};
}
