// The computer's own banners: disk almost full, low battery (a stand-in UPower on a private bus), background items added
#include "backgrounditems.h"
#include "diskspace.h"
#include "notifications.h"
#include "systemnotices.h"

#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using DiskSpace::Level;

static constexpr quint64 G = 1000ull * 1000 * 1000, Gi = 1024ull * 1024 * 1024, Mi = 1024 * 1024;

static void put(const QString &p, const QByteArray &b)
{
    QDir().mkpath(QFileInfo(p).path());
    QFile f(p);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(b);
}

class TestSystemNotices : public QObject
{
    Q_OBJECT
    static DiskSpace::Space disk(quint64 size, quint64 free, const QString &id = u"a"_s) { return {id, size, free, true}; }

private Q_SLOTS:
    void levels()
    {
        QCOMPARE(DiskSpace::level(disk(511 * G, 220 * G)), Level::Fine);
        QCOMPARE(DiskSpace::level(disk(511 * G, 19 * G)), Level::Low);
        QCOMPARE(DiskSpace::level(disk(511 * G, 1 * G)), Level::Critical);
        QCOMPARE(DiskSpace::level(disk(32 * G, 4 * G)), Level::Fine);   // a small disk isn't full with 20 GB
        QCOMPARE(DiskSpace::level(disk(32 * G, 3 * G)), Level::Low);
        QCOMPARE(DiskSpace::level({}), Level::Fine);
    }
    void btrfs()
    {
        // room to hand out, or roomy records: statvfs is right
        QCOMPARE(DiskSpace::btrfsAvailable(200 * Gi, {210 * Gi, 8 * Gi, 7 * Gi, 512 * Mi}), 200 * Gi);
        QCOMPARE(DiskSpace::btrfsAvailable(12 * Gi, {0, 8 * Gi, 6 * Gi, 512 * Mi}), 12 * Gi);
        // every chunk handed out, records full: 60 GiB inside contents chunks are no use
        QCOMPARE(DiskSpace::btrfsAvailable(60 * Gi, {0, 8 * Gi, 8 * Gi - 500 * Mi, 512 * Mi}), 0);
        QCOMPARE(DiskSpace::btrfsAvailable(60 * Gi, {0, 8 * Gi, 7 * Gi + 412 * Mi, 512 * Mi}), 1600 * Mi);
        QCOMPARE(DiskSpace::btrfsAvailable(1 * Gi, {0, 8 * Gi, 7 * Gi + 412 * Mi, 512 * Mi}), 1 * Gi);   // never more than statvfs says
    }
    void localDisksOnly()
    {
        const QByteArray m = "1 0 0:1 /@ / rw - btrfs /dev/a rw\n2 1 0:2 /@home /home rw - btrfs /dev/a rw\n"
                             "3 2 0:3 / /home/me/My\\040Server rw - cifs //s/x rw\n4 1 0:4 / /homework rw - nfs4 s:/x rw\n";
        QVERIFY(DiskSpace::isLocal(m, u"/"_s));
        QVERIFY(DiskSpace::isLocal(m, u"/home/me"_s));
        QVERIFY(!DiskSpace::isLocal(m, u"/home/me/My Server/a"_s));
        QVERIFY(!DiskSpace::isLocal(m, u"/homework"_s));
    }
    void thisDisk()   // read only: whatever the test runs on
    {
        const DiskSpace::Space s = DiskSpace::measure(u"/"_s);
        if (s.valid)
            QVERIFY(s.size > 0 && s.available <= s.size && !s.id.isEmpty());
    }
    void diskSaysItOnce()
    {
        QTemporaryDir t;
        QList<DiskSpace::Space> now{disk(500 * G, 100 * G)};
        const auto measure = [&now] { return now; };
        const QString state = t.filePath(u"n.conf"_s);
        qint64 clock = 1'800'000'000;
        {
            DiskWatch w(state, measure);
            QSignalSpy full(&w, &DiskWatch::almostFull), fine(&w, &DiskWatch::fine);
            w.look(clock);
            QCOMPARE(full.count(), 0);
            QCOMPARE(w.interval(), 5 * 60 * 1000);
            now = {disk(500 * G, 35 * G)};
            w.look(clock += 300);
            QCOMPARE(full.count(), 0);
            QCOMPARE(w.interval(), 60 * 1000);   // close: looks more often
            now = {disk(500 * G, 19 * G)};
            w.look(clock += 60);
            w.look(clock += 60);
            QCOMPARE(full.count(), 1);
            now = {disk(500 * G, 1 * G)};   // worse: said again at once
            w.look(clock += 60);
            now = {disk(500 * G, 10 * G)};
            w.look(clock += 60);
            now = {disk(500 * G, 1 * G)};
            w.look(clock += 60);
            QCOMPARE(full.count(), 2);
            now = {disk(500 * G, 21 * G)};   // a hair above the limit isn't room
            w.look(clock += 60);
            now = {disk(500 * G, 19 * G)};
            w.look(clock += 60);
            QCOMPARE(full.count(), 2);
            QCOMPARE(fine.count(), 0);
        }
        DiskWatch again(state, measure);   // the next login
        QSignalSpy full(&again, &DiskWatch::almostFull), fine(&again, &DiskWatch::fine);
        again.look(clock += 60);
        QCOMPARE(full.count(), 0);
        again.look(clock += 24 * 3600);   // still full a day later
        QCOMPARE(full.count(), 1);
        now = {disk(500 * G, 40 * G)};
        again.look(clock += 60);
        QCOMPARE(fine.count(), 1);
        now = {disk(500 * G, 19 * G), disk(100 * G, 50 * G, u"b"_s)};
        again.look(clock += 60);
        QCOMPARE(full.count(), 2);
    }

    void banners()
    {
        NotificationsModel notes(false, nullptr);
        SystemNotices n(&notes);
        QSignalSpy pane(&n, &SystemNotices::openPane);
        n.diskAlmostFull();
        n.diskAlmostFull();
        n.lowBattery();
        QCOMPARE(notes.rowCount(), 2);   // the second one about the disk took the first one's place
        const auto at = [&notes](int r, int role) { return notes.data(notes.index(r), role).toString(); };
        QCOMPARE(at(0, NotificationsModel::SummaryRole), u"Low Battery"_s);
        QCOMPARE(at(1, NotificationsModel::SummaryRole), u"Your disk is almost full"_s);
        notes.invoke(notes.data(notes.index(1), NotificationsModel::IdRole).toUInt(), u"manage"_s);
        QCOMPARE(pane.count(), 1);
        QCOMPARE(pane.at(0).at(0).toString(), u"general/storage"_s);
        n.batteryFine();
        n.diskFine();
        QCOMPARE(notes.rowCount(), 0);
        n.backgroundItems({u"<b>Zoom</b>"_s});
        QCOMPARE(at(0, NotificationsModel::BodyRole),
                 u"“&lt;b&gt;Zoom&lt;/b&gt;” is an item that can run in the background. You can manage this in Login Items Settings."_s);
        QVERIFY(SystemNotices::backgroundText({u"A"_s, u"B"_s, u"C"_s}).startsWith(u"“A” and 2 others are"));
    }

    void backgroundItems()
    {
        QTemporaryDir t;
        const QString home = t.filePath(u"config"_s), etc = t.filePath(u"etc"_s), state = t.filePath(u"state/known.json"_s);
        BackgroundItems::Dirs d;
        d.autostart = {home + u"/autostart"_s, etc + u"/xdg/autostart"_s};
        d.units = {home + u"/systemd/user"_s, etc + u"/systemd/user"_s};
        d.unitFiles = d.units;
        put(d.autostart[1] + u"/there.desktop"_s, "[Desktop Entry]\nName=There\nExec=x\n");
        const auto app = [](const char *name, const char *more = "") -> QByteArray { return QByteArray("[Desktop Entry]\nType=Application\nName=") + name + "\nExec=x\n" + more; };
        {
            BackgroundWatch w(d, state);
            w.setSettle(80);
            QSignalSpy added(&w, &BackgroundWatch::added);
            w.start();
            QTest::qWait(200);
            QCOMPARE(added.count(), 0);   // the first start: nothing is news
            QVERIFY(QFile::exists(state));

            // two at once are one banner; the unit's folder is made just before the link
            put(d.autostart[0] + u"/zoom.desktop"_s, app("Zoom"));
            put(d.units[0] + u"/sync.service"_s, "[Unit]\nDescription=Sync Tool\n[Install]\nWantedBy=default.target\n");
            QDir().mkpath(d.units[0] + u"/default.target.wants"_s);
            QVERIFY(QFile::link(d.units[0] + u"/sync.service"_s, d.units[0] + u"/default.target.wants/sync.service"_s));
            QTRY_COMPARE(added.count(), 1);
            QCOMPARE(added.at(0).at(0).toStringList(), (QStringList{u"Zoom"_s, u"Sync Tool"_s}));

            // the folder that came later is watched too
            put(d.units[0] + u"/long.timer"_s, "[Unit]\nDescription=A description that goes on and on and on for more than a line\n");
            QVERIFY(QFile::link(d.units[0] + u"/long.timer"_s, d.units[0] + u"/default.target.wants/long.timer"_s));
            QTRY_COMPARE(added.count(), 2);
            QCOMPARE(added.at(1).at(0).toStringList(), QStringList{u"long"_s});

            // Shelf's own, a part of the desktop, one the user chose in Shelf, one that is off, one for another desktop
            put(d.autostart[0] + u"/org.shelf.x.desktop"_s, app("X"));
            put(d.autostart[1] + u"/part.desktop"_s, app("Part", "X-KDE-autostart-phase=1\n"));
            put(d.autostart[0] + u"/mine.desktop"_s, app("Mine", "X-Shelf-OpenAtLogin=true\n"));
            put(d.autostart[0] + u"/off.desktop"_s, app("Off", "Hidden=true\n"));
            put(d.autostart[0] + u"/gnome.desktop"_s, app("Gnome", "OnlyShowIn=GNOME;\n"));
            QVERIFY(QFile::link(u"/nowhere/shelf-new.service"_s, d.units[0] + u"/default.target.wants/shelf-new.service"_s));
            QTest::qWait(300);
            QCOMPARE(added.count(), 2);

            // taken away and put back
            QVERIFY(QFile::remove(d.autostart[0] + u"/zoom.desktop"_s));
            QTest::qWait(200);
            put(d.autostart[0] + u"/zoom.desktop"_s, app("Zoom"));
            QTest::qWait(300);
            QCOMPARE(added.count(), 2);
        }
        // while nobody was logged in: said at the next start, once
        put(d.autostart[1] + u"/new.desktop"_s, app("New"));
        for (const int expected : {1, 0}) {
            BackgroundWatch w(d, state);
            QSignalSpy added(&w, &BackgroundWatch::added);
            w.start();
            QCOMPARE(added.count(), expected);
        }
        put(state, "{ broken");   // no banner for everything there is
        BackgroundWatch w(d, state);
        QSignalSpy added(&w, &BackgroundWatch::added);
        w.start();
        QCOMPARE(added.count(), 0);
    }

    void battery()
    {
        auto bus = QDBusConnection::systemBus();
        const QByteArray mine = qgetenv("NETMOCK_PRIVATE_SYSTEM_BUS");
        if (mine.isEmpty() || qgetenv("DBUS_SYSTEM_BUS_ADDRESS") != mine)
            QSKIP("no private system bus");
        QTemporaryDir t;
        const auto begin = [&](QProcess &p, const QStringList &args, const QString &ready) {
            p.start(u"python3"_s, QStringList{QStringLiteral(SHELF_MOCK_UPOWER), u"--ready"_s, ready} + args);
            QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(ready), 10000);
        };
        const auto charge = [&bus](double percent, uint state) {
            QDBusMessage m = QDBusMessage::createMethodCall(u"org.freedesktop.UPower"_s, u"/org/shelf/NetMock"_s, u"org.shelf.NetMock"_s, u"Charge"_s);
            m << percent << state;
            QCOMPARE(bus.call(m).type(), QDBusMessage::ReplyMessage);
        };
        {
            BatteryWatch none(bus);   // no UPower at all
            QTest::qWait(100);
            QVERIFY(!none.watching());
            QProcess p;   // a desktop PC
            begin(p, {u"--no-battery"_s}, t.filePath(u"r1"_s));
            QTest::qWait(300);
            QVERIFY(!none.watching());
            p.terminate();
            QVERIFY(p.waitForFinished());
        }
        BatteryWatch w(bus);
        QSignalSpy low(&w, &BatteryWatch::low), fine(&w, &BatteryWatch::fine);
        QProcess p;
        begin(p, {}, t.filePath(u"r2"_s));
        QTRY_VERIFY(w.watching());
        charge(11, 2);
        charge(10, 2);
        charge(9, 2);
        QTRY_COMPARE(low.count(), 1);
        charge(9, 1);   // plugged in
        QTRY_COMPARE(fine.count(), 1);
        charge(9, 2);
        QTRY_COMPARE(low.count(), 2);
        p.terminate();
        QVERIFY(p.waitForFinished());
    }
};

QTEST_GUILESS_MAIN(TestSystemNotices)
#include "tst_systemnotices.moc"
