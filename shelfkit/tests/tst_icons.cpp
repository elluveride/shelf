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
#include <zlib.h>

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

    void choose(const QByteArray &lines)   // shell.conf, replaced like FileSaver does it
    {
        QFile f(m_data.path() + u"/config/shelf/new"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Appearance]\n" + lines);
        f.close();
        const QString conf = m_data.path() + u"/config/shelf/shell.conf"_s;
        QFile::remove(conf);
        QVERIFY(f.rename(conf));
    }
    QString write(const QString &name, const QByteArray &data)
    {
        const QString path = m_data.path() + u'/' + name;
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(data);
        return path;
    }
    QString save(const QString &name, const QImage &img)
    {
        const QString path = m_data.path() + u'/' + name;
        QDir().mkpath(QFileInfo(path).path());
        return img.save(path) ? path : QString();
    }
    static QImage plain(const QColor &c, int px = 128)
    {
        QImage i(px, px, QImage::Format_ARGB32);
        i.fill(c);
        return i;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_data.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (m_data.path() + u"/config"_s).toUtf8());
        QVERIFY(QDir().mkpath(m_data.path() + u"/config/shelf"_s));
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

    void ownPictures()
    {
        const QString app = u"com.example.Own App"_s, away = u"/opt/some where/%41.png"_s, longest = QString(3000, u'y');
        const QString green = save(u"green.png"_s, plain(Qt::green));
        QSignalSpy changed(IconWatcher::instance(), &IconWatcher::changed);
        for (const QString &name : {app, away, longest, u"../../escape"_s, u".hidden"_s, u"finder"_s}) {
            const QImage before = Icons::render(name, 64);
            QCOMPARE(Icons::own(name), Icons::Own::No);
            changed.clear();
            QElapsedTimer t;
            t.start();
            QVERIFY(Icons::setOwn(name, green, false));
            QTRY_VERIFY_WITH_TIMEOUT(!changed.isEmpty(), 2000);
            QVERIFY2(t.elapsed() < 500, "at once, not after an installation's pause");
            QCOMPARE(Icons::own(name), Icons::Own::Fitted);
            QCOMPARE(Icons::look(name).source, Icons::Source::Own);
            for (const bool dark : {false, true}) {
                const QImage i = Icons::render(name, 64, dark);
                QVERIFY(i.pixelColor(32, 32).green() > 200 && i.pixelColor(32, 32).red() < 60);
                QCOMPARE(i.pixelColor(0, 0).alpha(), 0);          // the shape
            }
            Icons::setAsIs(name, true);
            QTRY_COMPARE_WITH_TIMEOUT(Icons::own(name), Icons::Own::AsIs, 2000);
            QCOMPARE(Icons::render(name, 64).pixelColor(0, 0), QColor(Qt::green));   // corner to corner
            Icons::forgetOwn(name);
            QTRY_COMPARE_WITH_TIMEOUT(Icons::own(name), Icons::Own::No, 2000);
            QCOMPARE(Icons::render(name, 64), before);
        }
        QCOMPARE(QDir(m_data.path() + u"/shelf/icons"_s).entryList(QDir::Files | QDir::Hidden), QStringList());
        QVERIFY(!QFile::exists(m_data.path() + u"/escape.fit.png"_s));
    }

    void anotherPictureForTheSameApp()   // the way the first one was fitted is forgotten
    {
        const QString app = u"com.example.twice"_s;
        QVERIFY(Icons::setOwn(app, save(u"a.png"_s, plain(Qt::red)), false));
        QTRY_VERIFY_WITH_TIMEOUT(Icons::render(app, 64).pixelColor(32, 32).red() > 200, 2000);
        QVERIFY(Icons::setOwn(app, save(u"b.png"_s, disc(Qt::blue)), false));
        QTRY_VERIFY_WITH_TIMEOUT(Icons::render(app, 64).pixelColor(32, 32).blue() > 200, 2000);
        QVERIFY(Icons::render(app, 64).pixelColor(32, 12).alpha() > 240);   // a body was made for the loose logo
        Icons::forgetOwn(app);
        QTRY_COMPARE_WITH_TIMEOUT(Icons::own(app), Icons::Own::No, 2000);
    }

    void readingPictures()
    {
        using P = Icons::Picture;
        const QString out = m_data.path() + u"/out.png"_s;
        const QByteArray head = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 64 32\">";
        const auto read = [&](const QString &file) { QFile::remove(out); return Icons::readPicture(file, out); };
        QCOMPARE(read(save(u"big.png"_s, plain(Qt::red, 3000))), P::Fine);
        QCOMPARE(QImage(out).size(), QSize(1024, 1024));
        QCOMPARE(read(write(u"wide.svg"_s, head + "<rect width=\"64\" height=\"32\" fill=\"red\"/></svg>")), P::Fine);
        QCOMPARE(QImage(out).size(), QSize(1024, 1024));
        QCOMPARE(QImage(out).pixelColor(512, 512), QColor(Qt::red));
        QCOMPARE(QImage(out).pixelColor(512, 10).alpha(), 0);
        QImage secret = plain(Qt::red);
        secret.setText(u"Author"_s, u"somebody"_s);
        QCOMPARE(read(save(u"text.png"_s, secret)), P::Fine);
        QVERIFY(QImage(out).textKeys().isEmpty());
        QCOMPARE(read(write(u"link.svg"_s, head + "<image width=\"64\" height=\"32\" xlink:href=\"file:///etc/hostname\"/></svg>")), P::Unsafe);
        QCOMPARE(read(write(u"web.svg"_s, head + "<image width=\"64\" height=\"32\" href=\"https://example.com/a.png\"/></svg>")), P::Unsafe);
        QByteArray inner = head + "<rect width=\"64\" height=\"32\" fill=\"red\"/></svg>";
        QByteArray red;
        QBuffer buffer(&red);
        QVERIFY(buffer.open(QIODevice::WriteOnly) && plain(Qt::red).save(&buffer, "PNG"));
        QCOMPARE(read(write(u"holds.svg"_s, head + "<image width=\"64\" height=\"32\" xlink:href=\"data:image/png;base64," + red.toBase64() + "\"/></svg>")), P::Fine);
        const P nested = read(write(u"nested.svg"_s, head + "<image width=\"64\" height=\"32\" xlink:href=\"data:image/svg+xml;base64," + inner.toBase64() + "\"/></svg>"));
        QCOMPARE(nested, P::Unsafe);                                     // an SVG in an SVG isn't counted, so it isn't drawn
        QCOMPARE(read(write(u"named.png"_s, "GIF89a...")), P::Other);
        QCOMPARE(read(write(u"photo.png"_s, "\xff\xd8\xff\xe0 jpeg")), P::Other);
        QCOMPARE(read(save(u"empty.png"_s, plain(Qt::transparent))), P::Empty);
        QCOMPARE(read(u"/dev/zero"_s), P::Missing);
        QCOMPARE(read(m_data.path()), P::Missing);
        QCOMPARE(read(QString()), P::Missing);
        // 50000 x 50000 in a few bytes
        QByteArray bomb = QByteArray::fromHex("89504e470d0a1a0a0000000d49484452") + QByteArray::fromHex("0000c3500000c3500802000000");
        const auto crc = quint32(::crc32(0, reinterpret_cast<const Bytef *>(bomb.constData()) + 12, 17));
        for (int s = 24; s >= 0; s -= 8)
            bomb += char(crc >> s & 0xff);
        const P huge = read(write(u"bomb.png"_s, bomb));
        QVERIFY(huge == P::TooBig || huge == P::Damaged);
        QFile whole(save(u"whole.png"_s, plain(Qt::red, 400)));
        QVERIFY(whole.open(QIODevice::ReadOnly));
        QVERIFY(read(write(u"half.png"_s, whole.readAll().left(60))) != P::Fine);
    }

    void iconSet()
    {
        const auto put = [&](const QString &theme, const QByteArray &more, const QStringList &icons, const QColor &c) {
            write(u"icons/%1/index.theme"_s.arg(theme), "[Icon Theme]\nName=" + theme.toUtf8() + " Icons\n" + more + "\n[64/apps]\nSize=64\nName=wrong\n");
            for (const QString &i : icons)
                QVERIFY(!save(u"icons/%1/64/%2.png"_s.arg(theme, i), plain(c, 64)).isEmpty());
        };
        put(u"Reds"_s, "Inherits=Blues,hicolor\nDirectories=64/apps", {u"apps/system-file-manager"_s, u"apps/com.example.any"_s, u"places/folder"_s, u"mimetypes/application-pdf"_s, u"apps/x-symbolic"_s}, Qt::red);
        put(u"Blues"_s, "Directories=64/apps", {u"apps/com.example.parent"_s, u"apps/com.example.any"_s}, Qt::blue);
        put(u"Pointers"_s, "Comment=only cursors", {}, Qt::red);
        put(u"Secret"_s, "Hidden=true\nDirectories=64/apps", {}, Qt::red);
        QStringList ids;
        for (const Icons::Set &s : Icons::sets())
            ids << s.id;
        QVERIFY(ids.contains(u"Reds") && ids.contains(u"Blues") && !ids.contains(u"Pointers") && !ids.contains(u"Secret") && !ids.contains(u"hicolor"));
        QCOMPARE(Icons::namesOf(u"Reds"_s), (QStringList{u"com.example.any"_s, u"system-file-manager"_s}));
        QCOMPARE(Icons::fileOf(u".."_s, u"x"_s), QString());

        const QStringList names{u"finder"_s, u"com.example.any"_s, u"com.example.parent"_s, u"com.example.nobody"_s, u"folder"_s, u"terminal"_s};
        QList<QImage> before;
        for (const QString &n : names)
            before << Icons::render(n, 64);
        const QImage pdf = Icons::renderDoc(Icons::docKey(u"a.pdf"_s, {}, false), 64);
        QSignalSpy changed(IconWatcher::instance(), &IconWatcher::changed);
        choose("iconSet=Reds\n");
        QTRY_VERIFY_WITH_TIMEOUT(!changed.isEmpty(), 2000);
        const auto middle = [](const QString &n) { return Icons::render(n, 64).pixelColor(32, 32); };
        QCOMPARE(middle(u"finder"_s), QColor(Qt::red));                  // by the name other themes give it
        QCOMPARE(middle(u"com.example.any"_s), QColor(Qt::red));
        QCOMPARE(middle(u"com.example.parent"_s), QColor(Qt::blue));     // from the theme it builds on
        QCOMPARE(middle(u"folder"_s), QColor(Qt::red));
        QCOMPARE(middle(u"folder-downloads"_s), QColor(Qt::red));
        QCOMPARE(Icons::render(u"finder"_s, 64).pixelColor(0, 0).alpha(), 0);
        QCOMPARE(Icons::look(u"finder"_s).source, Icons::Source::Set);
        QCOMPARE(Icons::render(names.at(3), 64), before.at(3));          // what it lacks is Shelf's
        QCOMPARE(Icons::render(names.at(5), 64), before.at(5));
        QCOMPARE(Icons::renderDoc(Icons::docKey(u"a.pdf"_s, {}, false), 64).pixelColor(32, 32), QColor(Qt::red));
        // a picture of the user's own wins over the set
        QVERIFY(Icons::setOwn(u"finder"_s, save(u"g.png"_s, plain(Qt::green)), false));
        QTRY_COMPARE_WITH_TIMEOUT(middle(u"finder"_s), QColor(Qt::green), 2000);
        Icons::forgetOwn(u"finder"_s);
        QTRY_COMPARE_WITH_TIMEOUT(middle(u"finder"_s), QColor(Qt::red), 2000);
        for (const char *odd : {"iconSet=Gone\n", "iconSet=../../etc\n", "iconSet=.\n", ""}) {
            choose(odd);
            QTRY_COMPARE_WITH_TIMEOUT(Icons::render(names.at(0), 64), before.at(0), 2000);
        }
        for (int i = 0; i < names.size(); ++i)
            QCOMPARE(Icons::render(names.at(i), 64), before.at(i));
        QCOMPARE(Icons::renderDoc(Icons::docKey(u"a.pdf"_s, {}, false), 64), pdf);
    }

    void clearAndTinted()
    {
        QImage art = plain(QColor(20, 120, 240), 256);                   // white bar on blue
        QPainter(&art).fillRect(60, 100, 136, 56, Qt::white);
        const QString app = u"com.example.styled"_s;
        QVERIFY(Icons::setOwn(app, save(u"styled.png"_s, art), false));
        QTRY_COMPARE_WITH_TIMEOUT(Icons::own(app), Icons::Own::Fitted, 2000);
        const QImage before = Icons::render(app, 256), folder = Icons::render(u"folder"_s, 64);
        const auto at = [&](Icons::Style s, bool dark, bool glass, int y) { return Icons::render(app, 256, dark, false, s, glass).pixelColor(128, y); };
        constexpr int Tile = 70, Ink = 128;
        for (const bool glass : {false, true}) {
            const QColor tile = at(Icons::Style::Clear, false, glass, Tile), ink = at(Icons::Style::Clear, false, glass, Ink);
            QVERIFY(std::abs(tile.red() - tile.blue()) < 4 && std::abs(ink.red() - ink.blue()) < 4);   // no colour left
            QVERIFY(ink.red() > 225 && ink.alpha() > 240);
            QVERIFY(glass ? tile.alpha() < 120 : tile.alpha() == 255 && tile.red() < 150);
            QVERIFY(at(Icons::Style::Clear, true, glass, Tile).red() < 60);
            QVERIFY(at(Icons::Style::Clear, true, glass, Ink).red() > 200);
        }
        choose("iconStyle=tinted-auto\nfolderColor=red\n");
        QTRY_COMPARE_WITH_TIMEOUT(Icons::style(), Icons::Style::Tinted, 2000);
        const QColor tile = Icons::render(app, 256).pixelColor(128, Tile), ink = Icons::render(app, 256).pixelColor(128, Ink);
        QVERIFY(tile.red() > tile.blue() + 80 && ink.lightness() > tile.lightness() + 40);
        QVERIFY(Icons::render(app, 256, true).pixelColor(128, Tile).lightness() < 70);
        choose("iconStyle=clear-light\n");
        QTRY_COMPARE_WITH_TIMEOUT(Icons::style(), Icons::Style::Clear, 2000);
        QCOMPARE(Icons::render(u"folder"_s, 64), folder);                // places keep theirs
        Icons::setAsIs(app, true);
        QTRY_COMPARE_WITH_TIMEOUT(Icons::own(app), Icons::Own::AsIs, 2000);
        QCOMPARE(Icons::render(app, 256).pixelColor(128, Tile), QColor(20, 120, 240));   // finished art stays
        Icons::setAsIs(app, false);
        choose("");
        QTRY_COMPARE_WITH_TIMEOUT(Icons::style(), Icons::Style::Default, 2000);
        QTRY_COMPARE_WITH_TIMEOUT(Icons::own(app), Icons::Own::Fitted, 2000);
        QCOMPARE(Icons::render(app, 256), before);
        Icons::forgetOwn(app);
    }

    void shelfArtWinsOverAForeignIcon()   // found by desktop id, icon name and window class
    {
        QCOMPARE(Icons::forApp(u"org.shelf.finder"_s, u"system-file-manager"_s), u"finder"_s);
        QCOMPARE(Icons::forApp(u"org.shelf.setupassistant"_s, u"shelf-system-settings"_s), u"setup-assistant"_s);
        QCOMPARE(Icons::forApp(u"x"_s, u"org.shelf.settings"_s), u"system-settings"_s);
        QCOMPARE(Icons::forApp(u"x"_s, QString(), u"org.shelf.terminal"_s), u"terminal"_s);
    }

    void withoutThePack()   // Shelf's own drawings (own.json), and another maker's app keeps its icon
    {
        if (Icons::look(u"finder"_s).source == Icons::Source::Pack)
            QSKIP("built with apple-assets, or installed here with them: the pack comes first");
        for (const QString &n : {u"finder"_s, u"system-settings"_s, u"music"_s, u"weather"_s})
            QCOMPARE(Icons::look(n).source, Icons::Source::Tile);
        const QImage folder = Icons::render(u"folder"_s, 128, false, true), documents = Icons::render(u"folder-documents"_s, 128, false, true);
        QCOMPARE(folder.pixelColor(3, 3).alpha(), 0);                    // no tile behind it
        QVERIFY(folder.pixelColor(64, 80).blue() > folder.pixelColor(64, 80).red() + 60);
        QVERIFY(documents != folder);
        install(u"com.google.Chrome"_s, disc(Qt::red));                  // icon-map.json calls it google-chrome, which only the pack has
        Icons::rescan();
        QCOMPARE(Icons::look(u"com.google.Chrome"_s).source, Icons::Source::Theme);
        QVERIFY(Icons::render(u"com.google.Chrome"_s, 128) != Icons::render(u"google-chrome"_s, 128));
    }
};

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
