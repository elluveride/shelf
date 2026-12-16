#include <QJSEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "widgets.h"

class TestWidgets : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void defaultsWhenNoFile();
    void addAutoPlacesWithoutOverlap();
    void addSnapsToNearestFreeCell();
    void resizeKeepsOrMoves();
    void moveSnapsAndRejectsOverlap();
    void removeAndNcOrder();
    void persistsAcrossInstances();
    void rejectsUnknownAndUnsupported();
    void corruptFileFallsBack();
    void procParsing();
    void configPersistsAndEditable();
    void listConfigFromQmlPersists();
};

void TestWidgets::defaultsWhenNoFile()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("widgets.json")), nullptr);
    QCOMPARE(m.count(), 4);
    const auto nc = m.ncWidgets();
    QCOMPARE(nc.size(), 2);
    QCOMPARE(nc.at(0).toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("calendar"));
    QCOMPARE(nc.at(1).toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("weather"));
    int desk = 0;
    for (const auto &w : m.items())
        if (w.place == QLatin1String("desktop")) {
            ++desk;
            QCOMPARE(w.size, QStringLiteral("small"));
            QCOMPARE(w.row, 0);
        }
    QCOMPARE(desk, 2);
    QCOMPARE(WidgetsModel::cells(QStringLiteral("xlarge")), QSize(4, 2));
    QCOMPARE(WidgetsModel::cells(QStringLiteral("medium")), QSize(2, 1));
}

void TestWidgets::addAutoPlacesWithoutOverlap()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("w.json")), nullptr);
    m.setGridColumns(4);
    m.setGridRows(3);
    QSignalSpy spy(&m, &WidgetsModel::changed);
    const int clock = m.add(QStringLiteral("clock"), QStringLiteral("small"), QStringLiteral("desktop"));
    QVERIFY(clock > 0);
    QCOMPARE(m.get(clock).value(QStringLiteral("col")).toInt(), 2);   // next to calendar(0,0) + weather(1,0)
    QCOMPARE(m.get(clock).value(QStringLiteral("row")).toInt(), 0);
    // a medium no longer fits in row 0 (one free cell left) -> row 1
    const int med = m.add(QStringLiteral("calendar"), QStringLiteral("medium"), QStringLiteral("desktop"));
    QCOMPARE(m.get(med).value(QStringLiteral("row")).toInt(), 1);
    QCOMPARE(m.get(med).value(QStringLiteral("col")).toInt(), 0);
    QCOMPARE(spy.count(), 2);
}

void TestWidgets::addSnapsToNearestFreeCell()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("w.json")), nullptr);
    // drop on top of the calendar at (0,0): nearest free is (0,1)
    const int id = m.add(QStringLiteral("clock"), QString(), QStringLiteral("desktop"), 0, 0);
    QCOMPARE(m.get(id).value(QStringLiteral("size")).toString(), QStringLiteral("small"));
    QCOMPARE(m.get(id).value(QStringLiteral("col")).toInt(), 0);
    QCOMPARE(m.get(id).value(QStringLiteral("row")).toInt(), 1);
    // far outside the grid clamps into it
    const int far = m.add(QStringLiteral("system"), QStringLiteral("small"), QStringLiteral("desktop"), 99, 99);
    QCOMPARE(m.get(far).value(QStringLiteral("col")).toInt(), m.gridColumns() - 1);
    QCOMPARE(m.get(far).value(QStringLiteral("row")).toInt(), m.gridRows() - 1);
}

void TestWidgets::resizeKeepsOrMoves()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("w.json")), nullptr);
    int weather = -1, calendar = -1;
    for (const auto &w : m.items())
        if (w.place == QLatin1String("desktop"))
            (w.kind == QLatin1String("weather") ? weather : calendar) = w.uid;
    // weather (1,0) -> medium needs (1..2,0): free, stays
    QVERIFY(m.resize(weather, QStringLiteral("medium")));
    QCOMPARE(m.get(weather).value(QStringLiteral("col")).toInt(), 1);
    QCOMPARE(m.get(weather).value(QStringLiteral("cols")).toInt(), 2);
    // calendar (0,0) -> large needs (0..1, 0..1): (1,0) is taken -> moves to the nearest free 2x2
    QVERIFY(m.resize(calendar, QStringLiteral("large")));
    const QRect r(m.get(calendar).value(QStringLiteral("col")).toInt(), m.get(calendar).value(QStringLiteral("row")).toInt(), 2, 2);
    QVERIFY(!r.intersects(QRect(1, 0, 2, 1)));
    // unsupported sizes are refused
    QVERIFY(!m.resize(weather, QStringLiteral("xlarge")));
    QVERIFY(!m.resize(weather, QStringLiteral("medium")));   // unchanged
}

void TestWidgets::moveSnapsAndRejectsOverlap()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("w.json")), nullptr);
    int weather = -1;
    for (const auto &w : m.items())
        if (w.place == QLatin1String("desktop") && w.kind == QLatin1String("weather"))
            weather = w.uid;
    QVERIFY(m.move(weather, 3, 2));
    QCOMPARE(m.get(weather).value(QStringLiteral("col")).toInt(), 3);
    QCOMPARE(m.get(weather).value(QStringLiteral("row")).toInt(), 2);
    // onto the calendar: lands next to it instead
    QVERIFY(m.move(weather, 0, 0));
    const QPoint p(m.get(weather).value(QStringLiteral("col")).toInt(), m.get(weather).value(QStringLiteral("row")).toInt());
    QVERIFY(p != QPoint(0, 0));
    QCOMPARE(std::abs(p.x()) + std::abs(p.y()), 1);
}

void TestWidgets::removeAndNcOrder()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("w.json")), nullptr);
    const int clock = m.add(QStringLiteral("clock"), QStringLiteral("medium"), QStringLiteral("nc"));
    auto nc = m.ncWidgets();
    QCOMPARE(nc.size(), 3);
    QCOMPARE(nc.last().toMap().value(QStringLiteral("uid")).toInt(), clock);
    QVERIFY(m.reorder(clock, 0));
    QCOMPARE(m.ncWidgets().first().toMap().value(QStringLiteral("uid")).toInt(), clock);
    const int first = m.ncWidgets().at(1).toMap().value(QStringLiteral("uid")).toInt();
    QVERIFY(m.remove(first));
    nc = m.ncWidgets();
    QCOMPARE(nc.size(), 2);
    QCOMPARE(nc.at(1).toMap().value(QStringLiteral("order")).toInt(), 1);
    QVERIFY(!m.remove(first));
    QVERIFY(m.add(QStringLiteral("clock"), QStringLiteral("xlarge"), QStringLiteral("nc")) < 0);
}

void TestWidgets::persistsAcrossInstances()
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("sub/widgets.json"));
    int clock;
    {
        WidgetsModel m(file, nullptr);
        clock = m.add(QStringLiteral("clock"), QStringLiteral("small"), QStringLiteral("desktop"), 4, 2);
        int weather = -1;
        for (const auto &w : m.items())
            if (w.place == QLatin1String("desktop") && w.kind == QLatin1String("weather"))
                weather = w.uid;
        QVERIFY(m.resize(weather, QStringLiteral("medium")));
        int cal = -1;
        for (const auto &w : m.items())
            if (w.place == QLatin1String("nc") && w.kind == QLatin1String("calendar"))
                cal = w.uid;
        QVERIFY(m.remove(cal));
    }
    QVERIFY(QFile::exists(file));
    WidgetsModel again(file, nullptr);
    QCOMPARE(again.count(), 4);
    bool sawClock = false, sawMediumWeather = false;
    for (const auto &w : again.items()) {
        if (w.kind == QLatin1String("clock")) {
            sawClock = true;
            QCOMPARE(QPoint(w.col, w.row), QPoint(4, 2));
        }
        if (w.kind == QLatin1String("weather") && w.place == QLatin1String("desktop"))
            sawMediumWeather = w.size == QLatin1String("medium");
    }
    QVERIFY(sawClock);
    QVERIFY(sawMediumWeather);
    QCOMPARE(again.ncWidgets().size(), 1);
    Q_UNUSED(clock);
}

void TestWidgets::rejectsUnknownAndUnsupported()
{
    QTemporaryDir dir;
    WidgetsModel m(dir.filePath(QStringLiteral("w.json")), nullptr);
    QCOMPARE(m.add(QStringLiteral("stocks"), QStringLiteral("small"), QStringLiteral("desktop")), -1);
    QCOMPARE(m.add(QStringLiteral("clock"), QStringLiteral("large"), QStringLiteral("desktop")), -1);
    QCOMPARE(m.add(QStringLiteral("clock"), QStringLiteral("small"), QStringLiteral("menubar")), -1);
    QVERIFY(m.sizesFor(QStringLiteral("calendar")).contains(QStringLiteral("medium")));
    QVERIFY(m.sizesFor(QStringLiteral("weather")).contains(QStringLiteral("small")));
    // full desktop: a 2x2 grid with two smalls has no room for a large
    m.setGridColumns(4);
    m.setGridRows(2);
    QVERIFY(m.add(QStringLiteral("calendar"), QStringLiteral("large"), QStringLiteral("desktop")) > 0);   // (2,0)
    QCOMPARE(m.add(QStringLiteral("calendar"), QStringLiteral("large"), QStringLiteral("desktop")), -1);
}

void TestWidgets::corruptFileFallsBack()
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("w.json"));
    QFile f(file);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{\"widgets\": [{\"kind\": \"clock\", \"size\": \"huge\", \"place\": \"desktop\", \"col\": 1, \"row\": 1},"
            " {\"kind\": \"nope\"}, {\"kind\": \"calendar\", \"size\": \"small\", \"place\": \"desktop\", \"col\": 1, \"row\": 1}]}");
    f.close();
    WidgetsModel m(file, nullptr);
    QCOMPARE(m.count(), 1);   // unknown kind dropped, overlapping second widget dropped
    QCOMPARE(m.items().first().size, QStringLiteral("small"));   // bad size -> first supported

    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("not json");
    f.close();
    WidgetsModel d(file, nullptr);
    QCOMPARE(d.count(), 4);
}

void TestWidgets::procParsing()
{
    const auto a = SystemStats::parseCpu("cpu  100 0 50 800 50 0 0 0 0 0\ncpu0 1 2 3 4\n");
    QVERIFY(a.ok);
    QCOMPARE(a.total, quint64(1000));
    QCOMPARE(a.idle, quint64(850));
    const auto b = SystemStats::parseCpu("cpu  300 0 100 1500 100 0 0 0 0 0\n");
    QCOMPARE(SystemStats::busy(a, b), 0.25);   // 1000 more ticks, 750 of them idle
    QVERIFY(!SystemStats::parseCpu("garbage").ok);
    const auto m = SystemStats::parseMem("MemTotal:       16000000 kB\nMemFree:  100 kB\nMemAvailable:    4000000 kB\n");
    QVERIFY(m.ok);
    QCOMPARE(m.totalKb, quint64(16000000));
    QCOMPARE(m.availableKb, quint64(4000000));
    SystemStats s;
    s.sample();   // real /proc on Linux; must not crash elsewhere
}

void TestWidgets::configPersistsAndEditable()
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("w.json"));
    int note;
    {
        WidgetsModel m(file, nullptr);
        note = m.add(QStringLiteral("notes"), QStringLiteral("medium"), QStringLiteral("desktop"));
        QVERIFY(note > 0);
        QVERIFY(m.editable(QStringLiteral("notes")));
        QVERIFY(m.editable(QStringLiteral("weather")));
        QVERIFY(!m.editable(QStringLiteral("calendar")));
        QSignalSpy spy(&m, &WidgetsModel::changed);
        QVERIFY(m.setConfig(note, QStringLiteral("text"), QStringLiteral("Buy milk\nCall Grandma")));
        QVERIFY(!m.setConfig(note, QStringLiteral("text"), QStringLiteral("Buy milk\nCall Grandma")));   // unchanged
        QCOMPARE(spy.count(), 1);
        QVERIFY(!m.setConfig(9999, QStringLiteral("text"), QStringLiteral("x")));
        // configure: only editable kinds open the sheet; removing the widget closes it
        QSignalSpy cfg(&m, &WidgetsModel::configuringChanged);
        m.configure(1, 10, 20);   // calendar (default layout uid 1): not editable
        QCOMPARE(m.configuring(), -1);
        m.configure(note, 10, 20);
        QCOMPARE(m.configuring(), note);
        QCOMPARE(m.configureAt(), QPointF(10, 20));
        QVERIFY(m.remove(note));
        QCOMPARE(m.configuring(), -1);
        QCOMPARE(cfg.count(), 2);
        note = m.add(QStringLiteral("notes"), QStringLiteral("small"), QStringLiteral("nc"));
        QVERIFY(m.setConfig(note, QStringLiteral("text"), QStringLiteral("Hello")));
    }
    WidgetsModel again(file, nullptr);
    bool found = false;
    for (const auto &w : again.items())
        if (w.kind == QLatin1String("notes")) {
            found = true;
            QCOMPARE(w.config.value(QStringLiteral("text")).toString(), QStringLiteral("Hello"));
            QVERIFY(again.setConfig(w.uid, QStringLiteral("text"), QString()));   // empty removes the key
            QVERIFY(!again.config(w.uid, QStringLiteral("text")).isValid());
        }
    QVERIFY(found);
    const auto kinds = WidgetsModel::catalog();
    QStringList names;
    for (const auto &k : kinds)
        names << k.toMap().value(QStringLiteral("kind")).toString();
    QCOMPARE(names, (QStringList{QStringLiteral("batteries"), QStringLiteral("calendar"), QStringLiteral("clock"),
                                 QStringLiteral("notes"), QStringLiteral("nowplaying"), QStringLiteral("photos"),
                                 QStringLiteral("system"), QStringLiteral("weather"), QStringLiteral("worldclock")}));
    QVERIFY(again.editable(QStringLiteral("worldclock")));
    QVERIFY(!again.editable(QStringLiteral("nowplaying")));
    QCOMPARE(again.sizesFor(QStringLiteral("worldclock")),
             (QStringList{QStringLiteral("small"), QStringLiteral("medium"), QStringLiteral("large")}));
    QCOMPARE(again.sizesFor(QStringLiteral("nowplaying")), (QStringList{QStringLiteral("small"), QStringLiteral("medium")}));
}

void TestWidgets::listConfigFromQmlPersists()
{
    // the World Clock's Edit sheet stores its cities as a JS array: it reaches setConfig as a QJSValue
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("w.json"));
    QJSEngine js;
    int uid;
    {
        WidgetsModel m(file, nullptr);
        uid = m.add(QStringLiteral("worldclock"), QStringLiteral("large"), QStringLiteral("nc"));
        QVERIFY(uid > 0);
        const QJSValue cities = js.evaluate(QStringLiteral("[{name: 'Phoenix', zone: 'America/Phoenix'}, {name: 'Tokyo', zone: 'Asia/Tokyo'}]"));
        QVERIFY(m.setConfig(uid, QStringLiteral("cities"), QVariant::fromValue(cities)));
    }
    WidgetsModel again(file, nullptr);
    const QVariantList got = again.config(uid, QStringLiteral("cities")).toList();
    QCOMPARE(got.size(), 2);
    QCOMPARE(got[0].toMap().value(QStringLiteral("zone")).toString(), QStringLiteral("America/Phoenix"));
    QCOMPARE(got[1].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Tokyo"));
}

QTEST_GUILESS_MAIN(TestWidgets)
#include "tst_widgets.moc"
