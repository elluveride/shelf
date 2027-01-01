// The QR code on the screen says what it should (read back with Prison's scanner), at the size it is shown
#include <Prison/ImageScanner>
#include <Prison/ScanResult>
#include <QPainter>
#include <QTest>

#include "qrcode.h"

class TestQr : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void readBack()
    {
        const QString link = QStringLiteral("SHELF-PHONE:1:47321:AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8:yMnKy8zNzs_Q0dLT1NXW1w:192.168.1.20,10.0.0.5,172.16.254.254");   // vectors.json
        QrCode code;
        for (int side : {440, 220}) {
            QSize size;
            const QImage i = code.requestImage(QString::fromLatin1(QUrl::toPercentEncoding(link)), &size, {side, side});
            QVERIFY(!i.isNull());
            QCOMPARE(i.pixelColor(0, 0), QColor(Qt::white));
            QImage paper(side + 56, side + 56, QImage::Format_RGB32);   // as on its white card
            paper.fill(Qt::white);
            QPainter(&paper).drawImage(28, 28, i);
            QCOMPARE(Prison::ImageScanner::scan(paper).text(), link);
        }
    }
};

QTEST_MAIN(TestQr)
#include "tst_qr.moc"
