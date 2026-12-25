#include "sleepreport.h"

#include <QTest>

class TestSleepReport : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void speaksOnlyWhenItWentWrong_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<bool>("warns");
        QTest::addColumn<bool>("refused");
        QTest::newRow("no answer") << QByteArray() << false << false;
        QTest::newRow("not JSON") << QByteArray("oops") << false << false;
        QTest::newRow("never slept") << QByteArray(R"({"last":null})") << false << false;
        QTest::newRow("woke") << QByteArray(R"({"last":{"how":"woke","time":1796791458}})") << false << false;
        QTest::newRow("under way") << QByteArray(R"({"last":{"how":"going","time":1796791458}})") << false << false;
        QTest::newRow("lost") << QByteArray(R"({"last":{"how":"lost","time":1796791458}})") << true << false;
        QTest::newRow("refused") << QByteArray(R"({"last":{"how":"refused","time":1796791458,"why":"a device refused to sleep"}})") << false << true;
    }
    void speaksOnlyWhenItWentWrong()
    {
        QFETCH(QByteArray, json);
        QTEST(!SleepReport::warning(json).isEmpty(), "warns");
        QTEST(!SleepReport::refusal(json, QDateTime::fromSecsSinceEpoch(1796791470)).isEmpty(), "refused");
    }
    void anOldRefusalIsNoNews()
    {
        const QByteArray json = R"({"last":{"how":"refused","time":1796791458,"why":"a device refused to sleep"}})";
        QVERIFY(!SleepReport::refusal(json, QDateTime::fromSecsSinceEpoch(1796791458 + 60)).isEmpty());
        QVERIFY(SleepReport::refusal(json, QDateTime::fromSecsSinceEpoch(1796791458 + 3600)).isEmpty());
    }
    void words()
    {
        qputenv("TZ", "America/Phoenix");
        QVERIFY(SleepReport::warning(R"({"last":{"how":"lost","time":1796791458}})", QLocale(QLocale::English)).contains(u"December 8"));
        QVERIFY(SleepReport::refusal(R"({"last":{"how":"refused","time":1796791458,"why":"something asked the computer to wake up while"}})",
                                      QDateTime::fromSecsSinceEpoch(1796791470)).contains(u"woke it"));
    }
};

QTEST_GUILESS_MAIN(TestSleepReport)
#include "tst_sleepreport.moc"
