// The automatic part of docs/icons.md: an app Shelf has never heard of, installed while the process runs.
#include "icons.h"

#include <QDir>
#include <QFile>
#include <QPainter>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using ShelfKit::Icons;
using ShelfKit::IconWatcher;

class TestIcons : public QObject
{
    Q_OBJECT
    QTemporaryDir m_data;

    void install(const QString &id, const QImage &art)
    {
        const QString icons = m_data.path() + u"/icons/hicolor/256x256/apps/"_s;
        QVERIFY(art.save(icons + id + u".png"_s));
        QFile f(m_data.path() + u"/applications/"_s + id + u".desktop"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Desktop Entry]\nType=Application\nName=New\nExec=true\nIcon=" + id.toUtf8() + "\n");
    }
    static QImage disc(QColor c)   // a round logo on nothing
    {
        QImage i(256, 256, QImage::Format_ARGB32_Premultiplied);
        i.fill(Qt::transparent);
        QPainter p(&i);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(40, 90, 176, 76);
        return i;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_data.path().toUtf8());
        QVERIFY(QDir().mkpath(m_data.path() + u"/applications"_s));
        QVERIFY(QDir().mkpath(m_data.path() + u"/icons/hicolor/256x256/apps"_s));
        (void)IconWatcher::instance();
    }

    void appInstalledWhileRunning()
    {
        const QString id = u"com.example.neverheardof"_s;
        QCOMPARE(Icons::look(id).source, Icons::Source::Letter);
        QSignalSpy changed(IconWatcher::instance(), &IconWatcher::changed);
        const int before = IconWatcher::instance()->revision();
        install(id, disc(QColor(220, 40, 40)));
        QTRY_VERIFY_WITH_TIMEOUT(!changed.isEmpty(), 10000);
        QVERIFY(IconWatcher::instance()->revision() > before);   // part of AppIcon's URL: every view asks again
        QCOMPARE(Icons::forApp(id, id), id);
        const Icons::Look l = Icons::look(id);
        QCOMPARE(l.source, Icons::Source::Theme);
        QCOMPARE(l.treatment, u"tinted"_s);
    }

    void fittedToTheShape()
    {
        for (const bool dark : {false, true})
            for (const int px : {16, 32, 128, 1024}) {
                const QImage i = Icons::render(u"com.example.neverheardof"_s, px, dark).convertToFormat(QImage::Format_ARGB32);
                QCOMPARE(i.size(), QSize(px, px));
                QCOMPARE(qAlpha(i.pixel(0, 0)), 0);                       // the icon grid's margin
                QVERIFY(qAlpha(i.pixel(px / 2, px / 5)) > 240);           // the body, above the logo
                const QColor back = i.pixelColor(px / 2, px / 5);
                if (px >= 128)
                    QVERIFY2(back.red() > back.blue(), "the background takes the logo's hue, no grey plate");
            }
    }

    void shelfArtWinsOverAForeignIcon()   // found by desktop id, icon name and window class
    {
        QCOMPARE(Icons::forApp(u"org.shelf.finder"_s, u"system-file-manager"_s), u"finder"_s);
        QCOMPARE(Icons::forApp(u"org.shelf.setupassistant"_s, u"shelf-system-settings"_s), u"setup-assistant"_s);
        QCOMPARE(Icons::forApp(u"x"_s, u"org.shelf.settings"_s), u"system-settings"_s);
        QCOMPARE(Icons::forApp(u"x"_s, QString(), u"org.shelf.terminal"_s), u"terminal"_s);
    }
};

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
