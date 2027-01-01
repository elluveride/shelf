// Animated pictures: an APNG's pictures against ffmpeg's reading of the same files, playing in the window, the setting, edits.
#include "animation.h"
#include "pagecanvas.h"
#include "previewwindow.h"

#include <QAction>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace Qt::StringLiterals;

// made with Pillow: 24 x 16, three pictures of 50, 70 and 90 ms, two rounds; every way to dispose and blend.
// The pixels at x = 3, 9, 15, 20 and y = 5 of each picture, as ffmpeg reads them
static const struct { const char *png; QRgb pixels[3][4]; } kFiles[] = {
    {"iVBORw0KGgoAAAANSUhEUgAAABgAAAAQCAYAAAAMJL+VAAAACGFjVEwAAAADAAAAAiDj2+wAAAAaZmNUTAAAAAAAAAAYAAAAEAAAAAAAAAAAAAEAFAABC1hsTAAAAClJREFUeJxjYBjqgPE/A8N/vAoYGBgpsYCJEs2jFoxaMGrBILFgFBAEAOMeAhbtR+MKAAAAGmZjVEwAAAABAAAADgAAAAsAAAAAAAAAAgAHAGQAAcgNA+kAAAAhZmRBVAAAAAJ4nGNkwAX+M/zHKcfAwMCET3JU46hGnAAAyPACFAuMEAgAAAAaZmNUTAAAAAMAAAAOAAAACwAAAAYAAAACAAkAZAABch6kIgAAAB9mZEFUAAAABHicY2TACf7/xy3HwMCET3JU46hGnAAAx/ECFAPllTEAAAAASUVORK5CYII=",
     {{0xffff0000u, 0x00000000u, 0x00000000u, 0x00000000u}, {0xffff0000u, 0xff00ff00u, 0x00000000u, 0x00000000u}, {0xffff0000u, 0xff00ff00u, 0xff0000ffu, 0x00000000u}}},
    {"iVBORw0KGgoAAAANSUhEUgAAABgAAAAQCAYAAAAMJL+VAAAACGFjVEwAAAADAAAAAiDj2+wAAAAaZmNUTAAAAAAAAAAYAAAAEAAAAAAAAAAAAAEAFAEAZURtmwAAAClJREFUeJxjYBjqgPE/A8N/vAoYGBgpsYCJEs2jFoxaMGrBILFgFBAEAOMeAhbtR+MKAAAAGmZjVEwAAAABAAAACAAAAAsAAAAGAAAAAgAHAGQBANN4w24AAAAbZmRBVAAAAAJ4nGNk+M/wnwEPYMInOaqABAUA3lICFA0uswkAAAAaZmNUTAAAAAMAAAAIAAAACwAAAAwAAAACAAkAZAEAY3H2YgAAABtmZEFUAAAABHicY2Rg+P+fAQ9gwic5qoAEBQDdUwIUet8HxgAAAABJRU5ErkJggg==",
     {{0xffff0000u, 0x00000000u, 0x00000000u, 0x00000000u}, {0x00000000u, 0xff00ff00u, 0x00000000u, 0x00000000u}, {0x00000000u, 0x00000000u, 0xff0000ffu, 0x00000000u}}},
    {"iVBORw0KGgoAAAANSUhEUgAAABgAAAAQCAYAAAAMJL+VAAAACGFjVEwAAAADAAAAAiDj2+wAAAAaZmNUTAAAAAAAAAAYAAAAEAAAAAAAAAAAAAEAFAIBOW4OzgAAAClJREFUeJxjYBjqgPE/A8N/vAoYGBgpsYCJEs2jFoxaMGrBILFgFBAEAOMeAhbtR+MKAAAAGmZjVEwAAAABAAAACAAAAAsAAAAGAAAAAgAHAGQCAY9SoDsAAAAbZmRBVAAAAAJ4nGNk+M/wnwEPYMInOaqABAUA3lICFA0uswkAAAAaZmNUTAAAAAMAAAAUAAAACwAAAAAAAAACAAkAZAIBxsosnQAAACFmZEFUAAAABHicY2QgGfz/j0+WiXQD8YNRA0cNHJYGAgCyjwIUnRaofwAAAABJRU5ErkJggg==",
     {{0xffff0000u, 0x00000000u, 0x00000000u, 0x00000000u}, {0x00000000u, 0xff00ff00u, 0x00000000u, 0x00000000u}, {0x00000000u, 0x00000000u, 0xff0000ffu, 0x00000000u}}},
    {"iVBORw0KGgoAAAANSUhEUgAAABgAAAAQCAYAAAAMJL+VAAAACGFjVEwAAAADAAAAAiDj2+wAAAAaZmNUTAAAAAAAAAAYAAAAEAAAAAAAAAAAAAEAFAEBEkNdDQAAAClJREFUeJxjYBjqgPE/A8N/vAoYGBgpsYCJEs2jFoxaMGrBILFgFBAEAOMeAhbtR+MKAAAAGmZjVEwAAAABAAAACAAAAAsAAAAGAAAAAgAHAGQBAaR/8/gAAAAbZmRBVAAAAAJ4nGNk+M/wnwEPYMInOaqABAUA3lICFA0uswkAAAAaZmNUTAAAAAMAAAAIAAAACwAAAAwAAAACAAkAZAEBFHbG9AAAABtmZEFUAAAABHicY2Rg+P+fAQ9gwic5qoAEBQDdUwIUet8HxgAAAABJRU5ErkJggg==",
     {{0xffff0000u, 0x00000000u, 0x00000000u, 0x00000000u}, {0x00000000u, 0xff00ff00u, 0x00000000u, 0x00000000u}, {0x00000000u, 0x00000000u, 0xff0000ffu, 0x00000000u}}},
};

class AnimationTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/animation-XXXXXX"_s};
    QString file(const QString &name, const QByteArray &bytes)
    {
        QFile f(m_dir.filePath(name));
        return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() ? f.fileName() : QString();
    }
    static QByteArray png(int i) { return QByteArray::fromBase64(kFiles[i].png); }
    static QString conf() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s; }
    static void set(const QString &key, bool on) { QSettings(conf(), QSettings::IniFormat).setValue(u"Accessibility/"_s + key, on); }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(conf());
    }
    void cleanup() { QFile::remove(conf()); }

    void picturesOfAnApng()
    {
        for (int i = 0; i < int(std::size(kFiles)); ++i) {
            Apng a;
            QVERIFY(a.open(file(u"a%1.png"_s.arg(i), png(i))));
            QCOMPARE(a.count(), 3);
            QCOMPARE(a.plays(), 2);
            for (int round = 0; round < 2; ++round) {
                for (int k = 0; k < 3; ++k) {
                    const QImage im = a.next().convertToFormat(QImage::Format_ARGB32);
                    QCOMPARE(im.size(), QSize(24, 16));
                    QCOMPARE(a.delay(), 50 + 20 * k);
                    for (int x = 0; x < 4; ++x) {
                        const QRgb is = im.pixel(QList{3, 9, 15, 20}.at(x), 5), want = kFiles[i].pixels[k][x];
                        QVERIFY2(qAlpha(is) == qAlpha(want) && (!qAlpha(want) || (qAbs(qRed(is) - qRed(want)) < 3 && qAbs(qGreen(is) - qGreen(want)) < 3 && qAbs(qBlue(is) - qBlue(want)) < 3)),
                                 qPrintable(u"file %1 picture %2 x %3: %4, not %5"_s.arg(i).arg(k).arg(x).arg(is, 8, 16).arg(want, 8, 16)));
                    }
                }
                QVERIFY(a.next().isNull());
                a.rewind();
            }
        }
    }

    void brokenFiles()
    {
        const QByteArray whole = png(0);
        for (qsizetype n = 0; n < whole.size(); ++n) {          // cut anywhere, and one byte wrong anywhere
            Apng a;
            if (a.open(file(u"cut.png"_s, whole.left(n))))
                while (!a.next().isNull()) {}
            QByteArray bad = whole;
            bad[n] = char(bad.at(n) ^ 0xff);
            if (a.open(file(u"bad.png"_s, bad)))
                while (!a.next().isNull()) {}
        }
        QCOMPARE(Apng::pictures(file(u"none.png"_s, "text")), 0);
        QImage still(4, 4, QImage::Format_RGB32);
        still.fill(Qt::red);
        QVERIFY(still.save(m_dir.filePath(u"still.png"_s)));
        QCOMPARE(Animation::pictures(m_dir.filePath(u"still.png"_s)), 1);
    }

    void playsAsOftenAsTheFileSays()
    {
        Animation a;
        int frames = 0;
        connect(&a, &Animation::frame, this, [&] { ++frames; });
        a.play(file(u"two.png"_s, png(0)));
        QTRY_VERIFY_WITH_TIMEOUT(!a.playing(), 5000);
        QCOMPARE(frames, 6);
    }

    void inTheWindow()
    {
        PreviewWindow w;
        auto *canvas = w.findChild<PageCanvas *>(u"canvas"_s);
        w.show();
        QVERIFY(w.loadDocument(file(u"w.png"_s, png(0))));
        QVERIFY(canvas->showsFrame());
        QVERIFY(!w.document().cantSave().isEmpty());            // it would keep one picture of three
        set(u"autoPlayImages"_s, false);                        // the setting, live
        QTRY_VERIFY(!canvas->showsFrame());
        set(u"autoPlayImages"_s, true);
        QTRY_VERIFY(canvas->showsFrame());
        set(u"reduceMotion"_s, true);
        QTRY_VERIFY(!canvas->showsFrame());
        set(u"reduceMotion"_s, false);
        QTRY_VERIFY(canvas->showsFrame());
        // turned: what shows is what would be exported; taken back: it plays again
        QVERIFY(QMetaObject::invokeMethod(&w, "rotate"));
        QVERIFY(w.document().edited() && !canvas->showsFrame());
        for (QAction *a : w.findChildren<QAction *>())
            if (a->text().remove(u'&') == u"Undo") { a->trigger(); break; }
        QVERIFY(!w.document().edited());
        QVERIFY(canvas->showsFrame());
        w.hide();
    }
};

QTEST_MAIN(AnimationTest)
#include "animation_test.moc"
