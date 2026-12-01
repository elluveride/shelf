// Screenshot naming (macOS convention) and raw-buffer decoding.
#include "screenshots.h"

#include <QTemporaryDir>
#include <QTest>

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
    void unique()
    {
        QTemporaryDir d;
        const QString name = QStringLiteral("Screenshot x.png");
        QCOMPARE(Screenshots::uniquePath(d.path(), name), d.filePath(name));
        QFile(d.filePath(name)).open(QIODevice::WriteOnly);
        QCOMPARE(Screenshots::uniquePath(d.path(), name), d.filePath(QStringLiteral("Screenshot x (2).png")));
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
