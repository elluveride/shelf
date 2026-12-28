#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

#include "weather.h"
#include "widgetsources.h"

// Weather (Open-Meteo) parsing, WMO mapping, cache/staleness; Batteries (UPower rows) and Photos (folder scan).
// No network: the fixtures in tests/data are recorded Open-Meteo responses for Phoenix, AZ.
class TestWeather : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void wmoMapping();
    void parsesForecast();
    void offlineFallsBackToHourly();
    void expiredForecast();
    void badJson();
    void parsesGeocoding();
    void urls();
    void cacheAndStaleness();
    void locationPersistsAndClears();
    void forecastForJarvis();
    void batteryRows();
    void photoScan();

private:
    static QByteArray fixture(const char *name)
    {
        QFile f(QStringLiteral(SHELF_TEST_DATA "/") + QLatin1String(name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    // 2026-12-10 06:50 in Phoenix (UTC-7)
    static QDateTime fixtureNow() { return QDateTime(QDate(2026, 12, 10), QTime(13, 50), QTimeZone::UTC); }
};

void TestWeather::wmoMapping()
{
    QCOMPARE(WeatherService::symbolFor(0, true), QStringLiteral("sun.max.fill"));
    QCOMPARE(WeatherService::symbolFor(0, false), QStringLiteral("moon.stars.fill"));
    QCOMPARE(WeatherService::symbolFor(2, true), QStringLiteral("cloud.sun.fill"));
    QCOMPARE(WeatherService::symbolFor(2, false), QStringLiteral("cloud.moon.fill"));
    QCOMPARE(WeatherService::symbolFor(3, true), QStringLiteral("cloud.fill"));
    QCOMPARE(WeatherService::symbolFor(45, true), QStringLiteral("cloud.fog.fill"));
    QCOMPARE(WeatherService::symbolFor(53, true), QStringLiteral("cloud.drizzle.fill"));
    QCOMPARE(WeatherService::symbolFor(63, true), QStringLiteral("cloud.rain.fill"));
    QCOMPARE(WeatherService::symbolFor(65, true), QStringLiteral("cloud.heavyrain.fill"));
    QCOMPARE(WeatherService::symbolFor(67, true), QStringLiteral("cloud.sleet.fill"));
    QCOMPARE(WeatherService::symbolFor(75, true), QStringLiteral("cloud.snow.fill"));
    QCOMPARE(WeatherService::symbolFor(80, true), QStringLiteral("cloud.sun.rain.fill"));
    QCOMPARE(WeatherService::symbolFor(80, false), QStringLiteral("cloud.moon.rain.fill"));
    QCOMPARE(WeatherService::symbolFor(95, true), QStringLiteral("cloud.bolt.fill"));
    QCOMPARE(WeatherService::symbolFor(99, true), QStringLiteral("cloud.bolt.rain.fill"));
    QCOMPARE(WeatherService::symbolFor(1234, true), QStringLiteral("cloud.fill"));   // unknown: neutral
    QCOMPARE(WeatherService::conditionFor(0, true), QStringLiteral("Sunny"));
    QCOMPARE(WeatherService::conditionFor(0, false), QStringLiteral("Clear"));
    QCOMPARE(WeatherService::conditionFor(1, false), QStringLiteral("Mostly Clear"));
    QCOMPARE(WeatherService::conditionFor(3, true), QStringLiteral("Cloudy"));
    QCOMPARE(WeatherService::conditionFor(95, true), QStringLiteral("Thunderstorms"));
    QCOMPARE(WeatherService::skyFor(0, true), QStringLiteral("clear"));
    QCOMPARE(WeatherService::skyFor(0, false), QStringLiteral("night"));
    QCOMPARE(WeatherService::skyFor(3, true), QStringLiteral("cloudy"));
    QCOMPARE(WeatherService::skyFor(61, false), QStringLiteral("cloudyNight"));
    QCOMPARE(WeatherService::skyFor(73, true), QStringLiteral("snow"));
    // every symbol the mapping can return has a stand-in in shelfkit/symbols (else the missing-symbol marker shows)
    for (int code : {0, 1, 2, 3, 45, 48, 51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 71, 73, 75, 77, 80, 81, 82, 85, 86, 95, 96, 99})
        for (bool day : {true, false}) {
            const QString f = QStringLiteral(SHELF_TEST_DATA "/../../../shelfkit/symbols/") + WeatherService::symbolFor(code, day) + QStringLiteral(".svg");
            QVERIFY2(QFile::exists(f), qPrintable(f));
        }
}

void TestWeather::parsesForecast()
{
    const auto f = WeatherService::parseForecast(fixture("open-meteo-forecast-phoenix.json"), fixtureNow());
    QVERIFY2(f.ok, qPrintable(f.error));
    // "current" is from 06:45, 5 min before now: used as is
    QCOMPARE(f.current.value(QStringLiteral("temp")).toInt(), 44);   // 43.8
    QCOMPARE(f.current.value(QStringLiteral("isDay")).toBool(), false);
    QCOMPARE(f.current.value(QStringLiteral("symbol")).toString(), QStringLiteral("moon.stars.fill"));
    QCOMPARE(f.current.value(QStringLiteral("condition")).toString(), QStringLiteral("Clear"));
    QCOMPARE(f.current.value(QStringLiteral("high")).toInt(), 76);   // 75.8
    QCOMPARE(f.current.value(QStringLiteral("low")).toInt(), 44);    // 43.6
    QCOMPARE(f.hourly.size(), 6);
    const QVariantMap h0 = f.hourly.at(0).toMap(), h2 = f.hourly.at(2).toMap(), h5 = f.hourly.at(5).toMap();
    QCOMPARE(h0.value(QStringLiteral("label")).toString(), QStringLiteral("Now"));
    QCOMPARE(h0.value(QStringLiteral("temp")).toInt(), 44);   // "Now" = current (43.8), not 06:00's 44.2
    QCOMPARE(h0.value(QStringLiteral("symbol")).toString(), QStringLiteral("moon.stars.fill"));
    QCOMPARE(h2.value(QStringLiteral("label")).toString(), QStringLiteral("8 AM"));
    QCOMPARE(h2.value(QStringLiteral("symbol")).toString(), QStringLiteral("sun.max.fill"));   // is_day from 08:00
    QCOMPARE(h5.value(QStringLiteral("label")).toString(), QStringLiteral("11 AM"));
    QCOMPARE(h5.value(QStringLiteral("temp")).toInt(), 65);   // 65.4
    QCOMPARE(f.daily.size(), 7);
    QCOMPARE(f.daily.at(0).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Today"));
    QCOMPARE(f.daily.at(1).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Fri"));
    QCOMPARE(f.daily.at(1).toMap().value(QStringLiteral("symbol")).toString(), QStringLiteral("cloud.fill"));
    QCOMPARE(f.weekLow, 43.0);
    QCOMPARE(f.weekHigh, 76.0);
    // 24 h locales label hours "13"
    const auto f24 = WeatherService::parseForecast(fixture("open-meteo-forecast-phoenix.json"), fixtureNow().addSecs(6 * 3600), true);
    QCOMPARE(f24.hourly.at(1).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("13"));
}

void TestWeather::offlineFallsBackToHourly()
{
    // a day later the cached "current" is stale: the widget shows the hour we're in instead
    const auto f = WeatherService::parseForecast(fixture("open-meteo-forecast-phoenix.json"),
                                                 QDateTime(QDate(2026, 12, 11), QTime(21, 10), QTimeZone::UTC));   // 14:10 local
    QVERIFY(f.ok);
    QCOMPARE(f.current.value(QStringLiteral("temp")).toInt(), 74);   // 14:00 on the 11th: 73.9
    QCOMPARE(f.current.value(QStringLiteral("isDay")).toBool(), true);
    QCOMPARE(f.daily.at(0).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Today"));
    QCOMPARE(f.daily.size(), 6);
    QCOMPARE(f.current.value(QStringLiteral("high")).toInt(), 74);   // the 11th: 74.4
}

void TestWeather::expiredForecast()
{
    const auto f = WeatherService::parseForecast(fixture("open-meteo-forecast-phoenix.json"),
                                                 QDateTime(QDate(2026, 12, 20), QTime(12, 0), QTimeZone::UTC));
    QVERIFY(!f.ok);
    QCOMPARE(f.error, QStringLiteral("Forecast expired"));
}

void TestWeather::badJson()
{
    QVERIFY(!WeatherService::parseForecast("nope", fixtureNow()).ok);
    QVERIFY(!WeatherService::parseForecast("{}", fixtureNow()).ok);
    const auto e = WeatherService::parseForecast(R"({"error": true, "reason": "Latitude must be in range"})", fixtureNow());
    QVERIFY(!e.ok);
    QCOMPARE(e.error, QStringLiteral("Latitude must be in range"));
    QVERIFY(WeatherService::parseGeocoding("garbage").isEmpty());
    QVERIFY(WeatherService::parseGeocoding(R"({"generationtime_ms": 0.5})").isEmpty());   // no results key
}

void TestWeather::parsesGeocoding()
{
    const QVariantList r = WeatherService::parseGeocoding(fixture("open-meteo-geocoding-phoenix.json"));
    QVERIFY(r.size() >= 3);
    const QVariantMap first = r.first().toMap();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("Phoenix"));
    QCOMPARE(first.value(QStringLiteral("region")).toString(), QStringLiteral("Arizona, United States"));
    QCOMPARE(first.value(QStringLiteral("timezone")).toString(), QStringLiteral("America/Phoenix"));
    QVERIFY(qAbs(first.value(QStringLiteral("latitude")).toDouble() - 33.448) < 0.01);
    QCOMPARE(r.at(1).toMap().value(QStringLiteral("region")).toString(), QStringLiteral("Oregon, United States"));
}

void TestWeather::urls()
{
    WeatherService::Location l;
    l.name = QStringLiteral("Phoenix");
    l.latitude = 33.44838;
    l.longitude = -112.07404;
    l.timezone = QStringLiteral("America/Phoenix");
    const QUrl f = WeatherService::forecastUrl(l, true);
    QCOMPARE(f.host(), QStringLiteral("api.open-meteo.com"));
    const QUrlQuery q(f);
    QCOMPARE(q.queryItemValue(QStringLiteral("latitude")), QStringLiteral("33.4484"));
    QCOMPARE(q.queryItemValue(QStringLiteral("temperature_unit")), QStringLiteral("fahrenheit"));
    QCOMPARE(q.queryItemValue(QStringLiteral("timezone"), QUrl::FullyDecoded), QStringLiteral("America/Phoenix"));
    QVERIFY(!QUrlQuery(WeatherService::forecastUrl(l, false)).hasQueryItem(QStringLiteral("temperature_unit")));
    const QUrl g = WeatherService::geocodingUrl(QStringLiteral(" San José "));
    QCOMPARE(g.host(), QStringLiteral("geocoding-api.open-meteo.com"));
    QCOMPARE(QUrlQuery(g).queryItemValue(QStringLiteral("name"), QUrl::FullyDecoded), QStringLiteral("San José"));
    QVERIFY(WeatherService::localeUsesFahrenheit(QLocale(QLocale::English, QLocale::UnitedStates)));
    QVERIFY(!WeatherService::localeUsesFahrenheit(QLocale(QLocale::German, QLocale::Germany)));
    QVERIFY(!WeatherService::localeUsesFahrenheit(QLocale::c()));
}

void TestWeather::cacheAndStaleness()
{
    const QDateTime t0 = fixtureNow();
    QVERIFY(!WeatherService::needsRefresh(t0, t0.addSecs(29 * 60)));
    QVERIFY(WeatherService::needsRefresh(t0, t0.addSecs(30 * 60)));
    QVERIFY(WeatherService::needsRefresh({}, t0));
    // fetched with a clock that was 7 h ahead: that isn't fresh for the next 7 h
    QVERIFY(WeatherService::needsRefresh(t0.addSecs(7 * 3600), t0));
    QVERIFY(WeatherService::isStale(t0.addSecs(7 * 3600), t0));
    QVERIFY(!WeatherService::needsRefresh(t0.addSecs(60), t0));
    QVERIFY(!WeatherService::isStale(t0, t0.addSecs(59 * 60)));
    QVERIFY(WeatherService::isStale(t0, t0.addSecs(61 * 60)));

    QTemporaryDir dir;
    const QString cfg = dir.filePath(QStringLiteral("cfg/weather.json")), cache = dir.filePath(QStringLiteral("cache/weather.json"));
    {
        WeatherService w(cfg, cache, nullptr);
        QVERIFY(!w.hasLocation());   // shipped default: no location
        QVERIFY(!w.hasData());
        w.setNow(t0);
        // a location without network: setLocation would fetch; write the config directly instead
        QFile c(cfg);
        QVERIFY(QDir().mkpath(QFileInfo(cfg).absolutePath()));
        QVERIFY(c.open(QIODevice::WriteOnly));
        c.write(R"({"name": "Phoenix", "region": "Arizona, United States", "timezone": "America/Phoenix",
                    "latitude": 33.44838, "longitude": -112.07404})");
    }
    WeatherService w(cfg, cache, nullptr);
    w.setNow(t0);
    QVERIFY(w.hasLocation());
    QCOMPARE(w.city(), QStringLiteral("Phoenix"));
    QVERIFY(!w.loadCache());   // nothing cached yet
    QSignalSpy spy(&w, &WeatherService::forecastChanged);
    w.storeForecast(fixture("open-meteo-forecast-phoenix.json"), t0.addSecs(-5 * 60));
    QVERIFY(spy.count() >= 1);
    QVERIFY(w.hasData());
    QVERIFY(!w.stale());
    QVERIFY(QFile::exists(cache));

    // a fresh instance (shell restart, offline) shows the cached forecast; later it turns stale but stays visible
    WeatherService again(cfg, cache, nullptr);
    again.setNow(t0.addSecs(3 * 3600));
    QVERIFY(again.loadCache());
    QVERIFY(again.hasData());
    QVERIFY(again.stale());
    QCOMPARE(again.current().value(QStringLiteral("temp")).toInt(), 50);   // 09:00 local (50.4) from the hourly data
    QCOMPARE(again.updated(), t0.addSecs(-5 * 60));

    // a cache for another place is ignored
    QFile c(cfg);
    QVERIFY(c.open(QIODevice::WriteOnly | QIODevice::Truncate));
    c.write(R"({"name": "Paris", "region": "France", "latitude": 48.85, "longitude": 2.35})");
    c.close();
    WeatherService other(cfg, cache, nullptr);
    other.setNow(t0);
    QVERIFY(!other.loadCache());
    QVERIFY(!other.hasData());
}

void TestWeather::locationPersistsAndClears()
{
    QTemporaryDir dir;
    const QString cfg = dir.filePath(QStringLiteral("weather.json")), cache = dir.filePath(QStringLiteral("cache.json"));
    WeatherService w(cfg, cache, nullptr);
    QSignalSpy spy(&w, &WeatherService::locationChanged);
    w.setLocation({});   // invalid: ignored
    QCOMPARE(spy.count(), 0);
    w.clearLocation();
    QVERIFY(!QFile::exists(cfg));
    QVERIFY(!w.hasLocation());
    // useDemoData needs the shell's resource; the test binary has none, so it must not invent a location
    w.useDemoData();
    QVERIFY(!w.hasLocation());
}

// org.shelf.Weather.Forecast: the widget's place, units and cache as JSON, and no fetch while that is fresh
void TestWeather::forecastForJarvis()
{
    QTemporaryDir dir;
    const QString cfg = dir.filePath(QStringLiteral("weather.json")), cache = dir.filePath(QStringLiteral("cache.json"));
    const auto ask = [](WeatherService &w) { return QJsonDocument::fromJson(WeatherLink(&w).Forecast().toUtf8()).object(); };
    {
        WeatherService none(cfg, cache, nullptr);
        QCOMPARE(ask(none).value(QStringLiteral("error")).toString(), QStringLiteral("no location"));
        QVERIFY(!none.loading());
    }
    QFile c(cfg);
    QVERIFY(c.open(QIODevice::WriteOnly));
    c.write(R"({"name": "Phoenix", "region": "Arizona, United States", "timezone": "America/Phoenix", "latitude": 33.44838, "longitude": -112.07404})");
    c.close();
    WeatherService w(cfg, cache, nullptr);
    w.setNow(fixtureNow());
    QCOMPARE(w.report().value(QStringLiteral("error")).toString(), QStringLiteral("no forecast yet"));
    w.storeForecast(fixture("open-meteo-forecast-phoenix.json"), fixtureNow().addSecs(-5 * 60));
    const QJsonObject o = ask(w);
    QVERIFY(!w.loading());   // fresh: nothing went out
    QVERIFY(!o.contains(QStringLiteral("error")));
    QCOMPARE(o.value(QStringLiteral("city")).toString(), QStringLiteral("Phoenix"));
    QCOMPARE(o.value(QStringLiteral("fahrenheit")).toBool(), w.fahrenheit());
    QCOMPARE(o.value(QStringLiteral("stale")).toBool(), false);
    QCOMPARE(o.value(QStringLiteral("current")).toObject().value(QStringLiteral("temp")).toInt(), w.current().value(QStringLiteral("temp")).toInt());
    QCOMPARE(o.value(QStringLiteral("hourly")).toArray().size(), w.hourly().size());
    QCOMPARE(o.value(QStringLiteral("daily")).toArray().size(), w.daily().size());
}

void TestWeather::batteryRows()
{
    // line power and absent batteries are skipped
    QVERIFY(BatteryDevices::deviceFromProperties({{QStringLiteral("Type"), 1u}, {QStringLiteral("Percentage"), 0.0}}).isEmpty());
    QVERIFY(BatteryDevices::deviceFromProperties({{QStringLiteral("Type"), 2u}, {QStringLiteral("IsPresent"), false},
                                                  {QStringLiteral("PowerSupply"), true}, {QStringLiteral("Percentage"), 50.0},
                                                  {QStringLiteral("State"), 2u}}).isEmpty());
    const QVariantMap laptop = BatteryDevices::deviceFromProperties(
        {{QStringLiteral("Type"), 2u}, {QStringLiteral("IsPresent"), true}, {QStringLiteral("PowerSupply"), true},
         {QStringLiteral("Percentage"), 81.6}, {QStringLiteral("State"), 1u}, {QStringLiteral("Model"), QString()}});
    QCOMPARE(laptop.value(QStringLiteral("name")).toString(), QStringLiteral("This Computer"));
    QCOMPARE(laptop.value(QStringLiteral("glyph")).toString(), QStringLiteral("laptopcomputer"));
    QCOMPARE(laptop.value(QStringLiteral("percent")).toInt(), 82);
    QVERIFY(laptop.value(QStringLiteral("charging")).toBool());
    QVERIFY(laptop.value(QStringLiteral("internal")).toBool());
    const QVariantMap buds = BatteryDevices::deviceFromProperties(
        {{QStringLiteral("Type"), 19u}, {QStringLiteral("Percentage"), 40.0}, {QStringLiteral("State"), 2u},
         {QStringLiteral("Model"), QStringLiteral("WH-1000XM4")}});
    QCOMPARE(buds.value(QStringLiteral("glyph")).toString(), QStringLiteral("headphones"));
    QVERIFY(!buds.value(QStringLiteral("charging")).toBool());
    const QVariantMap mouse = BatteryDevices::deviceFromProperties(
        {{QStringLiteral("Type"), 5u}, {QStringLiteral("Percentage"), 100.0}, {QStringLiteral("State"), 4u},
         {QStringLiteral("Model"), QStringLiteral("MX Master 3")}});
    QCOMPARE(mouse.value(QStringLiteral("glyph")).toString(), QStringLiteral("computermouse"));
    QVERIFY(mouse.value(QStringLiteral("full")).toBool());
    QVERIFY(BatteryDevices::deviceFromProperties({{QStringLiteral("Type"), 6u}, {QStringLiteral("Percentage"), 0.0},
                                                  {QStringLiteral("State"), 0u}}).isEmpty());   // no level reported
    QVariantList rows{mouse, buds, laptop};
    BatteryDevices::sortDevices(rows);
    QCOMPARE(rows.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("This Computer"));
    QCOMPARE(rows.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("MX Master 3"));
    // every glyph has a stand-in symbol
    for (uint t : {2u, 3u, 5u, 6u, 8u, 10u, 12u, 13u, 14u, 17u, 18u, 19u, 21u, 27u})
        for (bool ps : {true, false}) {
            const QString f = QStringLiteral(SHELF_TEST_DATA "/../../../shelfkit/symbols/") + BatteryDevices::glyphForType(t, ps) + QStringLiteral(".svg");
            QVERIFY2(QFile::exists(f), qPrintable(f));
        }
}

void TestWeather::photoScan()
{
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("Trips/2026/Summer")));
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral(".thumbnails")));
    for (const char *f : {"a.jpg", "b.PNG", "notes.txt", ".hidden.jpg", "Trips/c.webp", "Trips/2026/d.jpeg",
                          "Trips/2026/Summer/e.jpg", ".thumbnails/t.png"}) {
        QFile file(dir.filePath(QLatin1String(f)));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    const QStringList all = PhotoLibrary::scan(dir.path());
    QCOMPARE(all.size(), 5);
    QVERIFY(!all.join(u'\n').contains(QStringLiteral("thumbnails")));
    QVERIFY(!all.join(u'\n').contains(QStringLiteral("hidden")));
    QCOMPARE(PhotoLibrary::scan(dir.path(), 2).size(), 4);   // e.jpg is 3 folders deep
    QCOMPARE(PhotoLibrary::scan(dir.path(), 4, 2).size(), 2);
    QVERIFY(PhotoLibrary::scan(dir.filePath(QStringLiteral("missing"))).isEmpty());

    PhotoLibrary lib(dir.path(), nullptr);
    QCOMPARE(lib.count(), 0);
    QVERIFY(lib.photo(1).isEmpty());
    lib.acquire();
    QCOMPARE(lib.count(), 5);
    QVERIFY(lib.photo(1).isLocalFile());
    QVERIFY(all.contains(lib.photo(7).toLocalFile()));
    lib.release();
}

QTEST_GUILESS_MAIN(TestWeather)
#include "tst_weather.moc"
