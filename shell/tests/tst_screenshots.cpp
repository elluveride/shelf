// Screenshot naming (macOS convention) and raw-buffer decoding.
#include "screenshots.h"

#include <QRandomGenerator>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <sys/resource.h>

class TestScreenshots : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void fileName()
    {
        QCOMPARE(Screenshots::fileNameFor(QDateTime(QDate(2026, 11, 30), QTime(17, 48, 3))),
                 QStringLiteral("Screenshot 2026-11-30 at 5.48.03 PM.png"));
        QCOMPARE(Screenshots::fileNameFor(QDateTime(QDate(2027, 1, 2), QTime(0, 5, 9))),
                 QStringLiteral("Screenshot 2027-01-02 at 12.05.09 AM.png"));
    }
    void givenUp()   // Jarvis' "+" waits for a picture or for this
    {
        Screenshots s(nullptr);
        QSignalSpy cancelled(&s, &Screenshots::cancelled);
        s.cancelSelection();
        QCOMPARE(cancelled.count(), 0);   // there was none
        s.beginSelection();
        s.cancelSelection();
        QCOMPARE(cancelled.count(), 1);
        s.beginSelection();
        s.captureArea(10, 10, 0, 0);
        QCOMPARE(cancelled.count(), 2);
        s.beginSelection();
        s.captureArea(10, 10, 50, 40);   // `s` is gone before KWin would be asked
        QVERIFY(!s.selecting());
        QCOMPARE(cancelled.count(), 2);
    }
    void unique()
    {
        QTemporaryDir d;
        const QString name = QStringLiteral("Screenshot x.png");
        QCOMPARE(Screenshots::uniquePath(d.path(), name), d.filePath(name));
        QFile(d.filePath(name)).open(QIODevice::WriteOnly);
        QCOMPARE(Screenshots::uniquePath(d.path(), name), d.filePath(QStringLiteral("Screenshot x (2).png")));
    }
    void fullDisk()   // no half picture on the Desktop, and the ones there stay
    {
        QTemporaryDir home;
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        const QDir desktop(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
        QVERIFY(desktop.path().startsWith(home.path()));
        QImage noise(400, 400, QImage::Format_RGB32);
        for (int y = 0; y < 400; ++y)
            for (int x = 0; x < 400; ++x)
                noise.setPixel(x, y, QRandomGenerator::global()->generate());
        Screenshots s(nullptr);
        QSignalSpy failed(&s, &Screenshots::failed);
        const QString first = s.write(noise, QStringLiteral("Screenshot x.png"));
        QCOMPARE(first, desktop.filePath(QStringLiteral("Screenshot x.png")));
        QCOMPARE(QImage(first).size(), noise.size());
        std::signal(SIGXFSZ, SIG_IGN);
        rlimit old, small{65536, RLIM_INFINITY};
        ::getrlimit(RLIMIT_FSIZE, &old);
        small.rlim_max = old.rlim_max;
        ::setrlimit(RLIMIT_FSIZE, &small);
        const QString second = s.write(noise, QStringLiteral("Screenshot x.png"));
        ::setrlimit(RLIMIT_FSIZE, &old);
        QCOMPARE(second, QString());
        QCOMPARE(failed.count(), 1);
        QCOMPARE(desktop.entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("Screenshot x.png")});
        QCOMPARE(QImage(first).size(), noise.size());
        QCOMPARE(s.write(noise, QStringLiteral("Screenshot x.png")), desktop.filePath(QStringLiteral("Screenshot x (2).png")));
    }
    void raw()
    {
        // 2x1 RGBA8888 (KWin hands out format 16/17): red, green
        const QByteArray data("\xff\x00\x00\xff\x00\xff\x00\xff", 8);
        const QImage img = Screenshots::imageFromRaw(data, {{QStringLiteral("width"), 2}, {QStringLiteral("height"), 1},
                                                           {QStringLiteral("stride"), 8}, {QStringLiteral("format"), int(QImage::Format_RGBA8888)}});
        QCOMPARE(img.size(), QSize(2, 1));
        QCOMPARE(QColor(img.pixel(0, 0)), QColor(Qt::red));
        QCOMPARE(QColor(img.pixel(1, 0)), QColor(Qt::green));
        QVERIFY(Screenshots::imageFromRaw(QByteArray(4, 0), {{QStringLiteral("width"), 2}, {QStringLiteral("height"), 2},
                                                              {QStringLiteral("stride"), 8}}).isNull());  // short buffer
    }
};

QTEST_GUILESS_MAIN(TestScreenshots)
#include "tst_screenshots.moc"
