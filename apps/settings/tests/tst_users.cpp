// Settings > Users & Groups against tools/dev/netmock/mock-accounts.py on a private stand-in system bus, in a temp HOME
#include "netmock.h"
#include "users.h"

#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestUsers : public QObject
{
    Q_OBJECT
    QTemporaryDir m_home;
    QProcess *m_mock = nullptr;
    static QVariantMap me(const UsersBackend &u) { return u.users().value(0).toMap(); }

private Q_SLOTS:
    void initTestCase()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real AccountsService");
        qputenv("HOME", m_home.path().toLocal8Bit());
        qputenv("XDG_DATA_HOME", m_home.filePath(u"data"_s).toLocal8Bit());
        QCOMPARE(QDir::homePath(), m_home.path());
        m_mock = netmock::start(u"mock-accounts.py"_s);
    }
    void cleanupTestCase() { netmock::stop(m_mock); }

    void names()
    {
        QVERIFY(UsersBackend::nameProblem(u"Tanner"_s).isEmpty());
        QVERIFY(UsersBackend::nameProblem(u"Zo\u00eb O\u2019Neill"_s).isEmpty());
        for (const QString &bad : {u""_s, u"  "_s, u"a:b"_s, u"a,b"_s, u"a\nb"_s, QString(300, u'x')})
            QVERIFY2(!UsersBackend::nameProblem(bad).isEmpty(), qPrintable(bad));
    }
    void realName()
    {
        UsersBackend u(nullptr);
        QVERIFY(u.canEdit());
        QCOMPARE(u.source(), u"accountsservice"_s);
        QCOMPARE(me(u)[u"name"_s], me(u)[u"login"_s]);
        u.setRealName(u" Tanner "_s);
        QTRY_COMPARE(me(u)[u"name"_s].toString(), u"Tanner"_s);
        u.setRealName(u"root:x"_s);   // never sent
        u.setRealName(u"Refused"_s);
        QTRY_VERIFY(u.problem().contains(u"Not authorized"_s));
        QCOMPARE(me(u)[u"name"_s].toString(), u"Tanner"_s);
        QCOMPARE(netmock::calls(u"org.freedesktop.Accounts"_s, u"SetRealName"_s).size(), 2);
    }
    void picture()
    {
        UsersBackend u(nullptr);
        QVERIFY(me(u)[u"icon"_s].toString().isEmpty());
        QImage img(300, 200, QImage::Format_RGB32);
        img.fill(Qt::red);
        const QString file = m_home.filePath(u"red.png"_s);
        QVERIFY(img.save(file));
        u.setPicture(QUrl::fromLocalFile(m_home.filePath(u"missing.png"_s)));
        QVERIFY(!u.problem().isEmpty());
        u.setPicture(QUrl::fromLocalFile(file));
        QTRY_COMPARE(me(u)[u"icon"_s].toString(), QUrl::fromLocalFile(m_home.filePath(u".face.icon"_s)).toString());
        QVERIFY(u.problem().isEmpty());
        QCOMPARE(QImage(m_home.filePath(u".face"_s)).size(), QSize(512, 512));
        QVERIFY(QFileInfo(m_home.filePath(u".face.icon"_s)).size() < 1024 * 1024);   // AccountsService's limit
    }
};

QTEST_GUILESS_MAIN(TestUsers)
#include "tst_users.moc"
