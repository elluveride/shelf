// Control Center layout model (edit mode: remove / add / rearrange with grid snapping, persisted as JSON).
#include "cclayout.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestCCLayout : public QObject
{
    Q_OBJECT
    static QPoint at(const CCLayout &l, const QString &id)
    {
        for (const auto &it : l.layout())
            if (it.id == id)
                return {it.col, it.row};
        return {-1, -1};
    }

private Q_SLOTS:
    void defaults()
    {
        QTemporaryDir d;
        CCLayout l(d.filePath(QStringLiteral("cc.json")), nullptr);
        QCOMPARE(l.layout(), CCLayout::defaultLayout());
        QCOMPARE(l.usedRows(), 6);
        QCOMPARE(at(l, QStringLiteral("nowplaying")), QPoint(2, 0));
        QCOMPARE(at(l, QStringLiteral("sound")), QPoint(0, 5));
        // the default grid is full: no free cell in the first six rows, four per extra row
        QCOMPARE(l.freeCells(6).size(), 0);
        QCOMPARE(l.freeCells(8).size(), 8);
        // every placed control is in the catalog with a size
        for (const auto &it : l.layout())
            QVERIFY(CCLayout::info(it.id).value(QStringLiteral("cols")).toInt() > 0);
        QCOMPARE(CCLayout::categories().first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("All Controls"));
    }

    void removeAndAdd()
    {
        QTemporaryDir d;
        CCLayout l(d.filePath(QStringLiteral("cc.json")), nullptr);
        QSignalSpy spy(&l, &CCLayout::itemsChanged);
        QVERIFY(l.remove(QStringLiteral("airdrop")));
        QVERIFY(!l.contains(QStringLiteral("airdrop")));
        QVERIFY(!l.remove(QStringLiteral("airdrop")));                  // already gone
        QCOMPARE(l.freeCells(6).size(), 2);                              // its 2x1 hole
        QCOMPARE(spy.count(), 1);
        // a 1x1 added without a position takes the first free cell in reading order
        QVERIFY(l.add(QStringLiteral("alarm")));
        QCOMPARE(at(l, QStringLiteral("alarm")), QPoint(0, 2));
        QVERIFY(!l.add(QStringLiteral("alarm")));                        // controls are unique
        QVERIFY(!l.add(QStringLiteral("no-such-control")));
        // a 2x2 doesn't fit the remaining 1x1 hole: it goes below the grid
        QVERIFY(l.add(QStringLiteral("scene")));
        QCOMPARE(at(l, QStringLiteral("scene")), QPoint(0, 6));
        QCOMPARE(l.usedRows(), 8);
        // dropped onto an occupied cell, an add snaps to the nearest free spot
        QVERIFY(l.add(QStringLiteral("stopwatch"), 0, 2));
        QCOMPARE(at(l, QStringLiteral("stopwatch")), QPoint(1, 2));
    }

    void moveSnapsAndSwaps()
    {
        QTemporaryDir d;
        CCLayout l(d.filePath(QStringLiteral("cc.json")), nullptr);
        // same-size swap: Wi-Fi onto Bluetooth
        QVERIFY(l.move(QStringLiteral("wifi"), 0, 1));
        QCOMPARE(at(l, QStringLiteral("wifi")), QPoint(0, 1));
        QCOMPARE(at(l, QStringLiteral("bluetooth")), QPoint(0, 0));
        QCOMPARE(l.items().first().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("bluetooth"));  // reading order
        // into the empty rows below: lands exactly where dropped
        QVERIFY(l.move(QStringLiteral("darkmode"), 3, 7));
        QCOMPARE(at(l, QStringLiteral("darkmode")), QPoint(3, 7));
        // onto a differently sized tile: snaps to the nearest free spot instead of overlapping
        QVERIFY(l.move(QStringLiteral("mirroring"), 1, 4));
        const QPoint m = at(l, QStringLiteral("mirroring"));
        QVERIFY(l.canPlace(QStringLiteral("mirroring"), m.x(), m.y()));
        QCOMPARE(m, QPoint(0, 3));                                       // the cell Dark Mode left
        // out of the grid: clamped (a 4x1 slider can only sit in column 0)
        QVERIFY(l.move(QStringLiteral("sound"), 3, 9));
        QCOMPARE(at(l, QStringLiteral("sound")), QPoint(0, 9));
        QVERIFY(!l.move(QStringLiteral("sound"), 0, 9));                 // no-op
        QVERIFY(!l.move(QStringLiteral("missing"), 0, 0));
        // nothing overlaps after all that
        const auto items = l.layout();
        for (int i = 0; i < items.size(); ++i)
            for (int j = i + 1; j < items.size(); ++j) {
                const auto a = CCLayout::info(items[i].id), b = CCLayout::info(items[j].id);
                const QRect ra(items[i].col, items[i].row, a[QStringLiteral("cols")].toInt(), a[QStringLiteral("rows")].toInt());
                const QRect rb(items[j].col, items[j].row, b[QStringLiteral("cols")].toInt(), b[QStringLiteral("rows")].toInt());
                QVERIFY2(!ra.intersects(rb), qPrintable(items[i].id + QLatin1Char('/') + items[j].id));
            }
    }

    void persists()
    {
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("sub/cc.json"));
        {
            CCLayout l(f, nullptr);
            l.remove(QStringLiteral("focus"));
            l.add(QStringLiteral("battery"), 2, 3);
            l.move(QStringLiteral("wifi"), 0, 6);
        }
        QVERIFY(QFile::exists(f));
        CCLayout again(f, nullptr);                                      // read back at startup
        QVERIFY(!again.contains(QStringLiteral("focus")));
        QCOMPARE(at(again, QStringLiteral("battery")), QPoint(2, 3));
        QCOMPARE(at(again, QStringLiteral("wifi")), QPoint(0, 6));
        again.reset();
        QCOMPARE(CCLayout(f, nullptr).layout(), CCLayout::defaultLayout());
    }

    void badFiles()
    {
        QTemporaryDir d;
        const QString f = d.filePath(QStringLiteral("cc.json"));
        auto write = [&](const QByteArray &data) {
            QFile out(f);
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write(data);
        };
        write("{ not json");
        QCOMPARE(CCLayout(f, nullptr).layout(), CCLayout::defaultLayout());   // broken -> default
        // unknown ids, duplicates, overlaps and out-of-grid entries are dropped; the rest survive
        write(R"({"version":1,"items":[{"id":"wifi","col":0,"row":0},{"id":"bogus","col":2,"row":0},
                 {"id":"wifi","col":0,"row":3},{"id":"bluetooth","col":1,"row":0},{"id":"sound","col":1,"row":2},
                 {"id":"alarm","col":3,"row":4}]})");
        CCLayout l(f, nullptr);
        QCOMPARE(l.layout().size(), 2);
        QCOMPARE(at(l, QStringLiteral("wifi")), QPoint(0, 0));
        QCOMPARE(at(l, QStringLiteral("alarm")), QPoint(3, 4));
        write(R"({"version":1,"items":[]})");                             // emptied by the user: stays empty
        QCOMPARE(CCLayout(f, nullptr).layout().size(), 0);
    }

    void galleryPacking()
    {
        // the ref's Suggestions section on a 6-column gallery grid
        const QVariantList p = CCLayout::pack(CCLayout::suggestions(), 6);
        QCOMPARE(p.size(), CCLayout::suggestions().size());
        auto pos = [&](const QString &id) {
            for (const QVariant &v : p)
                if (v.toMap().value(QStringLiteral("id")).toString() == id)
                    return QPoint(v.toMap().value(QStringLiteral("col")).toInt(), v.toMap().value(QStringLiteral("row")).toInt());
            return QPoint(-1, -1);
        };
        QCOMPARE(pos(QStringLiteral("scene")), QPoint(0, 0));        // 2x2
        QCOMPARE(pos(QStringLiteral("alarm")), QPoint(2, 0));
        QCOMPARE(pos(QStringLiteral("tilewindows")), QPoint(4, 0));
        QCOMPARE(pos(QStringLiteral("shortcut")), QPoint(2, 1));
        QCOMPARE(pos(QStringLiteral("screensaver")), QPoint(4, 1));  // 2x2
        QCOMPARE(pos(QStringLiteral("voicememo")), QPoint(0, 2));
        QCOMPARE(pos(QStringLiteral("recognizemusic")), QPoint(2, 2));
        QVERIFY(CCLayout::inCategory(QStringLiteral("Clock")).contains(QStringLiteral("stopwatch")));
        // every sidebar category except "All Controls" has controls
        for (const QVariant &c : CCLayout::categories().mid(1))
            QVERIFY2(!CCLayout::inCategory(c.toMap().value(QStringLiteral("name")).toString()).isEmpty(),
                     qPrintable(c.toMap().value(QStringLiteral("name")).toString()));
    }

    void editingFlag()
    {
        QTemporaryDir d;
        CCLayout l(d.filePath(QStringLiteral("cc.json")), nullptr);
        QSignalSpy spy(&l, &CCLayout::editingChanged);
        l.setEditing(true);
        l.setEditing(true);
        QVERIFY(l.editing());
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestCCLayout)
#include "tst_cclayout.moc"
