// Control Center's Night Shift: what a click does in each state (nothing here talks to KWin or writes a config)
#include "nightlight.h"

#include <QTest>

using namespace Qt::StringLiterals;
using Config = NightLight::Config;
using Step = NightLight::Step;

static QVariantMap live(bool enabled, bool constant, bool daylight, bool inhibited = false)
{
    return {{u"available"_s, true}, {u"enabled"_s, enabled}, {u"mode"_s, constant ? 0u : 1u}, {u"daylight"_s, daylight}, {u"inhibited"_s, inhibited}};
}

class TestNightLight : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void state()
    {
        QVERIFY(!NightLight::isOn({}));
        QVERIFY(!NightLight::isOn(live(false, false, false)));
        QVERIFY(!NightLight::isOn(live(true, false, true)));    // scheduled, but it is day
        QVERIFY(NightLight::isOn(live(true, false, false)));
        QVERIFY(!NightLight::isOn(live(true, false, false, true)));
        QVERIFY(NightLight::isOn(live(true, true, true)));
    }
    void offByDefault()   // on, then off again: as it was
    {
        const Config off{}, constant{.active = true, .constant = true};
        QCOMPARE(NightLight::next(live(false, false, true), off, off), (Step{.kind = Step::Write, .config = constant}));
        QCOMPARE(NightLight::next(live(true, true, true), constant, off), (Step{.kind = Step::Write, .config = off}));
    }
    void scheduleSurvives()
    {
        const Config schedule{.active = true, .constant = false}, constant{.active = true, .constant = true};
        // at night: paused and resumed, nothing written
        QCOMPARE(NightLight::next(live(true, false, false), schedule, {}).kind, Step::Pause);
        QCOMPARE(NightLight::next(live(true, false, false, true), schedule, {}).kind, Step::Resume);
        // by day: warm now, then back to the schedule
        QCOMPARE(NightLight::next(live(true, false, true), schedule, {}), (Step{.kind = Step::Write, .config = constant}));
        QCOMPARE(NightLight::next(live(true, true, true), constant, schedule), (Step{.kind = Step::Write, .config = schedule}));
        // night fell meanwhile: off has to mean off although the schedule says warm
        QCOMPARE(NightLight::next(live(true, true, false), constant, schedule), (Step{.kind = Step::Write, .config = schedule, .pause = true}));
    }
};

QTEST_GUILESS_MAIN(TestNightLight)
#include "tst_nightlight.moc"
