// The automatic part of docs/icons.md: an app Shelf has never heard of, installed while the process runs.
#include "icons.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QFile>
#include <QPainter>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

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

    void folderColor()
    {
        QImage blue(4, 4, QImage::Format_ARGB32);
        blue.fill(QColor(80, 176, 224));
        blue.setPixelColor(0, 0, Qt::transparent);
        blue.setPixelColor(1, 0, QColor(200, 230, 245));   // light edge
        const QImage red = Icons::tintFolder(blue, QColor(0xE0, 0x38, 0x3E));
        QCOMPARE(red.pixelColor(0, 0).alpha(), 0);
        QVERIFY(red.pixelColor(3, 3).red() > red.pixelColor(3, 3).blue() + 60);
        QVERIFY(red.pixelColor(1, 0).lightness() > red.pixelColor(3, 3).lightness());   // light and shade stay
        const QColor grey = Icons::tintFolder(blue, QColor(0x98, 0x98, 0x98)).pixelColor(3, 3);
        QVERIFY(std::abs(grey.red() - grey.blue()) < 12);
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

    // whatever an app names as its icon: always a picture of the right size, soon, and no other icon waits for it
    void hostileIcons()
    {
        const auto file = [&](const char *name, const QByteArray &data) {
            const QString path = m_data.path() + u'/' + QString::fromLatin1(name);
            QFile f(path);
            if (f.open(QIODevice::WriteOnly)) f.write(data);
            return path;
        };
        const QByteArray head = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 64 64\">";
        QByteArray bomb = head + "<defs><rect id=\"a0\" width=\"9\" height=\"9\"/>";
        for (int i = 1; i < 26; ++i)
            bomb += "<g id=\"a" + QByteArray::number(i) + "\">" + QByteArray("<use xlink:href=\"#a" + QByteArray::number(i - 1) + "\"/>").repeated(2) + "</g>";
        bomb += "</defs><use xlink:href=\"#a25\"/></svg>";
        const QString pipe = m_data.path() + u"/pipe.png"_s, linked = m_data.path() + u"/linked.svg"_s, broken = m_data.path() + u"/broken.png"_s;
        QCOMPARE(::mkfifo(QFile::encodeName(pipe).constData(), 0600), 0);
        QVERIFY(QFile::link(pipe, linked) && QFile::link(u"/nowhere"_s, broken));
        QImage line(1, 20000, QImage::Format_ARGB32);
        line.fill(Qt::red);
        const QString thin = m_data.path() + u"/thin.png"_s;
        QVERIFY(line.save(thin));
        QFile sparse(m_data.path() + u"/sparse.svg"_s);
        QVERIFY(sparse.open(QIODevice::WriteOnly) && sparse.resize(qint64(1) << 40));
        QByteArray png;
        QBuffer b(&png);
        QVERIFY(b.open(QIODevice::WriteOnly) && disc(Qt::blue).save(&b, "PNG"));
        const QStringList icons{file("bomb.svg", bomb), pipe, linked, broken, thin, sparse.fileName(), u"/dev/zero"_s, u"/dev/stdin"_s, m_data.path(), u"/"_s,
                                file("cut.png", png.left(png.size() / 2)), file("text.png", "hello"), file("empty.svg", ""), file("junk.svgz", "\x1f\x8b nothing"),
                                file("nan.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 nan inf\"><rect width=\"1e308\" height=\"1e308\"/></svg>"),
                                file("flat.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 1e30 1e-30\"><circle r=\"1e30\"/></svg>"),
                                file("deep.svg", head + QByteArray("<g>").repeated(100000)),
                                file("circle.svg", head + "<g id=\"a\"><use xlink:href=\"#b\"/></g><g id=\"b\"><use xlink:href=\"#a\"/></g></svg>"),
                                file("patterns.svg", head + "<pattern id=\"a\" width=\"9\" height=\"9\"><rect width=\"9\" height=\"9\" fill=\"url(#b)\"/></pattern><pattern id=\"b\" width=\"9\" height=\"9\">"
                                                                 "<rect width=\"9\" height=\"9\" fill=\"url(#a)\"/></pattern><rect width=\"64\" height=\"64\" fill=\"url(#a)\"/></svg>"),
                                file("other.svg", head + "<image width=\"64\" height=\"64\" xlink:href=\"" + pipe.toUtf8() + "\"/></svg>"),
                                u"../../../../etc/passwd"_s, u"a/b"_s, QString(5000, u'x'), QString(), u"%1%2%n"_s, u"\n\t"_s};
        QElapsedTimer t;
        for (const QString &icon : icons)
            for (const int px : {16, 256}) {
                t.start();
                QCOMPARE(Icons::render(icon, px).size(), QSize(px, px));
                (void)Icons::look(icon);
                QVERIFY2(t.elapsed() < 2000, qPrintable(icon.left(200)));
            }
    }
    void ordinarySvg()   // one that reuses its parts, plain and packed
    {
        const QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 64 64\"><defs><linearGradient id=\"g\"><stop stop-color=\"#f00\"/></linearGradient>"
                               "<rect id=\"r\" width=\"64\" height=\"30\" fill=\"url(#g)\"/></defs><use xlink:href=\"#r\"/><use xlink:href=\"#r\" y=\"34\"/>"
                               "<linearGradient id=\"same\"><stop stop-color=\"#f00\"/></linearGradient><path id=\"same\" fill=\"url(#same)\" d=\"M0 0h9v9z\"/></svg>";
        QFile f(m_data.path() + u"/fine.svg"_s);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(svg) == svg.size());
        f.close();
        QCOMPARE(Icons::look(f.fileName()).source, Icons::Source::Theme);
        QVERIFY(Icons::render(f.fileName(), 128).pixelColor(64, 40).red() > 200);
        QVERIFY(QProcess::execute(u"gzip"_s, {u"-kS"_s, u"z"_s, f.fileName()}) == 0);
        QCOMPARE(Icons::render(f.fileName() + u'z', 128), Icons::render(f.fileName(), 128));
    }

    void shelfArtWinsOverAForeignIcon()   // found by desktop id, icon name and window class
    {
        if (!QFile::exists(QStringLiteral(SHELF_ASSETS_SOURCE)))
            QSKIP("built without apple-assets: there is no icon set of Shelf's");
        QCOMPARE(Icons::forApp(u"org.shelf.finder"_s, u"system-file-manager"_s), u"finder"_s);
        QCOMPARE(Icons::forApp(u"org.shelf.setupassistant"_s, u"shelf-system-settings"_s), u"setup-assistant"_s);
        QCOMPARE(Icons::forApp(u"x"_s, u"org.shelf.settings"_s), u"system-settings"_s);
        QCOMPARE(Icons::forApp(u"x"_s, QString(), u"org.shelf.terminal"_s), u"terminal"_s);
    }
};

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
