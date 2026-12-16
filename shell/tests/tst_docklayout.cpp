// Dock model rules (IDEA.md 5.2): recent-apps section, minimized-tile order, tile geometry (minimize target).
#include <QTest>

#include "docklayout.h"

using namespace Qt::StringLiterals;
using L = QStringList;

class TestDockLayout : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void launchesGoToTheEnd()
    {
        // kate launched, then okular: launch order, oldest first
        L r = DockLayout::noteRunning({}, {}, {u"kate"_s}, {u"finder"_s});
        r = DockLayout::noteRunning(r, {u"kate"_s}, {u"kate"_s, u"okular"_s}, {u"finder"_s});
        QCOMPARE(r, (L{u"kate"_s, u"okular"_s}));
        // still running: nothing moves when focus or window count changes
        QCOMPARE(DockLayout::noteRunning(r, {u"kate"_s, u"okular"_s}, {u"okular"_s, u"kate"_s}, {u"finder"_s}), r);
        // kate quits and is launched again: newest
        r = DockLayout::noteRunning(r, {u"kate"_s, u"okular"_s}, {u"okular"_s}, {u"finder"_s});
        QCOMPARE(r, (L{u"kate"_s, u"okular"_s}));
        r = DockLayout::noteRunning(r, {u"okular"_s}, {u"okular"_s, u"kate"_s}, {u"finder"_s});
        QCOMPARE(r, (L{u"okular"_s, u"kate"_s}));
    }

    void pinnedAppsNeverRecent()
    {
        QCOMPARE(DockLayout::noteRunning({u"kate"_s, u"gimp"_s}, {}, {u"firefox"_s}, {u"firefox"_s, u"gimp"_s}), (L{u"kate"_s}));
    }

    void quitAppsTrimmedToLimit()
    {
        // five quit apps: only the newest three survive; a running one always stays
        const L r = DockLayout::noteRunning({u"a"_s, u"b"_s, u"c"_s, u"d"_s, u"e"_s, u"f"_s}, {u"a"_s}, {u"a"_s}, {});
        QCOMPARE(r, (L{u"a"_s, u"d"_s, u"e"_s, u"f"_s}));
    }

    void recentSectionFillsToThree()
    {
        const L recents{u"a"_s, u"b"_s, u"c"_s, u"d"_s};
        // nothing running: the three newest quit apps, in launch order
        QCOMPARE(DockLayout::recentSection(recents, {}, {}, true), (L{u"b"_s, u"c"_s, u"d"_s}));
        // one running (a, the oldest): it shows, plus the two newest quit ones
        QCOMPARE(DockLayout::recentSection(recents, {u"a"_s}, {}, true), (L{u"a"_s, u"c"_s, u"d"_s}));
        // more running than the limit: all of them, no quit ones
        QCOMPARE(DockLayout::recentSection(recents, {u"a"_s, u"b"_s, u"c"_s, u"x"_s}, {}, true), (L{u"a"_s, u"b"_s, u"c"_s, u"x"_s}));
        // pinned apps never show here
        QCOMPARE(DockLayout::recentSection(recents, {u"a"_s}, {u"a"_s, u"d"_s}, true), (L{u"b"_s, u"c"_s}));
    }

    void recentsOffShowsOnlyRunning()
    {
        QCOMPARE(DockLayout::recentSection({u"a"_s, u"b"_s, u"c"_s}, {u"x"_s, u"c"_s, u"a"_s}, {u"finder"_s}, false), (L{u"a"_s, u"c"_s, u"x"_s}));
        QCOMPARE(DockLayout::recentSection({u"a"_s, u"b"_s}, {}, {}, false), L{});
        QCOMPARE(DockLayout::recentSection({}, {u"finder"_s}, {u"finder"_s}, false), L{});
    }

    void minimizedOrderAppends()
    {
        L o = DockLayout::minimizedOrder({}, {u"w2"_s, u"w1"_s});
        QCOMPARE(o, (L{u"w2"_s, u"w1"_s}));
        o = DockLayout::minimizedOrder(o, {u"w1"_s, u"w2"_s, u"w3"_s});      // tracker order doesn't matter
        QCOMPARE(o, (L{u"w2"_s, u"w1"_s, u"w3"_s}));
        o = DockLayout::minimizedOrder(o, {u"w3"_s, u"w2"_s});            // w1 restored
        QCOMPARE(o, (L{u"w2"_s, u"w3"_s}));
        o = DockLayout::minimizedOrder(o, {u"w3"_s, u"w2"_s, u"w1"_s});      // minimized again: last
        QCOMPARE(o, (L{u"w2"_s, u"w3"_s, u"w1"_s}));
    }

    void tileRects()
    {
        // 1440x400 bottom surface, 3 tiles of 48 + spacing 4, padding 6: centred run of 152 px
        QCOMPARE(DockLayout::tileRect(u"bottom"_s, 1440, 400, 3, 0, 48, 4, 6), QRectF(644, 346, 48, 48));
        QCOMPARE(DockLayout::tileRect(u"bottom"_s, 1440, 400, 3, 2, 48, 4, 6), QRectF(748, 346, 48, 48));
        // a separator (1 px + spacing) before the last tile shifts it and recentres the run
        QCOMPARE(DockLayout::tileRect(u"bottom"_s, 1440, 400, 3, 2, 48, 4, 6, 5, 5), QRectF(750.5, 346, 48, 48));
        // side docks: along the height, against their edge
        QCOMPARE(DockLayout::tileRect(u"left"_s, 400, 900, 3, 1, 48, 4, 6), QRectF(6, 426, 48, 48));
        QCOMPARE(DockLayout::tileRect(u"right"_s, 400, 900, 3, 1, 48, 4, 6), QRectF(346, 426, 48, 48));
    }
};

QTEST_GUILESS_MAIN(TestDockLayout)
#include "tst_docklayout.moc"
