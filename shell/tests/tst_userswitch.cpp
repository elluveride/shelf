// Switch User (backend/userswitch.h): a screen locker of the test's own on a private session bus, mock-accounts.py for logind and
// SDDM on a private system bus. What matters: nothing is switched before the screen is locked.
#include "netmock.h"
#include "userswitch.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

static const QString kMock = u"org.freedesktop.Accounts"_s;

// org.freedesktop.ScreenSaver as KWin answers it
class Locker : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public:
    bool active = false, refuses = false;
    int delay = 200, locks = 0;
    void change(bool on)
    {
        active = on;
        Q_EMIT ActiveChanged(on);
    }
public Q_SLOTS:
    void Lock()
    {
        ++locks;
        if (!refuses)
            QTimer::singleShot(delay, this, [this] { if (!active) change(true); });
    }
    bool GetActive() const { return active; }
Q_SIGNALS:
    void ActiveChanged(bool on);
};

class TestUserSwitch : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QProcess *m_mock = nullptr;
    Locker m_locker;

    QString passwd(int people)
    {
        QByteArray s = "root:x:0:0::/root:/usr/bin/bash\nsddm:x:969:969::/var/lib/sddm:/usr/bin/nologin\nnobody:x:65534:65534::/:/usr/bin/nologin\n"
                       "daemon2:x:1500:1500::/:/usr/bin/nologin\n";
        for (int i = 0; i < people; ++i)
            s += "user" + QByteArray::number(i) + ":x:" + QByteArray::number(1000 + i) + ":1000::/home/u:/usr/bin/fish\n";
        const QString path = m_dir.filePath(u"passwd%1"_s.arg(people));
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(s);
        return path;
    }
    static int called(const char *member) { return int(netmock::calls(kMock, QString::fromLatin1(member)).size()); }
    static void set(const char *key, const QString &value) { netmock::control(kMock, u"Set"_s, {QString::fromLatin1(key), value}); }

private Q_SLOTS:
    void initTestCase()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to switch the real session");
        m_mock = netmock::start(u"mock-accounts.py"_s);
        auto bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(u"/ScreenSaver"_s, &m_locker, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY2(bus.registerService(u"org.freedesktop.ScreenSaver"_s), "a session bus with a real screen locker");
    }
    void init()
    {
        QTest::qWait(m_locker.delay + 100);   // a Lock() of the last test
        m_locker.active = m_locker.refuses = false;
        m_locker.locks = 0;
        set("mode", QString());
        set("greeter", QString());
        netmock::control(kMock, u"ClearCalls"_s);
    }
    void cleanupTestCase() { netmock::stop(m_mock); }

    void people()
    {
        QFile f(passwd(2));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QVariantList two = UserSwitch::people(f.readAll(), 1001);
        QCOMPARE(two.size(), 2);
        QCOMPARE(two[1].toMap(), (QVariantMap{{u"login"_s, u"user1"_s}, {u"name"_s, u"user1"_s}, {u"current"_s, true}}));
        QCOMPARE(two[0].toMap()[u"current"_s], QVariant(false));
        QCOMPARE(UserSwitch::people("zoe:x:1002:1002:Zoe Day,,,:/home/zoe:/usr/bin/bash\n", 1000)[0].toMap()[u"name"_s].toString(), u"Zoe Day"_s);
        QVERIFY(UserSwitch::people("broken\n::::\n", 1000).isEmpty());
    }
    void onlyWithASecondPerson()
    {
        UserSwitch one(passwd(1), nullptr);
        QTest::qWait(300);
        QVERIFY(!one.available());
        one.start();
        QTest::qWait(300);
        QCOMPARE(m_locker.locks, 0);
        UserSwitch two(passwd(2), nullptr);
        QTRY_VERIFY(two.available());
        // somebody was deleted since
        QVERIFY(QFile::remove(passwd(2)));
        QVERIFY(QFile::copy(passwd(1), m_dir.filePath(u"passwd2"_s)));
        QTRY_VERIFY(!two.available());   // noticed by itself
    }
    void locksFirst()
    {
        UserSwitch u(passwd(2), nullptr);
        QTRY_VERIFY(u.available());
        QSignalSpy switched(&u, &UserSwitch::switched);
        m_locker.delay = 700;
        u.start();
        u.start();   // a double click
        QVERIFY(u.busy());
        QTest::qWait(400);
        QCOMPARE(called("SwitchToGreeter"), 0);   // not locked yet
        QTRY_COMPARE(switched.size(), 1);
        QVERIFY(m_locker.active);
        QCOMPARE(m_locker.locks, 1);
        QCOMPARE(called("SwitchToGreeter"), 1);
        QCOMPARE(called("ActivateSession"), 0);
        QVERIFY(!u.busy());
        m_locker.delay = 200;
    }
    void alreadyLocked()   // from the lock screen
    {
        m_locker.active = true;
        UserSwitch u(passwd(2), nullptr);
        QTRY_VERIFY(u.available());
        QSignalSpy switched(&u, &UserSwitch::switched);
        u.start();
        QTRY_COMPARE(switched.size(), 1);
        QCOMPARE(called("SwitchToGreeter"), 1);
    }
    void neverWithoutTheLock()
    {
        UserSwitch u(passwd(2), nullptr);
        QTRY_VERIFY(u.available());
        u.lockMs = 800;
        m_locker.refuses = true;
        QSignalSpy failed(&u, &UserSwitch::failed);
        u.start();
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(u.problem().contains(u"locked"_s));
        m_locker.change(true);   // much too late
        QTest::qWait(300);
        QCOMPARE(called("SwitchToGreeter"), 0);
        QVERIFY(!u.busy());
    }
    void openLoginWindowIsBroughtBack()
    {
        set("greeter", u"1"_s);
        UserSwitch u(passwd(2), nullptr);
        QTRY_VERIFY(u.available());
        QSignalSpy switched(&u, &UserSwitch::switched);
        u.start();
        QTRY_COMPARE(switched.size(), 1);
        QCOMPARE(called("SwitchToGreeter"), 0);
        QCOMPARE(netmock::calls(kMock, u"ActivateSession"_s).at(0)[u"body"][0].toString(), u"g1"_s);
    }
    void refusedOrHanging()
    {
        UserSwitch u(passwd(2), nullptr);
        QTRY_VERIFY(u.available());
        u.answerMs = 600;
        QSignalSpy failed(&u, &UserSwitch::failed);
        set("mode", u"deny"_s);
        u.start();
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(m_locker.active);   // it stays locked
        QVERIFY(u.problem().contains(u"SDDM"_s));
        set("mode", u"silent"_s);
        u.start();
        QTRY_COMPARE(failed.size(), 2);
        QVERIFY(!u.busy());
    }
    void withoutSddm()   // last
    {
        netmock::stop(std::exchange(m_mock, nullptr));
        UserSwitch u(passwd(2), nullptr);
        QTest::qWait(300);
        QVERIFY(!u.available());
        m_mock = netmock::start(u"mock-accounts.py"_s);
        QTRY_VERIFY(u.available());   // it started later
    }
};

QTEST_GUILESS_MAIN(TestUserSwitch)
#include "tst_userswitch.moc"
