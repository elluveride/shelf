// Quick Look model: classification, Finder-style metadata text, and the Show/Hide/Toggle/navigation API that
// the D-Bus adaptor forwards to.
#include <QBuffer>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "previewinfo.h"
#include "quicklook.h"

using namespace Qt::StringLiterals;
using QuickLookInfo::Kind;

class TestQuickLook : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    QString write(const QString &name, const QByteArray &data)
    {
        const QString p = m_dir.filePath(name);
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly))
            qFatal("cannot write %s", qPrintable(p));
        f.write(data);
        return p;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QImage img(64, 32, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(m_dir.filePath(u"photo.png"_s)));
        QVERIFY(img.save(m_dir.filePath(u"photo.jpg"_s)));
        write(u"notes.txt"_s, "hello\nworld\n");
        write(u"main.cpp"_s, "int main() { return 0; }\n");
        write(u"README.md"_s, "# Title\n\nSome *text*.\n");
        write(u"data.json"_s, "{\"a\": 1}\n");
        write(u"script.sh"_s, "#!/bin/sh\necho hi\n");
        write(u"doc.pdf"_s, "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n1 0 obj\n<<>>\nendobj\ntrailer\n<<>>\n%%EOF\n");
        write(u"clip.mp4"_s, QByteArray("\x00\x00\x00\x18" "ftypmp42", 12) + QByteArray(64, '\0'));
        write(u"song.mp3"_s, QByteArray("ID3\x04\x00\x00\x00\x00\x00\x00", 10) + QByteArray(64, '\0'));
        write(u"blob.bin"_s, QByteArray("\x01\x02\x00\x03\xff\xfe", 6) + QByteArray(2000, '\0'));
        write(u"LICENSE"_s, "Permission is hereby granted, free of charge...\n");
        write(u"empty"_s, "");
        QDir(m_dir.path()).mkpath(u"folder/sub"_s);
        write(u"folder/a.txt"_s, "a");
        write(u"folder/b.txt"_s, "b");
    }

    void classify_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<int>("kind");
        QTest::newRow("png") << u"photo.png"_s << int(Kind::Image);
        QTest::newRow("jpg") << u"photo.jpg"_s << int(Kind::Image);
        QTest::newRow("txt") << u"notes.txt"_s << int(Kind::Text);
        QTest::newRow("cpp") << u"main.cpp"_s << int(Kind::Text);
        QTest::newRow("json") << u"data.json"_s << int(Kind::Text);
        QTest::newRow("shell") << u"script.sh"_s << int(Kind::Text);
        QTest::newRow("markdown") << u"README.md"_s << int(Kind::Markdown);
        QTest::newRow("pdf") << u"doc.pdf"_s << int(Kind::Pdf);
        QTest::newRow("video") << u"clip.mp4"_s << int(Kind::Video);
        QTest::newRow("audio") << u"song.mp3"_s << int(Kind::Audio);
        QTest::newRow("binary") << u"blob.bin"_s << int(Kind::Generic);
        QTest::newRow("extensionless text") << u"LICENSE"_s << int(Kind::Text);
        QTest::newRow("empty file") << u"empty"_s << int(Kind::Text);
        QTest::newRow("folder") << u"folder"_s << int(Kind::Folder);
        QTest::newRow("missing") << u"nope.png"_s << int(Kind::Generic);
    }
    void classify()
    {
        QFETCH(QString, name);
        QFETCH(int, kind);
        const auto info = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(name)));
        QCOMPARE(int(info.kind), kind);
        QCOMPARE(info.fileName, name);
        QVERIFY(!info.iconName.isEmpty() || !info.exists);
    }

    void metadata()
    {
        const auto png = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(u"photo.png"_s)));
        QCOMPARE(png.mimeType, u"image/png"_s);
        QVERIFY(png.kindText.startsWith(u"PNG"_s));
        QVERIFY(png.size > 0);
        QVERIFY(QuickLookInfo::detailText(png).contains(u" \u2013 "_s));
        const auto folder = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(u"folder"_s)));
        QCOMPARE(folder.itemCount, 3);
        QCOMPARE(QuickLookInfo::detailText(folder), u"Folder \u2013 3 items"_s);
        QCOMPARE(folder.size, -1);
        const auto txt = QuickLookInfo::inspect(QUrl::fromLocalFile(m_dir.filePath(u"notes.txt"_s)));
        QCOMPARE(QuickLookInfo::sizeText(txt.size), u"12 bytes"_s);
    }

    void toUrl()
    {
        QCOMPARE(QuickLookInfo::toUrl(u"/tmp/a b.png"_s), QUrl::fromLocalFile(u"/tmp/a b.png"_s));
        QCOMPARE(QuickLookInfo::toUrl(u"file:///tmp/x.txt"_s), QUrl(u"file:///tmp/x.txt"_s));
        QVERIFY(QuickLookInfo::toUrl(u"rel/x.txt"_s).isLocalFile());
        QVERIFY(QDir::isAbsolutePath(QuickLookInfo::toUrl(u"rel/x.txt"_s).toLocalFile()));
    }

    void sizeText_data()
    {
        QTest::addColumn<qint64>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("zero") << qint64(0) << u"Zero bytes"_s;
        QTest::newRow("one") << qint64(1) << u"1 byte"_s;
        QTest::newRow("bytes") << qint64(999) << u"999 bytes"_s;
        QTest::newRow("1 KB") << qint64(1000) << u"1 KB"_s;
        QTest::newRow("12 KB") << qint64(12345) << u"12 KB"_s;
        QTest::newRow("999 KB") << qint64(999499) << u"999 KB"_s;
        QTest::newRow("1 MB") << qint64(1000000) << u"1 MB"_s;
        QTest::newRow("1.2 MB") << qint64(1234567) << u"1.2 MB"_s;
        QTest::newRow("45.7 MB") << qint64(45678901) << u"45.7 MB"_s;
        QTest::newRow("3.46 GB") << qint64(3456789012LL) << u"3.46 GB"_s;
        QTest::newRow("2 TB") << qint64(2000000000000LL) << u"2 TB"_s;
        QTest::newRow("unknown") << qint64(-1) << QString();
    }
    void sizeText()
    {
        QFETCH(qint64, bytes);
        QFETCH(QString, text);
        QCOMPARE(QuickLookInfo::sizeText(bytes), text);
    }

    void modifiedText()
    {
        const QDateTime now(QDate(2026, 12, 3), QTime(15, 0));
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(QDate(2026, 12, 3), QTime(8, 5)), now), u"Today at 8:05 AM"_s);
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(QDate(2026, 12, 2), QTime(20, 23)), now), u"Yesterday at 8:23 PM"_s);
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(QDate(2026, 9, 9), QTime(20, 23)), now), u"September 9, 2026 at 8:23 PM"_s);
        QCOMPARE(QuickLookInfo::modifiedText(QDateTime(), now), QString());
    }

    void showHideToggle()
    {
        QuickLook ql;
        QSignalSpy vis(&ql, &QuickLook::visibleChanged);
        QSignalSpy cur(&ql, &QuickLook::currentChanged);
        const QStringList files = {m_dir.filePath(u"photo.png"_s), QUrl::fromLocalFile(m_dir.filePath(u"notes.txt"_s)).toString(),
                                   m_dir.filePath(u"README.md"_s)};
        ql.show(files, 1);
        QVERIFY(ql.isVisible());
        QCOMPARE(vis.count(), 1);
        QCOMPARE(ql.count(), 3);
        QCOMPARE(ql.index(), 1);
        QCOMPARE(ql.fileName(), u"notes.txt"_s);
        QCOMPARE(ql.kind(), u"text"_s);
        QCOMPARE(ql.text(), u"hello\nworld\n"_s);
        QCOMPARE(cur.count(), 1);
        ql.show(files, 1);   // same item again: no reload, no extra visibility change
        QCOMPARE(cur.count(), 1);
        QCOMPARE(vis.count(), 1);
        ql.hide();
        QVERIFY(!ql.isVisible());
        ql.toggle(files, 0);
        QVERIFY(ql.isVisible());
        QCOMPARE(ql.kind(), u"image"_s);
        ql.toggle(files, 0);
        QVERIFY(!ql.isVisible());
        QCOMPARE(vis.count(), 4);
        ql.show({}, 0);      // nothing to show = hide
        QVERIFY(!ql.isVisible());
    }

    void navigation()
    {
        QuickLook ql;
        ql.show({m_dir.filePath(u"photo.png"_s), m_dir.filePath(u"main.cpp"_s), m_dir.filePath(u"folder"_s)}, 7);
        QCOMPARE(ql.index(), 2);   // clamped
        QCOMPARE(ql.kind(), u"folder"_s);
        ql.next();                 // stops at the end, like Finder's selection
        QCOMPARE(ql.index(), 2);
        ql.previous();
        QCOMPARE(ql.fileName(), u"main.cpp"_s);
        ql.previous();
        ql.previous();
        QCOMPARE(ql.index(), 0);
        QCOMPARE(ql.kind(), u"image"_s);
        ql.setIndex(-5);
        QCOMPARE(ql.index(), 0);
        ql.show({m_dir.filePath(u"main.cpp"_s)}, -3);
        QCOMPARE(ql.count(), 1);
        QCOMPARE(ql.index(), 0);
        QCOMPARE(ql.kind(), u"text"_s);
    }

    void textLimit()
    {
        const QString big = write(u"big.log"_s, QByteArray(5000, 'x') + "\xc3\xa9" + QByteArray(100, 'y'));
        QuickLook ql;
        ql.setTextLimit(5001);   // cuts inside the 2-byte é: the half sequence is dropped
        ql.show({big}, 0);
        QVERIFY(ql.truncated());
        QCOMPARE(ql.text().size(), 5000);
        ql.setTextLimit(1 << 20);
        ql.show({m_dir.filePath(u"notes.txt"_s), big}, 1);
        QVERIFY(!ql.truncated());
        QVERIFY(ql.text().endsWith(u"y"_s));
        QVERIFY(ql.text().contains(u"\u00e9"_s));
    }

    void dbusAdaptor()
    {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            QSKIP("no session bus");
        const QString name = u"org.shelf.QuickLook1.Test%1"_s.arg(QCoreApplication::applicationPid());
        QVERIFY(bus.registerService(name));
        QuickLook ql;
        new QuickLookAdaptor(&ql);
        QVERIFY(bus.registerObject(u"/QuickLook"_s, &ql));
        QDBusInterface iface(name, u"/QuickLook"_s, u"org.shelf.QuickLook1"_s, bus);
        QVERIFY(iface.isValid());
        QSignalSpy vis(&ql, &QuickLook::visibleChanged);
        const QStringList files = {m_dir.filePath(u"photo.png"_s), m_dir.filePath(u"notes.txt"_s)};
        // call asynchronously and spin the loop: the service is in this process
        iface.asyncCall(u"Show"_s, files, 1);
        QTRY_VERIFY(ql.isVisible());
        QCOMPARE(ql.fileName(), u"notes.txt"_s);
        QTRY_COMPARE(iface.property("Visible").toBool(), true);
        QCOMPARE(iface.property("CurrentIndex").toInt(), 1);
        QVERIFY(iface.property("CurrentUri").toString().endsWith(u"notes.txt"_s));
        iface.asyncCall(u"Toggle"_s, files, 0);
        QTRY_VERIFY(!ql.isVisible());
        iface.asyncCall(u"Toggle"_s, files, 0);
        QTRY_VERIFY(ql.isVisible());
        QCOMPARE(ql.kind(), u"image"_s);
        iface.asyncCall(u"Hide"_s);
        QTRY_VERIFY(!ql.isVisible());
        bus.unregisterObject(u"/QuickLook"_s);
        bus.unregisterService(name);
    }
};

QTEST_MAIN(TestQuickLook)
#include "tst_quicklook.moc"
