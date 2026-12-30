// shelf-net-agent's three agents against tools/dev/netmock (run through private-system-bus.sh: a private stand-in
// system bus + a private session bus; refuses to run otherwise): the NetworkManager secret agent answering the
// mock NM's GetSecrets, the BlueZ Agent1 answering the mock bluetoothd's pairing calls, and the kpasswdserver
// answering KIO's real KPasswdServerClient, with the keychain in a mock Secret Service. Alerts are answered
// programmatically through the NetRequest the agents emit (the QML is load-tested by net-agent-qml-smoke).
#include "bluezagent.h"
#include "netmock.h"
#include "netrequest.h"
#include "nmsecretagent.h"
#include "passwdserver.h"
#include "secretstore.h"
#include "wifijoin.h"

#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QPointer>
#include <QSignalSpy>
#include <QTimer>
#include <kio/global.h>

using namespace Qt::StringLiterals;

class TestNetAgent : public QObject
{
    Q_OBJECT
    QProcess *m_nm = nullptr, *m_bluez = nullptr, *m_secrets = nullptr;
    NmSecretAgent *m_nmAgent = nullptr;
    BluezAgent *m_btAgent = nullptr;
    QPointer<NetRequest> m_last;
    int m_requests = 0;
    const QString NM = u"org.freedesktop.NetworkManager"_s;

    void track(NetRequest *r)
    {
        m_last = r;
        ++m_requests;
    }
    // a control call that blocks inside the mock until the agent answered: run it async, return its JSON
    QDBusPendingCallWatcher *ask(const QString &service, const QString &method, const QVariantList &args)
    {
        QDBusMessage m = QDBusMessage::createMethodCall(service, u"/org/shelf/NetMock"_s, u"org.shelf.NetMock"_s, method);
        m.setArguments(args);
        return new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 60000), this);
    }
    static QJsonObject result(QDBusPendingCallWatcher *w)
    {
        if (!QTest::qWaitFor([w] { return w->isFinished(); }, 15000))
            return {};
        QDBusPendingReply<QString> r = *w;
        w->deleteLater();
        return QJsonDocument::fromJson(r.value().toUtf8()).object();
    }

private Q_SLOTS:
    void initTestCase()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private buses: refusing to register agents on the real system bus");
        m_nm = netmock::start(u"mock-nm.py"_s);
        m_bluez = netmock::start(u"mock-bluez.py"_s);
        m_secrets = netmock::start(u"mock-secrets.py"_s);
        m_nmAgent = new NmSecretAgent(QDBusConnection::systemBus(), this);
        connect(m_nmAgent, &NmSecretAgent::requested, this, &TestNetAgent::track);
        QVERIFY(m_nmAgent->start());
        QTRY_VERIFY(m_nmAgent->registered());
        m_btAgent = new BluezAgent(QDBusConnection::systemBus(), this);
        connect(m_btAgent, &BluezAgent::requested, this, &TestNetAgent::track);
        QVERIFY(m_btAgent->start());
        QTRY_VERIFY(m_btAgent->registered());
    }
    void cleanupTestCase()
    {
        netmock::stop(m_nm);
        netmock::stop(m_bluez);
        netmock::stop(m_secrets);
    }
    void init() { m_last = nullptr; }

    // ---- NetworkManager
    void nmRegistered()
    {
        const QJsonObject a = netmock::control(NM, u"Agent"_s).toObject();
        QCOMPARE(a[u"identifier"].toString(), u"org.shelf.netagent"_s);
        QCOMPARE(a[u"sender"].toString(), QDBusConnection::systemBus().baseService());
    }
    void nmWifiPassword()
    {
        auto *w = ask(NM, u"AskSecrets"_s, {u"Birchwood"_s, u"802-11-wireless-security"_s, QStringList(), 1u});
        QTRY_VERIFY(m_last);
        QCOMPARE(m_last->kind(), u"wifi"_s);
        QCOMPARE(m_last->title(), u"The Wi-Fi network \u201cBirchwood\u201d requires a WPA2 password."_s);
        QVERIFY(m_last->error().isEmpty());
        QVERIFY(m_last->showPasswordToggle());
        m_last->accept({}, u"hunter22"_s, false);
        const QJsonObject r = result(w);
        QVERIFY(r[u"ok"].toBool());
        QCOMPARE(r[u"secrets"][u"802-11-wireless-security"][u"psk"].toString(), u"hunter22"_s);
    }
    void nmWifiRetryAndCancel()
    {
        auto *w = ask(NM, u"AskSecrets"_s, {u"Birchwood"_s, u"802-11-wireless-security"_s, QStringList(), 3u});
        QTRY_VERIFY(m_last);
        QVERIFY(!m_last->error().isEmpty());   // REQUEST_NEW: the last password failed
        m_last->reject();
        const QJsonObject r = result(w);
        QVERIFY(!r[u"ok"].toBool());
        QCOMPARE(r[u"error"].toString(), u"org.freedesktop.NetworkManager.SecretAgent.UserCanceled"_s);
    }
    void nmNoInteractionNoAlert()
    {
        const int before = m_requests;
        const QJsonObject r = result(ask(NM, u"AskSecrets"_s, {u"Birchwood"_s, u"802-11-wireless-security"_s, QStringList(), 0u}));
        QCOMPARE(r[u"error"].toString(), u"org.freedesktop.NetworkManager.SecretAgent.NoSecrets"_s);
        QCOMPARE(m_requests, before);
    }
    void nmEnterprise()
    {
        auto *w = ask(NM, u"AskSecrets"_s, {u"Campus"_s, u"802-1x"_s, QStringList(), 1u});
        QTRY_VERIFY(m_last);
        QCOMPARE(m_last->kind(), u"8021x"_s);
        QCOMPARE(m_last->user(), u"taylor@school"_s);
        m_last->accept(u"taylor@school"_s, u"pw"_s, false);
        const QJsonObject s = result(w)[u"secrets"][u"802-1x"].toObject();
        QCOMPARE(s[u"identity"].toString(), u"taylor@school"_s);
        QCOMPARE(s[u"password"].toString(), u"pw"_s);
    }
    void nmVpn()
    {
        auto *w = ask(NM, u"AskSecrets"_s, {u"Home VPN"_s, u"vpn"_s, QStringList{u"password"_s}, 1u});
        QTRY_VERIFY(m_last);
        QCOMPARE(m_last->kind(), u"vpn"_s);
        QCOMPARE(m_last->user(), u"taylor"_s);
        QVERIFY(m_last->userReadOnly());
        m_last->accept(u"taylor"_s, u"vpnpw"_s, false);
        QCOMPARE(result(w)[u"secrets"][u"vpn"][u"secrets"][u"password"].toString(), u"vpnpw"_s);
    }
    void nmCancelledByNetworkManager()
    {
        auto *w = ask(NM, u"AskSecrets"_s, {u"Birchwood"_s, u"802-11-wireless-security"_s, QStringList(), 1u});
        QTRY_VERIFY(m_last);
        QPointer<NetRequest> req = m_last;
        // async: the mock calls back into this thread's agent before it replies
        auto *c = ask(NM, u"CancelSecrets"_s, {u"Birchwood"_s, u"802-11-wireless-security"_s});
        QTRY_VERIFY(c->isFinished());
        c->deleteLater();
        QCOMPARE(result(w)[u"error"].toString(), u"org.freedesktop.NetworkManager.SecretAgent.AgentCanceled"_s);
        QTRY_VERIFY(!req || req->answered());   // the alert went away without answering
    }

    // a saved network whose password no longer fits: Control Center's join -> NM -> this agent's alert -> connected
    void nmJoinSavedWithStalePassword()
    {
        WifiJoin j;
        QSignalSpy ended(&j, &WifiJoin::ended);
        j.setInlineRetry(true);
        j.join(u"Old Home"_s, {});
        QTRY_VERIFY(m_last);
        QCOMPARE(m_last->title(), u"The Wi-Fi network \u201cOld Home\u201d requires a WPA2 password."_s);
        QVERIFY(!m_last->error().isEmpty());
        QTRY_COMPARE(ended.size(), 1);
        QCOMPARE(ended.at(0).at(1).toString(), u"agent"_s);   // Control Center closes, the alert is visible
        m_last->accept({}, u"newpass99"_s, false);
        QTRY_COMPARE(ended.size(), 2);
        QCOMPARE(ended.at(1).at(1).toString(), u"connected"_s);
    }
    // a new network's wrong password while Control Center shows its own field: the agent's alert goes away by itself
    void nmInlineRetryDismissesTheAlert()
    {
        WifiJoin j;
        QSignalSpy ended(&j, &WifiJoin::ended);
        j.setInlineRetry(true);
        j.join(u"Birchwood"_s, u"wrongpass"_s);
        QTRY_COMPARE(ended.size(), 1);
        QCOMPARE(ended.at(0).at(1).toString(), u"wrong-password"_s);
        QTRY_VERIFY(!netmock::calls(NM, u"Delete"_s).isEmpty());
        QTRY_VERIFY(!m_last || m_last->answered());
    }

    // ---- BlueZ
    void bluezRegisteredAsDefault()
    {
        const QJsonObject a = netmock::control(u"org.bluez"_s, u"Agent"_s).toObject();
        QCOMPARE(a[u"path"].toString(), u"/org/shelf/bluez/agent"_s);
        QCOMPARE(a[u"capability"].toString(), u"KeyboardDisplay"_s);
        QVERIFY(a[u"default"].toBool());
        netmock::control(u"org.bluez"_s, u"AddNearby"_s);
    }
    void bluezConfirm()
    {
        auto *w = ask(u"org.bluez"_s, u"Pair"_s, {u"11:22:33:00:00:01"_s});
        QTRY_VERIFY(m_last);
        QCOMPARE(m_last->kind(), u"bt-confirm"_s);
        QCOMPARE(m_last->code(), u"123456"_s);
        QCOMPARE(m_last->title(), u"Is this code shown on \u201cBose QC45\u201d?"_s);
        QCOMPARE(m_last->acceptLabel(), u"Pair"_s);
        m_last->accept({}, {}, false);
        const QJsonObject r = result(w);
        QVERIFY(r[u"ok"].toBool());
        QCOMPARE(r[u"mode"].toString(), u"confirm"_s);
    }
    void bluezConfirmRejected()
    {
        auto *w = ask(u"org.bluez"_s, u"Pair"_s, {u"11:22:33:00:00:01"_s});
        QTRY_VERIFY(m_last);
        m_last->reject();
        const QJsonObject r = result(w);
        QVERIFY(!r[u"ok"].toBool());
        QCOMPARE(r[u"error"].toString(), u"org.bluez.Error.AuthenticationRejected"_s);
    }
    void bluezPin()
    {
        auto *w = ask(u"org.bluez"_s, u"Pair"_s, {u"11:22:33:00:00:02"_s});
        QTRY_VERIFY(m_last);
        QCOMPARE(m_last->kind(), u"bt-pin"_s);
        QCOMPARE(m_last->passwordLabel(), u"PIN"_s);
        m_last->accept({}, u"0000"_s, false);
        QVERIFY(result(w)[u"ok"].toBool());
    }
    void bluezDisplayClosedByBluez()
    {
        auto *w = ask(u"org.bluez"_s, u"Pair"_s, {u"11:22:33:00:00:03"_s});
        QTRY_VERIFY(m_last);
        QPointer<NetRequest> req = m_last;
        QCOMPARE(req->kind(), u"bt-display"_s);
        QCOMPARE(req->code(), u"004821"_s);
        QVERIFY(req->acceptLabel().isEmpty());   // only Cancel
        QVERIFY(result(w)[u"ok"].toBool());      // the "keyboard" typed it; bluetoothd's Cancel closes the alert
        QTRY_VERIFY(!req || req->answered());
    }

    // ---- kpasswdserver, with KIO's own client (KPasswdServerClient in a helper process, like a KIO worker)
    static QJsonObject kio(const QStringList &args)
    {
        QProcess p;
        p.start(QStringLiteral(KPASSWD_CLIENT), args);
        // spin this event loop meanwhile: the server under test lives on it
        if (!QTest::qWaitFor([&p] { return p.state() == QProcess::NotRunning; }, 30000))
            p.kill();
        return QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    }
    void kpasswdQueryRememberCheckRemove()
    {
        SecretStore keychain(QDBusConnection::sessionBus());
        QVERIFY(keychain.available());
        ShelfPasswdServer server(&keychain);
        QVERIFY(server.start(QDBusConnection::sessionBus()));
        QCOMPARE(QDBusConnection::sessionBus().interface()->serviceOwner(u"org.kde.kpasswdserver6"_s).value(),
                 QDBusConnection::sessionBus().baseService());   // ours, never an activated kiod6
        struct Shown { QString title, checkLabel, user, error; };
        std::optional<Shown> shown;   // the request itself is gone once answered
        QString answerPw = u"s3cret"_s;
        bool answer = true;
        server.onRequest = [&](NetRequest *r) {
            shown = Shown{r->title(), r->checkLabel(), r->user(), r->error()};
            QTimer::singleShot(50, r, [r, &answer, &answerPw] {
                if (answer)
                    r->accept(u"taylor"_s, answerPw, true);
                else
                    r->reject();
            });
        };
        const QString url = u"smb://nas.local/share"_s;
        QVERIFY(!kio({u"check"_s, url, u"taylor"_s})[u"found"].toBool());   // nothing cached or in the keychain yet

        QJsonObject r = kio({u"query"_s, url, u"taylor"_s});
        QCOMPARE(r[u"result"].toInt(), 0);   // KJob::NoError
        QCOMPARE(r[u"password"].toString(), u"s3cret"_s);
        QVERIFY(r[u"keep"].toBool());
        QVERIFY(shown);
        QCOMPARE(shown->title, u"Enter your name and password for the server \u201cnas.local\u201d."_s);
        QCOMPARE(shown->checkLabel, u"Remember this password in my keychain"_s);
        QCOMPARE(shown->user, u"taylor"_s);

        // "Remember": stored in the (mock) keychain with Shelf's schema
        const QJsonArray created = netmock::calls(u"org.freedesktop.secrets"_s, u"CreateItem"_s, QDBusConnection::sessionBus());
        QCOMPARE(created.size(), 1);
        const QJsonObject attrs = created[0][u"body"][0][u"org.freedesktop.Secret.Item.Attributes"].toObject();
        QCOMPARE(attrs[u"server"].toString(), u"nas.local"_s);
        QCOMPARE(attrs[u"user"].toString(), u"taylor"_s);
        QCOMPARE(attrs[u"protocol"].toString(), u"smb"_s);
        QCOMPARE(created[0][u"body"][1][2].toString(), u"s3cret"_s);

        // cached for the session (another worker, another path on that server)
        r = kio({u"check"_s, u"smb://nas.local/other"_s, u"taylor"_s});
        QVERIFY(r[u"found"].toBool());
        QCOMPARE(r[u"password"].toString(), u"s3cret"_s);

        // after a restart of the agent (empty cache) the keychain still knows it
        {
            ShelfPasswdServer restarted(&keychain);
            KIO::AuthInfo probe;
            probe.url = QUrl(url);
            probe.username = u"taylor"_s;
            QVERIFY(keychain.lookup(SecretStore::attributesFor(u"smb"_s, u"nas.local"_s, 0, u"taylor"_s)));
            KIO::AuthInfo got;
            connect(&restarted, &ShelfPasswdServer::checkAuthInfoAsyncResult, this,
                    [&got](qlonglong, qlonglong, const KIO::AuthInfo &i) { got = i; });
            restarted.checkAuthInfoAsync(probe, 0, 0);
            QTRY_VERIFY(got.isModified());
            QCOMPARE(got.password, u"s3cret"_s);
        }

        // a wrong password: KIO asks again with an error line
        shown.reset();
        answerPw = u"better"_s;
        r = kio({u"query"_s, url, u"taylor"_s, u"The password is incorrect."_s});
        QCOMPARE(r[u"password"].toString(), u"better"_s);
        QVERIFY(shown);
        QCOMPARE(shown->error, u"The password is incorrect."_s);

        // Cancel
        answer = false;
        r = kio({u"query"_s, u"sftp://pi.local/"_s});
        QCOMPARE(r[u"result"].toInt(), int(KIO::ERR_USER_CANCELED));
        QVERIFY(r[u"password"].toString().isEmpty());

        // removeAuthInfo: out of the cache and the keychain
        kio({u"remove"_s, u"nas.local"_s, u"smb"_s, u"taylor"_s});
        QTRY_VERIFY(!netmock::calls(u"org.freedesktop.secrets"_s, u"Delete"_s, QDBusConnection::sessionBus()).isEmpty());
        QVERIFY(!kio({u"check"_s, url, u"taylor"_s})[u"found"].toBool());

        // no keychain running: the sheet doesn't offer to remember
        netmock::stop(m_secrets);
        m_secrets = nullptr;
        answer = true;
        shown.reset();
        r = kio({u"query"_s, u"webdav://cloud.local/"_s});
        QCOMPARE(r[u"result"].toInt(), 0);
        QVERIFY(shown);
        QVERIFY(shown->checkLabel.isEmpty());
        QDBusConnection::sessionBus().unregisterService(u"org.kde.kpasswdserver6"_s);
    }
};

QTEST_GUILESS_MAIN(TestNetAgent)
#include "tst_netagent.moc"
