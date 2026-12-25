// World Clock time-zone logic (Qt time zones): offsets vs the local zone across DST, day labels, labels for
// half-hour zones, the city table and search.
#include "worldclock.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestWorldClock : public QObject
{
    Q_OBJECT
    static QDateTime utc(int y, int mo, int d, int h, int mi = 0)
    {
        return QDateTime(QDate(y, mo, d), QTime(h, mi), QTimeZone::UTC);
    }
    const QLocale us{QLocale::English, QLocale::UnitedStates};
    const QLocale de{QLocale::German, QLocale::Germany};

private Q_SLOTS:
    void offsetLabels()
    {
        QCOMPARE(WorldClock::offsetLabel(180), u"+3HRS"_s);
        QCOMPARE(WorldClock::offsetLabel(-480), u"-8HRS"_s);
        QCOMPARE(WorldClock::offsetLabel(0), u"+0HRS"_s);
        QCOMPARE(WorldClock::offsetLabel(330), u"+5:30HRS"_s);
        QCOMPARE(WorldClock::offsetLabel(-570), u"-9:30HRS"_s);
    }

    void tokyoFromLosAngeles()
    {
        // 2026-01-15 20:00 UTC = 12:00 in Los Angeles (PST) = 05:00 next day in Tokyo
        const QVariantMap i = WorldClock::infoAt("Asia/Tokyo", utc(2026, 1, 15, 20), QTimeZone("America/Los_Angeles"), us);
        QVERIFY(i.value(u"valid"_s).toBool());
        QCOMPARE(i.value(u"hours"_s).toInt(), 5);
        QCOMPARE(i.value(u"offsetMinutes"_s).toInt(), 17 * 60);
        QCOMPARE(i.value(u"offset"_s).toString(), u"+17HRS"_s);
        QCOMPARE(i.value(u"day"_s).toString(), u"Tomorrow"_s);
        QCOMPARE(i.value(u"time"_s).toString(), u"5:00"_s);
        QCOMPARE(i.value(u"ampm"_s).toString(), u"AM"_s);
        QVERIFY(!i.value(u"daytime"_s).toBool());
        // the other way round
        const QVariantMap back = WorldClock::infoAt("America/Los_Angeles", utc(2026, 1, 15, 20), QTimeZone("Asia/Tokyo"), us);
        QCOMPARE(back.value(u"day"_s).toString(), u"Yesterday"_s);
        QCOMPARE(back.value(u"offset"_s).toString(), u"-17HRS"_s);
        QCOMPARE(back.value(u"time"_s).toString(), u"12:00"_s);
        QCOMPARE(back.value(u"ampm"_s).toString(), u"PM"_s);
        QVERIFY(back.value(u"daytime"_s).toBool());
    }

    void daylightSavingShiftsTheOffset()
    {
        // New York vs London: 5 h apart in January, 4 h in the US-only DST weeks of March, 5 h again in July
        const QTimeZone london("Europe/London");
        QCOMPARE(WorldClock::infoAt("America/New_York", utc(2026, 1, 10, 12), london, us).value(u"offsetMinutes"_s).toInt(), -300);
        QCOMPARE(WorldClock::infoAt("America/New_York", utc(2026, 3, 20, 12), london, us).value(u"offsetMinutes"_s).toInt(), -240);
        QCOMPARE(WorldClock::infoAt("America/New_York", utc(2026, 7, 1, 12), london, us).value(u"offsetMinutes"_s).toInt(), -300);
        // Sydney's DST runs the other half of the year
        const QTimeZone utcZone(QTimeZone::UTC);
        QCOMPARE(WorldClock::infoAt("Australia/Sydney", utc(2026, 1, 10, 0), utcZone, us).value(u"offset"_s).toString(), u"+11HRS"_s);
        QCOMPARE(WorldClock::infoAt("Australia/Sydney", utc(2026, 7, 10, 0), utcZone, us).value(u"offset"_s).toString(), u"+10HRS"_s);
        // non-whole-hour zones
        QCOMPARE(WorldClock::infoAt("Asia/Kolkata", utc(2026, 7, 10, 0), utcZone, us).value(u"offset"_s).toString(), u"+5:30HRS"_s);
        QCOMPARE(WorldClock::infoAt("Asia/Kathmandu", utc(2026, 7, 10, 0), utcZone, us).value(u"offset"_s).toString(), u"+5:45HRS"_s);
    }

    void sameZoneAnd24h()
    {
        const QVariantMap i = WorldClock::infoAt("Europe/Berlin", utc(2026, 7, 10, 13, 5), QTimeZone("Europe/Berlin"), de);
        QCOMPARE(i.value(u"offset"_s).toString(), u"+0HRS"_s);
        QCOMPARE(i.value(u"day"_s).toString(), u"Today"_s);
        QCOMPARE(i.value(u"time"_s).toString(), u"15:05"_s);   // CEST
        QCOMPARE(i.value(u"ampm"_s).toString(), QString());
        QVERIFY(!WorldClock::infoAt("Nowhere/Atlantis", utc(2026, 1, 1, 0), QTimeZone::UTC, us).value(u"valid"_s).toBool());
    }

    void cityTableZonesAreValid()
    {
        QVERIFY(WorldClock::cityTable().size() > 50);
        for (const QVariant &v : WorldClock::cityTable()) {
            const QString zone = v.toMap().value(u"zone"_s).toString();
            QVERIFY2(QTimeZone(zone.toLatin1()).isValid(), qPrintable(zone));
        }
        for (const QVariant &v : WorldClock::defaultCities())
            QVERIFY(QTimeZone(v.toMap().value(u"zone"_s).toString().toLatin1()).isValid());
    }

    void citiesFromConfig()
    {
        WorldClock w(nullptr);
        QCOMPARE(w.citiesFrom(QVariant()).size(), 4);   // unset: Cupertino, Tokyo, Sydney, Paris
        QCOMPARE(w.citiesFrom(QVariant()).first().toMap().value(u"name"_s).toString(), u"Cupertino"_s);
        const QVariantList mine{QVariantMap{{u"name"_s, u"Phoenix"_s}, {u"zone"_s, u"America/Phoenix"_s}},
                                QVariantMap{{u"name"_s, u"Bad"_s}, {u"zone"_s, u"Nowhere/Atlantis"_s}},
                                QVariantMap{{u"zone"_s, u"Asia/Ulaanbaatar"_s}}};
        const QVariantList got = w.citiesFrom(mine);
        QCOMPARE(got.size(), 2);   // invalid zones dropped
        QCOMPARE(got[1].toMap().value(u"name"_s).toString(), u"Ulaanbaatar"_s);   // name from the zone
        QVariantList many;
        for (int i = 0; i < 10; ++i)
            many << QVariantMap{{u"name"_s, u"X"_s}, {u"zone"_s, u"Europe/Paris"_s}};
        QCOMPARE(w.citiesFrom(many).size(), WorldClock::maxCities());
        QCOMPARE(w.citiesFrom(QVariantList()).size(), 4);   // emptied: the defaults
    }

    void search()
    {
        WorldClock w(nullptr);
        QVariantList r = w.search(u"tok"_s);
        QVERIFY(!r.isEmpty());
        QCOMPARE(r[0].toMap().value(u"name"_s).toString(), u"Tokyo"_s);
        QCOMPARE(r[0].toMap().value(u"zone"_s).toString(), u"Asia/Tokyo"_s);
        r = w.search(u"cupertino"_s);
        QCOMPARE(r[0].toMap().value(u"zone"_s).toString(), u"America/Los_Angeles"_s);
        // not in the table: found through the IANA zone ids
        r = w.search(u"ulaanbaatar"_s);
        QVERIFY(!r.isEmpty());
        QCOMPARE(r[0].toMap().value(u"zone"_s).toString(), u"Asia/Ulaanbaatar"_s);
        // prefix matches first ("San" -> San Francisco before ...São Paulo isn't a prefix of San)
        r = w.search(u"par"_s);
        QCOMPARE(r[0].toMap().value(u"name"_s).toString(), u"Paris"_s);
        QVERIFY(w.search(u"  "_s).isEmpty());
        QVERIFY(w.search(u"a"_s, 5).size() <= 5);
    }
};

QTEST_GUILESS_MAIN(TestWorldClock)
#include "tst_worldclock.moc"
