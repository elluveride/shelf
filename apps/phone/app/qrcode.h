#pragma once
#include <QQuickImageProvider>
#include <QUrl>

#include <Prison/Barcode>

// image://qr/<percent-encoded text>: black on white in both modes, or cameras miss it
class QrCode : public QQuickImageProvider
{
public:
    QrCode() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override
    {
        auto code = Prison::Barcode::create(Prison::QRCode);
        code->setData(QUrl::fromPercentEncoding(id.toUtf8()));
        code->setBackgroundColor(Qt::white);
        code->setForegroundColor(Qt::black);
        const QSize s = wanted.isEmpty() ? QSize(440, 440) : wanted;
        const QImage i = code->toImage(s);
        if (size)
            *size = i.size();
        return i;
    }
};
