// Settings > Network > VPN against tools/dev/netmock/mock-nm.py on a private stand-in system bus; never the real NetworkManager.
#include "commandrunner.h"
#include "netmock.h"
#include "vpn.h"
#include "wireguardfile.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

static const QByteArray Key = QByteArray(32, 'k').toBase64(), Pub = QByteArray(32, 'p').toBase64(), Shared = QByteArray(32, 's').toBase64();
static const QByteArray Good = "[Interface]\n# a comment\nPrivateKey = " + Key + "\nAddress = 10.2.0.2/32, fd00::2/64\nDNS = 10.2.0.1, home.lan\nMTU=1420\n\n"
                               "[Peer]\nPublicKey = " + Pub + "\nPresharedKey = " + Shared + "\nAllowedIPs = 0.0.0.0/0, ::/0\nEndpoint = vpn.example.org:51820\nPersistentKeepalive = 25\n";

struct FakeRunner : CommandRunner {
    QStringList calls;
    int code = 0;
    void run(const QString &program, const QStringList &args, int, QObject *, Done done) override
    {
        calls << program + u' ' + args.join(u' ');
        done(code, code ? u"auth-user-pass secretline"_s : QString());
    }
    bool hasProgram(const QString &) const override { return true; }
};

static QStringList s_log;
static void keepLog(QtMsgType, const QMessageLogContext &, const QString &m) { s_log << m; }

class TestVpn : public QObject
{
    Q_OBJECT
    QProcess *m_nm = nullptr;
    const QString NM = u"org.freedesktop.NetworkManager"_s;
    static QVariantMap row(const Vpn &v, const QString &name)
    {
        for (const QVariant &c : v.connections())
            if (c.toMap().value(u"name"_s).toString() == name)
                return c.toMap();
        return {};
    }
    static QString state(const Vpn &v, const QString &name) { return row(v, name).value(u"state"_s).toString(); }
    static QUrl put(const QTemporaryDir &t, const QString &name, const QByteArray &text)
    {
        QFile f(t.filePath(name));
        if (!f.open(QIODevice::WriteOnly) || f.write(text) != text.size())
            qFatal("no temporary file");
        return QUrl::fromLocalFile(f.fileName());
    }

private Q_SLOTS:
    void init()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real NetworkManager");
        m_nm = netmock::start(u"mock-nm.py"_s);
    }
    void cleanup()
    {
        netmock::stop(m_nm);
        m_nm = nullptr;
    }

    void wireGuardFile()
    {
        QString problem;
        const auto s = WireGuardFile::parse(Good, u"My Home VPN (fast)"_s, &problem);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QCOMPARE(s[u"connection"_s][u"id"_s].toString(), u"My Home VPN (fast)"_s);
        QCOMPARE(s[u"connection"_s][u"interface-name"_s].toString(), u"My-Home-VPN-fas"_s);
        QCOMPARE(s[u"connection"_s][u"autoconnect"_s], QVariant(false));
        QCOMPARE(s[u"wireguard"_s][u"private-key"_s].toByteArray(), Key);
        const auto peers = s[u"wireguard"_s][u"peers"_s].value<QList<QVariantMap>>();
        QCOMPARE(peers.size(), 1);
        QCOMPARE(peers[0][u"allowed-ips"_s].toStringList(), (QStringList{u"0.0.0.0/0"_s, u"::/0"_s}));
        QCOMPARE(peers[0][u"persistent-keepalive"_s].toUInt(), 25u);
        QCOMPARE(s[u"ipv4"_s][u"dns-data"_s].toStringList(), QStringList{u"10.2.0.1"_s});
        QCOMPARE(s[u"ipv4"_s][u"dns-search"_s].toStringList(), QStringList{u"home.lan"_s});
        QCOMPARE(s[u"ipv4"_s][u"dns-priority"_s].toInt(), -50);
        QCOMPARE(s[u"ipv6"_s][u"address-data"_s].value<QList<QVariantMap>>().at(0)[u"prefix"_s].toUInt(), 64u);
        QVERIFY(!s[u"ipv6"_s].contains(u"dns-data"_s));

        const auto with = [](const QByteArray &from, const QByteArray &to) { QByteArray t = Good; return t.replace(from, to); };
        const QList<std::pair<QByteArray, QString>> bad{
            {"", u"isn’t a WireGuard"_s}, {"client\nremote x 1194\n", u"isn’t a WireGuard"_s}, {QByteArray("\0\1", 2), u"isn’t a WireGuard"_s},
            {with("PrivateKey", "PrivateKeys"), u"PrivateKeys"_s}, {with(Key, "short"), u"PrivateKey"_s}, {with("0.0.0.0/0", "0.0.0.0/40"), u"AllowedIPs"_s},
            {with(":51820", ":99999"), u"Endpoint"_s}, {with("MTU=1420", "PostUp = rm -rf /"), u"administrator"_s},
            {with("Address = 10.2.0.2/32, fd00::2/64\n", ""), u"address is missing"_s}, {with("PublicKey = " + Pub, ""), u"public key"_s}};
        for (const auto &[text, why] : bad) {
            QVERIFY(WireGuardFile::parse(text, u"x"_s, &problem).isEmpty());
            QVERIFY2(problem.contains(why), qPrintable(problem));
            QVERIFY(!problem.contains(QString::fromLatin1(Key)) && !problem.contains(u"short"_s));
        }
        QCOMPARE(WireGuardFile::interfaceName(u"../.."_s), u"..-.."_s);
        QCOMPARE(WireGuardFile::interfaceName(u"日本"_s), u"wg0"_s);
    }

    void switching()
    {
        FakeRunner r;
        Vpn v(QDBusConnection::systemBus(), &r, {}, nullptr);
        QTest::qWait(100);
        QVERIFY(netmock::calls(NM, u"ListConnections"_s).isEmpty());   // idle until the pane is open
        v.setActive(true);
        QTRY_COMPARE(v.connections().size(), 3);   // not the Wi-Fi networks
        QCOMPARE(row(v, u"Home"_s)[u"kind"_s].toString(), u"WireGuard"_s);
        QCOMPARE(row(v, u"School"_s)[u"kind"_s].toString(), u"OpenVPN"_s);
        QCOMPARE(v.summary(), u"Not Connected"_s);
        v.connectTo(row(v, u"Home"_s)[u"path"_s].toString());
        QCOMPARE(state(v, u"Home"_s), u"connecting"_s);
        QTRY_COMPARE(state(v, u"Home"_s), u"on"_s);
        QCOMPARE(v.summary(), u"Connected"_s);
        v.disconnectFrom(row(v, u"Home"_s)[u"path"_s].toString());
        QTRY_COMPARE(state(v, u"Home"_s), u"off"_s);
        QVERIFY(row(v, u"Home"_s)[u"error"_s].toString().isEmpty());
        v.connectTo(row(v, u"Dead End"_s)[u"path"_s].toString());
        QTRY_VERIFY(row(v, u"Dead End"_s)[u"error"_s].toString().contains(u"respond"_s));
        QCOMPARE(state(v, u"Dead End"_s), u"off"_s);
        v.connectTo(row(v, u"School"_s)[u"path"_s].toString());   // no agent here
        QTRY_VERIFY(row(v, u"School"_s)[u"error"_s].toString().contains(u"password"_s));
        v.remove(row(v, u"Dead End"_s)[u"path"_s].toString());
        QTRY_COMPARE(v.connections().size(), 2);
        netmock::stop(m_nm);
        m_nm = nullptr;
        QTRY_VERIFY(!v.serviceRunning());
        QVERIFY(v.connections().isEmpty());
    }

    void importing()
    {
        s_log.clear();
        const auto before = qInstallMessageHandler(keepLog);
        QTemporaryDir t, plugins;
        FakeRunner r;
        Vpn v(QDBusConnection::systemBus(), &r, {plugins.path()}, nullptr);
        v.setActive(true);
        QTRY_COMPARE(v.connections().size(), 3);
        QSignalSpy imported(&v, &Vpn::imported);
        v.importFile(put(t, u"Trip.conf"_s, Good));
        QTRY_COMPARE(imported.size(), 1);
        QTRY_COMPARE(state(v, u"Trip"_s), u"off"_s);   // added, not connected
        QVERIFY(netmock::calls(NM, u"ActivateConnection"_s).isEmpty());
        v.importFile(put(t, u"refused.conf"_s, Good));
        QTRY_VERIFY(v.problem().contains(u"accept"_s));
        QVERIFY(!v.problem().contains(QString::fromLatin1(Key)));
        v.importFile(put(t, u"broken.conf"_s, "[Interface]\nPrivateKey = nonsense\n"));
        QVERIFY(v.problem().contains(u"PrivateKey"_s));
        v.importFile(QUrl::fromLocalFile(t.filePath(u"gone.conf"_s)));
        QVERIFY(v.problem().contains(u"gone.conf"_s));

        const QUrl ovpn = put(t, u"Work.ovpn"_s, "client\n");
        v.importFile(ovpn);
        QVERIFY(v.problem().contains(u"networkmanager-openvpn"_s));
        QVERIFY(r.calls.isEmpty());
        QFile(plugins.filePath(u"nm-openvpn-service.name"_s)).open(QIODevice::WriteOnly) ? void() : qFatal("no plugin file");
        v.importFile(ovpn);
        QCOMPARE(r.calls, QStringList{u"nmcli connection import type openvpn file "_s + ovpn.toLocalFile()});
        QCOMPARE(imported.size(), 2);
        r.code = 10;
        v.importFile(ovpn);
        QVERIFY(v.problem().contains(u"Work"_s) && !v.problem().contains(u"secretline"_s));
        qInstallMessageHandler(before);
        for (const QString &l : std::as_const(s_log))
            QVERIFY2(!l.contains(QString::fromLatin1(Key)) && !l.contains(QString::fromLatin1(Shared)), "a key in the log");
    }
};

QTEST_GUILESS_MAIN(TestVpn)
#include "tst_vpn.moc"
