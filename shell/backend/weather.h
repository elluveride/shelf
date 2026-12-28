#pragma once
#include <QDBusContext>
#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;

// Weather for the Weather widget (IDEA.md 5.6): Open-Meteo forecast + geocoding (free, no key). The location is
// chosen by the user by city name in the widget's Edit "Weather" sheet (no IP geolocation) and kept in
// ~/.config/shelf/weather.json; there is no default location. The last forecast is cached in
// ~/.cache/shelf/weather.json, refreshed every 30 min while a Weather widget exists, and shown (marked stale)
// when the network is down. Units follow the locale (Fahrenheit for en_US). All parsing is static so tests can
// feed fixture JSON without network.
class WeatherService : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Weather)
    QML_SINGLETON
    Q_PROPERTY(bool hasLocation READ hasLocation NOTIFY locationChanged)
    Q_PROPERTY(QString city READ city NOTIFY locationChanged)
    Q_PROPERTY(QString region READ region NOTIFY locationChanged)        // "Arizona, United States"
    Q_PROPERTY(bool fahrenheit READ fahrenheit CONSTANT)
    Q_PROPERTY(bool hasData READ hasData NOTIFY forecastChanged)
    Q_PROPERTY(bool stale READ stale NOTIFY forecastChanged)             // older than an hour (offline)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY loadingChanged)
    Q_PROPERTY(QDateTime updated READ updated NOTIFY forecastChanged)
    // {temp, code, isDay, symbol, condition, high, low, sky} (sky = card background: clear/night/cloudy/...)
    Q_PROPERTY(QVariantMap current READ current NOTIFY forecastChanged)
    // next hours from the current one: [{label, temp, symbol, isDay}]
    Q_PROPERTY(QVariantList hourly READ hourly NOTIFY forecastChanged)
    // today first: [{label, low, high, symbol, condition}]; weekLow/weekHigh frame the range bars
    Q_PROPERTY(QVariantList daily READ daily NOTIFY forecastChanged)
    Q_PROPERTY(qreal weekLow READ weekLow NOTIFY forecastChanged)
    Q_PROPERTY(qreal weekHigh READ weekHigh NOTIFY forecastChanged)
    // city search for the edit sheet: [{name, region, latitude, longitude, timezone}]
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY resultsChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY resultsChanged)

public:
    struct Location {
        QString name, region, timezone;
        double latitude = 0, longitude = 0;
        bool valid() const { return !name.isEmpty(); }
    };
    struct Forecast {
        bool ok = false;
        QString error;
        QVariantMap current;
        QVariantList hourly, daily;
        double weekLow = 0, weekHigh = 0;
    };

    explicit WeatherService(QObject *parent);
    // tests: explicit files, no network unless refresh() is called
    WeatherService(const QString &configFile, const QString &cacheFile, QObject *parent);
    static WeatherService *create(QQmlEngine *, QJSEngine *);

    // WMO weather interpretation code -> SF Symbol name (Shelf stand-ins in shelfkit/symbols) / text / card sky
    static QString symbolFor(int code, bool isDay);
    static QString conditionFor(int code, bool isDay);
    static QString skyFor(int code, bool isDay);
    // Open-Meteo forecast JSON -> what the widget shows, as seen at `now` (UTC; the JSON's utc_offset_seconds
    // gives the location's local time). hours = hourly entries from the current hour on.
    static Forecast parseForecast(const QByteArray &json, const QDateTime &now, bool use24h = false, int hours = 6);
    static QVariantList parseGeocoding(const QByteArray &json);
    static QUrl forecastUrl(const Location &loc, bool fahrenheit);
    static QUrl geocodingUrl(const QString &query);
    static bool isStale(const QDateTime &fetched, const QDateTime &now) { return !fetched.isValid() || fetched.secsTo(now) > StaleSecs || fetched.secsTo(now) < -AheadSecs; }
    static bool needsRefresh(const QDateTime &fetched, const QDateTime &now) { return !fetched.isValid() || fetched.secsTo(now) >= RefreshSecs || fetched.secsTo(now) < -AheadSecs; }
    static bool localeUsesFahrenheit(const QLocale &l);
    static constexpr int RefreshSecs = 30 * 60;
    static constexpr int StaleSecs = 60 * 60;
    static constexpr int RetrySecs = 5 * 60;
    static constexpr int AheadSecs = 5 * 60;   // fetched "later than now": the clock was wrong then, or is now

    bool hasLocation() const { return m_loc.valid(); }
    QString city() const { return m_loc.name; }
    QString region() const { return m_loc.region; }
    bool fahrenheit() const { return m_fahrenheit; }
    bool hasData() const { return m_forecast.ok; }
    bool stale() const { return m_forecast.ok && isStale(m_fetched, now()); }
    bool loading() const { return m_reply != nullptr; }
    QString error() const { return m_error; }
    QDateTime updated() const { return m_fetched; }
    QVariantMap current() const { return m_forecast.current; }
    QVariantList hourly() const { return m_forecast.hourly; }
    QVariantList daily() const { return m_forecast.daily; }
    qreal weekLow() const { return m_forecast.weekLow; }
    qreal weekHigh() const { return m_forecast.weekHigh; }
    QVariantList results() const { return m_results; }
    bool searching() const { return m_search != nullptr; }
    QString searchError() const { return m_searchError; }

    // widgets hold the service while they exist: refreshes run only then
    Q_INVOKABLE void acquire();
    Q_INVOKABLE void release();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void search(const QString &query);
    // a row of results (or any {name, region, latitude, longitude, timezone})
    Q_INVOKABLE void setLocation(const QVariantMap &place);
    Q_INVOKABLE void clearLocation();
    // --demo screenshots: a bundled fixture forecast for "Cupertino" (never written to disk)
    Q_INVOKABLE void useDemoData();

    // tests
    void setNow(const QDateTime &utc) { m_fixedNow = utc; }
    QDateTime now() const { return m_fixedNow.isValid() ? m_fixedNow : QDateTime::currentDateTimeUtc(); }
    bool loadCache();   // re-reads the cache file; true when it matched the location and parsed
    void storeForecast(const QByteArray &json, const QDateTime &fetchedUtc);   // what a successful fetch does

Q_SIGNALS:
    void locationChanged();
    void forecastChanged();
    void loadingChanged();
    void resultsChanged();

public:
    // looks again at when the next forecast is due, by the time of day (after the computer slept)
    void schedule();
    void clockJumped();
    // the shell's own, if something shows the weather; nullptr otherwise
    static WeatherService *running();

    QVariantMap report() const;   // everything a client needs, for WeatherLink

private:
    void loadLocation();
    void saveLocation() const;
    void reparse();
    QNetworkAccessManager *net();
    QString m_configFile, m_cacheFile;
    Location m_loc;
    bool m_fahrenheit = false;
    bool m_use24h = false;
    bool m_demo = false;
    QByteArray m_raw;          // last forecast JSON (re-parsed as time passes so "now" moves on)
    QDateTime m_fetched, m_fixedNow;
    Forecast m_forecast;
    QString m_error, m_searchError;
    QVariantList m_results;
    QTimer m_timer;            // next refresh
    QTimer m_tick;             // re-parse on the hour so the hourly row advances
    int m_users = 0;
    QNetworkAccessManager *m_net = nullptr;
    QPointer<QNetworkReply> m_reply, m_search;
};

// org.shelf.Weather on /Weather (the shell's bus name): Forecast() -> JSON for Jarvis, from the very service the widget shows, with its
// location, source, units and cache. Nothing is fetched unless somebody asks and the last forecast is older than the widget would keep.
class WeatherLink : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Weather")
public:
    explicit WeatherLink(WeatherService *service = nullptr, QObject *parent = nullptr) : QObject(parent), m_service(service) {}
public Q_SLOTS:
    Q_SCRIPTABLE QString Forecast();

private:
    WeatherService *m_service;
};
