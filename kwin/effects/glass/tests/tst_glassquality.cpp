// The level a computer's glass begins with, and what it may cost there (glassquality.h)
#include "glassquality.h"
#include "shelf_tokens.h"

#include <QTest>

class TstGlassQuality : public QObject
{
    Q_OBJECT
    static constexpr double token = shelf::tokens::glassFrameBudgetMs;
private Q_SLOTS:
    void budget()
    {
        // the screens it was tuned on keep the token's
        QCOMPARE(GlassQuality::budgetMs(token, 239760), 1.5);
        QCOMPARE(GlassQuality::budgetMs(token, 200000), 1.5);
        QCOMPARE(qRound(GlassQuality::budgetMs(token, 144000) * 10), 21);
        QCOMPARE(qRound(GlassQuality::budgetMs(token, 60000) * 10), 50);
        QVERIFY(GlassQuality::budgetMs(token, 0) > 0);   // a virtual output without a rate
    }
    void start_data()
    {
        QTest::addColumn<double>("full");
        QTest::addColumn<double>("reduced");
        QTest::addColumn<int>("mHz");
        QTest::addColumn<int>("level");
        QTest::newRow("fast card, fast screen") << 0.4 << 0.3 << 239760 << int(GlassQuality::Full);
        QTest::newRow("still waking up") << 2.9 << 1.0 << 239760 << int(GlassQuality::Full);
        QTest::newRow("too slow for 240 Hz") << 3.5 << 2.0 << 239760 << int(GlassQuality::Reduced);
        QTest::newRow("the same card at 60 Hz") << 3.5 << 2.0 << 60000 << int(GlassQuality::Full);
        QTest::newRow("old laptop") << 14.0 << 9.0 << 60000 << int(GlassQuality::Reduced);
        QTest::newRow("hopeless") << 60.0 << 40.0 << 60000 << int(GlassQuality::Off);
    }
    void start()
    {
        QFETCH(double, full);
        QFETCH(double, reduced);
        QFETCH(int, mHz);
        QTEST(int(GlassQuality::start(full, reduced, token, mHz)), "level");
    }
};

QTEST_GUILESS_MAIN(TstGlassQuality)
#include "tst_glassquality.moc"
