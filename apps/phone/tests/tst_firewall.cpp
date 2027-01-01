// What the pairing page says about a firewall, and that nothing but addresses gets into a command for sudo
#include <QTemporaryDir>
#include <QTest>

#include "firewall.h"

using namespace Qt::StringLiterals;

class TestFirewall : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void ufw_data()
    {
        QTest::addColumn<QByteArray>("conf");
        QTest::addColumn<bool>("on");
        QTest::newRow("on") << QByteArray("# Set to yes to start on boot.\nENABLED=yes\nLOGLEVEL=low\n") << true;
        QTest::newRow("quoted") << QByteArray("ENABLED=\"yes\"\n") << true;
        QTest::newRow("off") << QByteArray("# ENABLED=yes\nENABLED=no\n") << false;
        QTest::newRow("empty") << QByteArray() << false;
    }
    void ufw()
    {
        QFETCH(QByteArray, conf);
        QFETCH(bool, on);
        QTemporaryDir d;
        QFile f(d.filePath(u"ufw.conf"_s));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(conf) == conf.size());
        f.close();
        QCOMPARE(firewall::on(f.fileName()), on ? u"ufw"_s : QString());
        QCOMPARE(firewall::on(d.filePath(u"none"_s)), QString());
    }
    void commands()
    {
        QCOMPARE(firewall::command(u"ufw"_s, {u"192.168.1.0/24"_s}, 47321), u"sudo ufw allow from 192.168.1.0/24 to any port 47321 proto tcp"_s);
        QCOMPARE(firewall::command(u"ufw"_s, {u"192.168.1.0/24"_s, u"10.0.0.0/8"_s}, 47321).count(u"sudo ufw"_s), 2);
        QCOMPARE(firewall::command(u"firewalld"_s, {u"10.0.0.0/8"_s}, 47321),
                 u"sudo firewall-cmd --permanent --add-rich-rule='rule family=\"ipv4\" source address=\"10.0.0.0/8\" port port=\"47321\" protocol=\"tcp\" accept' && sudo firewall-cmd --reload"_s);
        QCOMPARE(firewall::command(QString(), {u"10.0.0.0/8"_s}, 47321), QString());
        for (const QString &bad : {u"1.2.3.4/24; rm -rf ~"_s, u"$(id)"_s, u"1.2.3.0/24\n"_s, u""_s})
            QCOMPARE(firewall::command(u"ufw"_s, {bad}, 47321), QString());
    }
};

QTEST_GUILESS_MAIN(TestFirewall)
#include "tst_firewall.moc"
