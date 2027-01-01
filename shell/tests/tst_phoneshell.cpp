// The shell's side of the phone: what of the clipboard may leave, and the battery row
#include <QMimeData>
#include <QTest>
#include <QUrl>

#include "phoneclipboard.h"

class TestPhoneShell : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void whatMayLeave()
    {
        QMimeData m;
        m.setText(QStringLiteral("hello"));
        QCOMPARE(PhoneClipboard::shareable(&m), QStringLiteral("hello"));
        m.setData(QStringLiteral("x-kde-passwordManagerHint"), "secret");
        QCOMPARE(PhoneClipboard::shareable(&m), QString());
        QCOMPARE(PhoneClipboard::shareable(nullptr), QString());
        QMimeData files;
        files.setUrls({QUrl(QStringLiteral("file:///home/x/taxes.pdf"))});
        files.setText(QStringLiteral("/home/x/taxes.pdf"));
        QCOMPARE(PhoneClipboard::shareable(&files), QString());
        QMimeData page;
        page.setUrls({QUrl(QStringLiteral("https://example.com/"))});
        page.setText(QStringLiteral("https://example.com/"));
        QCOMPARE(PhoneClipboard::shareable(&page), QStringLiteral("https://example.com/"));
        QMimeData picture;
        picture.setData(QStringLiteral("image/png"), "x");
        QCOMPARE(PhoneClipboard::shareable(&picture), QString());
        QMimeData huge;
        huge.setText(QString(65537, u'x'));
        QCOMPARE(PhoneClipboard::shareable(&huge), QString());
    }
};

QTEST_MAIN(TestPhoneShell)
#include "tst_phoneshell.moc"
