#include "converter.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace
{
struct Unit {
    const char *category, *id, *name, *symbol;
    const char *factor;      // one of it in the category's own unit: a decimal, a fraction of two, or .../pi
};
// In the order they are listed; the first two of a category are what it opens with. The kelvins of a temperature are
// (x + zero) x factor; litres per 100 km are 100 / (km per litre). A year has 365.25 days, a cup is the US cup.
const Unit kUnits[] = {
    {"angle", "deg", "Degrees", "°", "1"},
    {"angle", "rad", "Radians", "rad", "180/pi"},
    {"angle", "grad", "Gradians", "grad", "0.9"},
    {"angle", "arcmin", "Arcminutes", "′", "1/60"},
    {"angle", "arcsec", "Arcseconds", "″", "1/3600"},
    {"angle", "rev", "Revolutions", "rev", "360"},
    {"area", "ft2", "Square Feet", "ft²", "0.09290304"},
    {"area", "m2", "Square Meters", "m²", "1"},
    {"area", "in2", "Square Inches", "in²", "0.00064516"},
    {"area", "yd2", "Square Yards", "yd²", "0.83612736"},
    {"area", "acre", "Acres", "ac", "4046.8564224"},
    {"area", "mi2", "Square Miles", "mi²", "2589988.110336"},
    {"area", "cm2", "Square Centimeters", "cm²", "0.0001"},
    {"area", "mm2", "Square Millimeters", "mm²", "0.000001"},
    {"area", "ha", "Hectares", "ha", "10000"},
    {"area", "km2", "Square Kilometers", "km²", "1000000"},
    {"data", "GB", "Gigabytes", "GB", "8e9"},
    {"data", "MB", "Megabytes", "MB", "8e6"},
    {"data", "bit", "Bits", "bit", "1"},
    {"data", "byte", "Bytes", "B", "8"},
    {"data", "kbit", "Kilobits", "kbit", "1000"},
    {"data", "kB", "Kilobytes", "kB", "8000"},
    {"data", "Mbit", "Megabits", "Mbit", "1e6"},
    {"data", "Gbit", "Gigabits", "Gbit", "1e9"},
    {"data", "TB", "Terabytes", "TB", "8e12"},
    {"data", "PB", "Petabytes", "PB", "8e15"},
    {"data", "KiB", "Kibibytes", "KiB", "8192"},
    {"data", "MiB", "Mebibytes", "MiB", "8388608"},
    {"data", "GiB", "Gibibytes", "GiB", "8589934592"},
    {"data", "TiB", "Tebibytes", "TiB", "8796093022208"},
    {"energy", "kcal", "Kilocalories", "kcal", "4184"},
    {"energy", "kJ", "Kilojoules", "kJ", "1000"},
    {"energy", "J", "Joules", "J", "1"},
    {"energy", "cal", "Calories", "cal", "4.184"},
    {"energy", "Wh", "Watt-Hours", "Wh", "3600"},
    {"energy", "kWh", "Kilowatt-Hours", "kWh", "3600000"},
    {"energy", "BTU", "British Thermal Units", "BTU", "1055.05585262"},
    {"energy", "ftlb", "Foot-Pounds", "ft·lb", "1.3558179483314004"},
    {"energy", "eV", "Electronvolts", "eV", "1.602176634e-19"},
    {"force", "lbf", "Pounds-Force", "lbf", "4.4482216152605"},
    {"force", "N", "Newtons", "N", "1"},
    {"force", "kN", "Kilonewtons", "kN", "1000"},
    {"force", "kgf", "Kilograms-Force", "kgf", "9.80665"},
    {"force", "dyn", "Dynes", "dyn", "0.00001"},
    {"fuel", "mpg", "Miles per Gallon", "mpg", "1.609344/3.785411784"},
    {"fuel", "L100km", "Liters per 100 Kilometers", "L/100km", "100"},
    {"fuel", "kmL", "Kilometers per Liter", "km/L", "1"},
    {"fuel", "mpgimp", "Miles per Imperial Gallon", "mpg UK", "1.609344/4.54609"},
    {"length", "mi", "Miles", "mi", "1609.344"},
    {"length", "km", "Kilometers", "km", "1000"},
    {"length", "in", "Inches", "in", "0.0254"},
    {"length", "ft", "Feet", "ft", "0.3048"},
    {"length", "yd", "Yards", "yd", "0.9144"},
    {"length", "mm", "Millimeters", "mm", "0.001"},
    {"length", "cm", "Centimeters", "cm", "0.01"},
    {"length", "m", "Meters", "m", "1"},
    {"length", "nmi", "Nautical Miles", "nmi", "1852"},
    {"length", "fur", "Furlongs", "fur", "201.168"},
    {"length", "ftm", "Fathoms", "ftm", "1.8288"},
    {"length", "um", "Micrometers", "µm", "0.000001"},
    {"length", "nm", "Nanometers", "nm", "1e-9"},
    {"length", "au", "Astronomical Units", "au", "149597870700"},
    {"length", "ly", "Light-Years", "ly", "9460730472580800"},
    {"power", "hp", "Horsepower", "hp", "745.69987158227022"},
    {"power", "kW", "Kilowatts", "kW", "1000"},
    {"power", "W", "Watts", "W", "1"},
    {"power", "MW", "Megawatts", "MW", "1000000"},
    {"power", "PS", "Metric Horsepower", "PS", "735.49875"},
    {"power", "BTUh", "BTUs per Hour", "BTU/h", "1055.05585262/3600"},
    {"pressure", "psi", "Pounds per Square Inch", "psi", "4.4482216152605/0.00064516"},
    {"pressure", "kPa", "Kilopascals", "kPa", "1000"},
    {"pressure", "Pa", "Pascals", "Pa", "1"},
    {"pressure", "hPa", "Hectopascals", "hPa", "100"},
    {"pressure", "bar", "Bars", "bar", "100000"},
    {"pressure", "mbar", "Millibars", "mbar", "100"},
    {"pressure", "atm", "Atmospheres", "atm", "101325"},
    {"pressure", "mmHg", "Millimeters of Mercury", "mmHg", "133.322387415"},
    {"pressure", "inHg", "Inches of Mercury", "inHg", "3386.388640341"},
    {"speed", "mph", "Miles per Hour", "mph", "0.44704"},
    {"speed", "kmh", "Kilometers per Hour", "km/h", "1000/3600"},
    {"speed", "mps", "Meters per Second", "m/s", "1"},
    {"speed", "fps", "Feet per Second", "ft/s", "0.3048"},
    {"speed", "kn", "Knots", "kn", "1852/3600"},
    {"temperature", "F", "Fahrenheit", "°F", "5/9"},
    {"temperature", "C", "Celsius", "°C", "1"},
    {"temperature", "K", "Kelvin", "K", "1"},
    {"time", "min", "Minutes", "min", "60"},
    {"time", "s", "Seconds", "s", "1"},
    {"time", "h", "Hours", "hr", "3600"},
    {"time", "d", "Days", "day", "86400"},
    {"time", "wk", "Weeks", "wk", "604800"},
    {"time", "yr", "Years", "yr", "31557600"},
    {"time", "ms", "Milliseconds", "ms", "0.001"},
    {"time", "us", "Microseconds", "µs", "0.000001"},
    {"time", "ns", "Nanoseconds", "ns", "1e-9"},
    {"volume", "gal", "Gallons", "gal", "3.785411784"},
    {"volume", "L", "Liters", "L", "1"},
    {"volume", "floz", "Fluid Ounces", "fl oz", "0.0295735295625"},
    {"volume", "cup", "Cups", "cup", "0.2365882365"},
    {"volume", "pt", "Pints", "pt", "0.473176473"},
    {"volume", "qt", "Quarts", "qt", "0.946352946"},
    {"volume", "tsp", "Teaspoons", "tsp", "0.00492892159375"},
    {"volume", "tbsp", "Tablespoons", "tbsp", "0.01478676478125"},
    {"volume", "mL", "Milliliters", "mL", "0.001"},
    {"volume", "m3", "Cubic Meters", "m³", "1000"},
    {"volume", "ft3", "Cubic Feet", "ft³", "28.316846592"},
    {"volume", "in3", "Cubic Inches", "in³", "0.016387064"},
    {"volume", "galimp", "Imperial Gallons", "gal UK", "4.54609"},
    {"volume", "ptimp", "Imperial Pints", "pt UK", "0.56826125"},
    {"weight", "lb", "Pounds", "lb", "0.45359237"},
    {"weight", "kg", "Kilograms", "kg", "1"},
    {"weight", "oz", "Ounces", "oz", "0.028349523125"},
    {"weight", "g", "Grams", "g", "0.001"},
    {"weight", "mg", "Milligrams", "mg", "0.000001"},
    {"weight", "t", "Metric Tons", "t", "1000"},
    {"weight", "ton", "US Tons", "ton", "907.18474"},
    {"weight", "st", "Stones", "st", "6.35029318"},
    {"weight", "ct", "Carats", "ct", "0.0002"},
    {"weight", "ozt", "Troy Ounces", "oz t", "0.0311034768"},
};
const struct { const char *id, *name; } kCategories[] = {{"angle", "Angle"}, {"area", "Area"}, {"currency", "Currency"}, {"data", "Data"}, {"energy", "Energy"}, {"force", "Force"}, {"fuel", "Fuel"}, {"length", "Length"}, {"power", "Power"}, {"pressure", "Pressure"}, {"speed", "Speed"}, {"temperature", "Temperature"}, {"time", "Time"}, {"volume", "Volume"}, {"weight", "Weight"}};
const struct { const char *code, *name; } kCurrencies[] = {
    {"USD", "US Dollar"},
    {"EUR", "Euro"},
    {"AUD", "Australian Dollar"},
    {"BRL", "Brazilian Real"},
    {"GBP", "British Pound"},
    {"BGN", "Bulgarian Lev"},
    {"CAD", "Canadian Dollar"},
    {"CNY", "Chinese Yuan"},
    {"CZK", "Czech Koruna"},
    {"DKK", "Danish Krone"},
    {"HKD", "Hong Kong Dollar"},
    {"HUF", "Hungarian Forint"},
    {"ISK", "Icelandic Króna"},
    {"INR", "Indian Rupee"},
    {"IDR", "Indonesian Rupiah"},
    {"ILS", "Israeli New Shekel"},
    {"JPY", "Japanese Yen"},
    {"MYR", "Malaysian Ringgit"},
    {"MXN", "Mexican Peso"},
    {"NZD", "New Zealand Dollar"},
    {"NOK", "Norwegian Krone"},
    {"PHP", "Philippine Peso"},
    {"PLN", "Polish Złoty"},
    {"RON", "Romanian Leu"},
    {"SGD", "Singapore Dollar"},
    {"ZAR", "South African Rand"},
    {"KRW", "South Korean Won"},
    {"SEK", "Swedish Krona"},
    {"CHF", "Swiss Franc"},
    {"THB", "Thai Baht"},
    {"TRY", "Turkish Lira"},
};
constexpr qint64 kRatesFreshSec = 12 * 3600;     // the bank writes one file each working day
constexpr qint64 kRatesMaxBytes = 1 << 20;

const Unit *find(const QString &id)
{
    static const QHash<QString, const Unit *> all = [] {
        QHash<QString, const Unit *> h;
        for (const Unit &u : kUnits)
            h.insert(QString::fromLatin1(u.id), &u);
        return h;
    }();
    return all.value(id);
}

const char *currencyName(const QString &code)
{
    for (const auto &c : kCurrencies)
        if (code == QLatin1StringView(c.code))
            return c.name;
    return nullptr;
}

Num factor(const Unit &u)
{
    const QString s = QString::fromLatin1(u.factor);
    const Num top = Num::parse(s.section(u'/', 0, 0));
    if (!s.contains(u'/'))
        return top;
    const QString under = s.section(u'/', 1);
    return top / (under == u"pi" ? Num::pi() : Num::parse(under));
}

Num zeroOf(const QString &id)
{
    return id == u"C" ? Num::parse(u"273.15"_s) : id == u"F" ? Num::parse(u"459.67"_s) : Num(0);
}

QString tr(const char *s) { return QCoreApplication::translate("Converter", s); }
}

Converter::Converter(QObject *parent)
    : QObject(parent)
    , m_cache(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/calculator/rates.xml"_s)
{
    restore(u"mi"_s, u"km"_s);
}

void Converter::setEngine(CalcEngine *e)
{
    if (m_engine == e)
        return;
    if (m_engine)
        disconnect(m_engine, nullptr, this, nullptr);
    m_engine = e;
    if (e)
        connect(e, &CalcEngine::changed, this, &Converter::changed);
    Q_EMIT changed();
}

QString Converter::categoryOf(const QString &unit)
{
    if (const Unit *u = find(unit))
        return QString::fromLatin1(u->category);
    return currencyName(unit) ? u"currency"_s : QString();
}

QString Converter::category() const { return categoryOf(m_unit[0]); }

QVariantList Converter::categories() const
{
    QVariantList out;
    for (const auto &c : kCategories)
        out.append(QVariantMap{{u"id"_s, QString::fromLatin1(c.id)}, {u"name"_s, tr(c.name)}});
    return out;
}

QVariantList Converter::units(const QString &category) const
{
    QVariantList out;
    if (category == u"currency") {
        for (const auto &c : kCurrencies)
            if (const QString code = QString::fromLatin1(c.code); m_perEuro.isEmpty() || m_perEuro.contains(code))
                out.append(QVariantMap{{u"id"_s, code}, {u"name"_s, tr(c.name)}, {u"symbol"_s, code}});
        return out;
    }
    for (const Unit &u : kUnits)
        if (category == QLatin1StringView(u.category))
            out.append(QVariantMap{{u"id"_s, QString::fromLatin1(u.id)}, {u"name"_s, tr(u.name)}, {u"symbol"_s, QString::fromUtf8(u.symbol)}});
    return out;
}

QString Converter::symbol(const QString &unit) const
{
    const Unit *u = find(unit);
    return u ? QString::fromUtf8(u->symbol) : unit;
}

QString Converter::name(const QString &unit) const
{
    const Unit *u = find(unit);
    const char *n = u ? u->name : currencyName(unit);
    return n ? tr(n) : unit;
}

bool Converter::restore(const QString &from, const QString &to)
{
    const QString c = categoryOf(from);
    if (c.isEmpty() || categoryOf(to) != c)
        return false;
    m_unit[0] = from;
    m_unit[1] = to;
    m_last.insert(c, {from, to});
    if (c == u"currency")
        needRates();
    Q_EMIT changed();
    return true;
}

void Converter::setUnit(int row, const QString &unit)
{
    const QString c = categoryOf(unit);
    if (c.isEmpty() || (row != 0 && row != 1))
        return;
    QString other = m_unit[1 - row];
    if (other == unit) {                  // both the same says nothing: they change places
        other = m_unit[row];
    } else if (c != category()) {
        const auto list = units(c);
        const auto id = [&list](int i) { return list.at(i).toMap().value(u"id"_s).toString(); };
        const auto was = m_last.value(c, {id(0), id(1)});
        other = row == 0 ? was.second : was.first;
        if (other == unit)
            other = row == 0 ? was.first : was.second;
        if (other == unit)
            other = id(0) == unit ? id(1) : id(0);
    }
    row == 0 ? restore(unit, other) : restore(other, unit);
}

void Converter::swap() { restore(m_unit[1], m_unit[0]); }

void Converter::setRow(int row)
{
    if (row == m_row || (row != 0 && row != 1))
        return;
    if (m_engine) {
        const Num v = convert(m_engine->currentValue(), m_unit[m_row], m_unit[row]);
        m_row = row;
        if (v.ok())
            m_engine->take(v);
    }
    m_row = row;
    Q_EMIT changed();
}

Num Converter::convert(const Num &v, const QString &from, const QString &to) const
{
    const QString c = categoryOf(from);
    if (!v.ok() || c.isEmpty() || c != categoryOf(to))
        return Num::error();
    if (from == to)
        return v;
    if (c == u"currency") {
        const Num a = m_perEuro.value(from, Num::error()), b = m_perEuro.value(to, Num::error());
        return a.ok() && b.ok() ? v / a * b : Num::error();
    }
    const Num a = factor(*find(from)), b = factor(*find(to));
    if (c == u"fuel") {
        const Num kmPerLitre = from == u"L100km" ? a / v : v * a;
        return to == u"L100km" ? b / kmPerLitre : kmPerLitre / b;
    }
    if (c == u"temperature")
        return (v + zeroOf(from)) * a / b - zeroOf(to);
    return v * a / b;
}

QString Converter::shown(int row) const
{
    if (!m_engine)
        return {};
    if (row == m_row)
        return m_engine->display();
    const bool currency = category() == u"currency";
    if (currency && m_perEuro.isEmpty())
        return u"\u2014"_s;
    const Num v = convert(m_engine->currentValue(), m_unit[m_row], m_unit[row]);
    if (currency && v.ok() && !v.isZero()) {   // two places, like money; more only where they would say 0
        const Num cents = Num::parse((v.sign() < 0 ? u"-"_s : QString()) + v.fixed(2));
        if (!cents.isZero())
            return m_engine->format(cents);
    }
    return m_engine->format(v);
}

// ---------------------------------------------------------------- exchange rates
QString Converter::rates() const { return !m_perEuro.isEmpty() ? u"ready"_s : m_loading ? u"loading"_s : u"offline"_s; }

QString Converter::status() const
{
    if (category() != u"currency")
        return {};
    if (!m_perEuro.isEmpty())
        return tr("Rates from %1").arg(QLocale().toString(m_ratesOf, QLocale::ShortFormat));
    return m_loading ? tr("Getting rates\u2026") : tr("Currency needs the internet.");
}

bool Converter::readRates(const QByteArray &xml)
{
    QHash<QString, Num> per{{u"EUR"_s, Num(1)}};
    QDate day;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        if (r.readNext() != QXmlStreamReader::StartElement || r.name() != u"Cube")
            continue;
        const auto a = r.attributes();
        if (a.hasAttribute(u"time"_s))
            day = QDate::fromString(a.value(u"time"_s).toString(), Qt::ISODate);
        const QString code = a.value(u"currency"_s).toString();
        const Num rate = Num::parse(a.value(u"rate"_s).toString());
        if (currencyName(code) && rate.ok() && rate.sign() > 0)
            per.insert(code, rate);
    }
    if (r.hasError() || !day.isValid() || per.size() < 2)
        return false;
    m_perEuro = per;
    m_ratesOf = day;
    return true;
}

void Converter::loadCache()
{
    if (std::exchange(m_cacheRead, true))
        return;
    QFile f(m_cache);
    if (f.open(QIODevice::ReadOnly) && f.size() <= kRatesMaxBytes && readRates(f.readAll()))
        m_fetched = QFileInfo(f).lastModified().toSecsSinceEpoch();
}

void Converter::needRates()
{
    loadCache();
    const qint64 age = QDateTime::currentSecsSinceEpoch() - m_fetched;
    if (m_perEuro.isEmpty() || age < 0 || age > kRatesFreshSec)
        refresh();
}

void Converter::refresh()
{
    if (m_loading)
        return;
    m_loading = true;
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    const QString test = qEnvironmentVariable("SHELF_CALCULATOR_RATES");
    QNetworkRequest req(QUrl(test.isEmpty() ? u"https://www.ecb.europa.eu/stats/eurofxref/eurofxref-daily.xml"_s : test));
    req.setTransferTimeout(15000);
    req.setHeader(QNetworkRequest::UserAgentHeader, u"Shelf Calculator"_s);
    auto *reply = m_net->get(req);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) { if (got > kRatesMaxBytes) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_loading = false;
        const QByteArray xml = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        if (!xml.isEmpty() && readRates(xml)) {
            m_fetched = QDateTime::currentSecsSinceEpoch();
            QDir().mkpath(QFileInfo(m_cache).absolutePath());
            QSaveFile f(m_cache);
            if (f.open(QIODevice::WriteOnly) && f.write(xml) == xml.size())
                f.commit();
        }
        Q_EMIT changed();
    });
    Q_EMIT changed();
}
