// What the Calendar widget lists: read from the file Jarvis' daemon replaces, noticed at once, never polled for.
#include "../backend/calendarevents.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestCalendarEvents : public QObject
{
    Q_OBJECT
    const QDateTime noon{QDate(2031, 3, 5), QTime(12, 0)};   // a Wednesday

    static QJsonObject timed(const QString &title, const QDateTime &a, const QDateTime &b)
    {
        return {{u"key"_s, title}, {u"title"_s, title}, {u"place"_s, u"Gym"_s}, {u"start"_s, double(a.toSecsSinceEpoch())}, {u"end"_s, double(b.toSecsSinceEpoch())},
                {u"day"_s, QJsonValue()}, {u"last_day"_s, QJsonValue()}};
    }
    static QJsonObject whole(const QString &title, const QString &a, const QString &b)
    {
        return {{u"key"_s, title}, {u"title"_s, title}, {u"place"_s, QString()}, {u"start"_s, QJsonValue()}, {u"end"_s, QJsonValue()}, {u"day"_s, a}, {u"last_day"_s, b}};
    }
    // as the daemon does it: another file, then renamed over
    static void put(const QString &file, const QJsonArray &events)
    {
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file + u".new"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{u"version"_s, 1}, {u"events"_s, events}}).toJson());
        f.close();
        QVERIFY(::rename(qPrintable(f.fileName()), qPrintable(file)) == 0);
    }
    static QStringList list(const CalendarEvents &c)
    {
        QStringList out;
        for (const auto &v : c.coming()) {
            const auto m = v.toMap();
            out << m[u"day"_s].toString() + u"|"_s + m[u"title"_s].toString() + u"|"_s + m[u"time"_s].toString();
        }
        return out;
    }

private Q_SLOTS:
    void whatIsNext()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"a/calendar/upcoming.json"_s);
        const QDate d = noon.date();
        put(file, {timed(u"Over"_s, noon.addSecs(-7200), noon), timed(u"Now"_s, noon.addSecs(-1800), noon.addSecs(1800)), timed(u"Later"_s, noon.addSecs(3 * 3600), noon.addSecs(4 * 3600)),
                   whole(u"Camp"_s, u"2031-03-03"_s, u"2031-03-05"_s), whole(u"Gone"_s, u"2031-03-03"_s, u"2031-03-04"_s), timed(u"Party"_s, QDateTime(d, QTime(21, 0)), QDateTime(d.addDays(1), QTime(1, 0))),
                   whole(u"Holiday"_s, u"2031-03-06"_s, u"2031-03-06"_s), timed(u"Friday"_s, QDateTime(d.addDays(2), QTime(9, 0)), QDateTime(d.addDays(2), QTime(9, 0))),
                   timed(u"Next week"_s, noon.addDays(7), noon.addDays(7))});
        CalendarEvents c(file);
        c.setNow(noon);
        QCOMPARE(list(c), (QStringList{u"Today|Camp|all-day"_s, u"Today|Now|11:30 AM – 12:30 PM"_s, u"Today|Later|3:00 – 4:00 PM"_s, u"Today|Party|9:00 PM"_s,
                                       u"Tomorrow|Holiday|all-day"_s, u"Friday|Friday|9:00 AM"_s}));
        c.setClock24h(true);
        QCOMPARE(list(c).at(2), u"Today|Later|15:00 – 16:00"_s);
        c.setNow(QDateTime(d.addDays(1), QTime(0, 30)));   // after midnight
        QCOMPARE(list(c).first(), u"Today|Holiday|all-day"_s);
        QCOMPARE(list(c).at(1), u"Today|Party|until 01:00"_s);
    }
    void changesShowAtOnce()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"never/made/calendar/upcoming.json"_s);
        CalendarEvents c(file);   // Jarvis has never run
        c.setNow(noon);
        QVERIFY(c.coming().isEmpty());
        QCOMPARE(QFile::permissions(QFileInfo(file).path()) & (QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther), QFile::Permissions{});
        QSignalSpy spy(&c, &CalendarEvents::changed);
        for (int i = 1; i <= 3; ++i) {   // the file is another one each time: the watch must not end with the first
            put(file, {timed(u"Run %1"_s.arg(i), noon.addSecs(3600), noon.addSecs(7200))});
            QTRY_COMPARE_WITH_TIMEOUT(list(c), QStringList{u"Today|Run %1|1:00 – 2:00 PM"_s.arg(i)}, 2000);
            QCOMPARE(spy.size(), i);
        }
        c.setNow(noon.addSecs(60));   // nothing different: the widget isn't drawn again
        QCOMPARE(spy.size(), 3);
        c.setNow(noon.addSecs(7200));   // over
        QCOMPARE(spy.size(), 4);
        QVERIFY(c.coming().isEmpty());
        c.setNow(noon);
        QVERIFY(QFile::remove(file));
        QTRY_VERIFY(c.coming().isEmpty());
    }
    void damagedFiles()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"upcoming.json"_s);
        for (const QByteArray &bytes : {QByteArray(), QByteArray("{"), QByteArray("[1,2]"), QByteArray("{\"events\": 4}"), QByteArray("{\"events\": [3, {}, {\"key\": \"1\"}, {\"key\":\"2\",\"start\":9e99,\"end\":-9e99}]}"),
                                        QByteArray("{\"events\": [{\"key\":\"1\",\"day\":\"soon\",\"last_day\":\"2031-03-05\"}]}"), QByteArray(CalendarEvents::MaxBytes + 1, ' ')}) {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size());
            f.close();
            CalendarEvents c(file);
            c.setNow(noon);
            QVERIFY(c.coming().isEmpty());
        }
    }
};

QTEST_GUILESS_MAIN(TestCalendarEvents)
#include "tst_calendarevents.moc"
