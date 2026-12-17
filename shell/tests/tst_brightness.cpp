#include "brightness.h"

#include <QTest>

class TestBrightness : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void parsesKWinOutputs()
    {
        // trimmed `kscreen-doctor -j` from the owner's box (KWin 6.8, two desktop monitors, no backlight)
        const QByteArray json = R"({"outputs":[
            {"name":"HDMI-A-1","enabled":true,"priority":2,"brightness":1},
            {"name":"DP-1","enabled":true,"priority":1,"brightness":0.8},
            {"name":"DP-2","enabled":false,"priority":3,"brightness":1}]})";
        const auto b = Brightness::parseKScreen(json);
        QCOMPARE(b.names, (QStringList{u"DP-1"_qs, u"HDMI-A-1"_qs}));   // main first, disabled left out
        QCOMPARE(b.value, 0.8);
        QCOMPARE(Brightness::kscreenArgs(b.names, 0.456),
                 (QStringList{u"output.DP-1.brightness.46"_qs, u"output.HDMI-A-1.brightness.46"_qs}));
    }
    void noBrightnessOffered()
    {
        const auto b = Brightness::parseKScreen(R"({"outputs":[{"name":"Virtual-1","enabled":true,"priority":1}]})");
        QVERIFY(b.names.isEmpty());
        QCOMPARE(b.value, -1.0);
        QVERIFY(Brightness::parseKScreen("not json").names.isEmpty());
        QCOMPARE(Brightness::kscreenArgs({u"DP-1"_qs}, 7), QStringList{u"output.DP-1.brightness.100"_qs});
    }
};

QTEST_GUILESS_MAIN(TestBrightness)
#include "tst_brightness.moc"
