#include "filepreview.h"

#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

class TestFilePreview : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QString write(const QString &name, const QByteArray &data)
    {
        QFile f(m_dir.filePath(name));
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size())
            qFatal("cannot write the test file");
        return f.fileName();
    }
    static QVariantMap read(const QString &path) { return FilePreview::read(QUrl::fromLocalFile(path)); }

private Q_SLOTS:
    void kinds()
    {
        QImage img(300, 200, QImage::Format_RGB32);
        img.fill(Qt::red);
        const QString png = m_dir.filePath(u"a #1 50%.png"_s);
        QVERIFY(img.save(png));
        QVariantMap m = read(png);
        QCOMPARE(m[u"kind"_s], u"image"_s);
        QCOMPARE(m[u"dimensions"_s], u"300 \u00d7 200"_s);
        QCOMPARE(read(write(u"n.txt"_s, "Hello\nworld"))[u"text"_s], u"Hello\nworld"_s);
        QCOMPARE(read(write(u"empty.txt"_s, ""))[u"kind"_s], u"icon"_s);
        QCOMPARE(read(write(u"b.bin"_s, QByteArray("\0\1\2", 3)))[u"kind"_s], u"icon"_s);
        QCOMPARE(read(write(u"p.pdf"_s, "%PDF-1.4"))[u"kind"_s], u"picture"_s);
        QCOMPARE(read(m_dir.filePath(u"gone.txt"_s))[u"kind"_s], u"missing"_s);
        // a long text is cut, and never in the middle of a letter
        const QString text = read(write(u"long.txt"_s, "x" + QByteArray("\xc3\xa9").repeated(20000)))[u"text"_s].toString();
        QVERIFY(text.size() > 1000 && text.size() < 20000 && !text.contains(QChar::ReplacementCharacter));
    }
    void folder()
    {
        QDir(m_dir.path()).mkpath(u"many"_s);
        for (int i = 0; i < 30; ++i)
            write(u"many/f%1.txt"_s.arg(i, 2, 10, u'0'), "x");
        const QVariantMap m = read(m_dir.filePath(u"many"_s));
        QCOMPARE(m[u"kind"_s], u"folder"_s);
        QCOMPARE(m[u"size"_s], u"30 items"_s);
        QCOMPARE(m[u"entries"_s].toList().size() + m[u"more"_s].toInt(), 30);
        QCOMPARE(m[u"entries"_s].toList().first().toMap()[u"name"_s], u"f00.txt"_s);
    }
    void aPipeIsNotRead()   // would wait for a writer forever
    {
        const QString p = m_dir.filePath(u"pipe.txt"_s);
        QCOMPARE(mkfifo(qPrintable(p), 0600), 0);
        QElapsedTimer t;
        t.start();
        QCOMPARE(read(p)[u"kind"_s], u"icon"_s);
        QVERIFY(t.elapsed() < 1000);
    }
    // 2 KB that mean a billion shapes. Handed to an Image it would stop every picture of the shell, whatever its name is.
    void anEndlessDrawingIsNotAPicture()
    {
        QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' width='9' height='9'><defs><path id='a0' d='M0 0h9v9z'/>";
        for (int i = 1; i < 31; ++i) {
            const QByteArray use = "<use xlink:href='#a" + QByteArray::number(i - 1) + "'/>";
            svg += "<g id='a" + QByteArray::number(i) + "'>" + use + use + "</g>";
        }
        svg += "</defs><use xlink:href='#a30'/></svg>";
        QElapsedTimer t;
        t.start();
        for (const QString &n : {u"bomb.svg"_s, u"bomb.png"_s})
            QVERIFY2(read(write(n, svg))[u"kind"_s] != u"image"_s, qPrintable(n));
        QVERIFY(t.elapsed() < 2000);
        QCOMPARE(read(write(u"ok.svg"_s, "<svg xmlns='http://www.w3.org/2000/svg' width='9' height='9'><path d='M0 0h9v9z'/></svg>"))[u"kind"_s], u"image"_s);
    }
    // arrowing quickly through rows: setting the file costs nothing, and only the last one arrives
    void onlyTheLastArrives()
    {
        QStringList files;
        for (int i = 0; i < 20; ++i)
            files << write(u"q%1.txt"_s.arg(i), QByteArray::number(i));
        FilePreview p;
        QSignalSpy spy(&p, &FilePreview::infoChanged);
        QElapsedTimer t;
        t.start();
        for (const QString &f : std::as_const(files))
            p.setUrl(QUrl::fromLocalFile(f));
        QVERIFY2(t.elapsed() < 10, qPrintable(QString::number(t.elapsed())));
        QVERIFY(spy.wait(3000));
        QTest::qWait(200);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(p.info()[u"text"_s], u"19"_s);
    }
};

QTEST_MAIN(TestFilePreview)
#include "tst_filepreview.moc"
