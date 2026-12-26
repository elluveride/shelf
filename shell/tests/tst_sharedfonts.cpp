// sharedfonts.cpp: a face opened through Shelf's FT_New_Face draws exactly what FreeType's own opens, for less memory.
#include "sharedfonts.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>
#include <QtEndian>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H

#include <dlfcn.h>
#include <atomic>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace Qt::StringLiterals;

// sharedfonts.cpp writes a finished table to its memory file with this and then maps the file over it. A pause in between, and
// every thread that still writes to that table loses what it wrote.
static std::atomic<bool> s_slow = false;
static std::atomic<int> s_unfinished = 0;   // tables that changed during the pause
extern "C" ssize_t pwrite(int fd, const void *data, size_t n, off_t at) noexcept(false)
{
    static const auto original = reinterpret_cast<ssize_t (*)(int, const void *, size_t, off_t)>(dlsym(RTLD_NEXT, "pwrite"));
    const ssize_t r = original(fd, data, n, at);
    if (s_slow) {
        const QByteArray was(static_cast<const char *>(data), qsizetype(n));
        usleep(3000);
        s_unfinished += std::memcmp(was.constData(), data, n) != 0;
    }
    return r;
}

class TestSharedFonts : public QObject
{
    Q_OBJECT
    QStringList m_fonts;

    static FT_Error original(FT_Library l, const char *p, FT_Long i, FT_Face *f)
    {
        static const auto fn = reinterpret_cast<FT_Error (*)(FT_Library, const char *, FT_Long, FT_Face *)>(dlsym(RTLD_NEXT, "FT_New_Face"));
        return fn(l, p, i, f);
    }
    // a CFF table made of the four INDEXes, one string of `names` bytes, `subrs` bytes of subroutines and a tail
    static QByteArray font(int names, uchar width = 4, int subrs = 5)
    {
        QByteArray cff("\1\0\4\4", 4);
        const auto index = [&](const QByteArray &data) {
            const quint32 end = quint32(data.size()) + 1;
            cff += QByteArray("\0\1", 2) + char(width) + QByteArray(width - 1, '\0') + '\1';
            for (int i = width - 1; i >= 0; --i)
                cff += char(end >> (8 * i));
            cff += data;
        };
        index("Name");
        index("Top");
        index(QByteArray(names, 'n'));
        QByteArray routines(subrs, 's');
        for (int i = 0; i < subrs; ++i)
            routines[i] = char(i * 7 + i / 256);
        index(routines);
        cff += "TAIL";
        QByteArray f("OTTO\0\1\0\0\0\0\0\0CFF \0\0\0\0\0\0\0\x1c", 24);
        for (int i = 3; i >= 0; --i)
            f += char(cff.size() >> (8 * i));
        return f + cff;
    }
    // a Type 1 font: FreeType doesn't know how much room its outlines need and moves them to a bigger block again and again
    static QByteArray type1(int glyphs, int lines)
    {
        const auto encrypt = [](QByteArray b, quint16 r) {
            for (char &c : b) {
                c = char(uchar(c) ^ (r >> 8));
                r = quint16((uchar(c) + r) * 52845 + 22719);
            }
            return b;
        };
        const auto number = [](int v) { return QByteArray(1, char(v + 139)); };   // -107...107
        QByteArray p = "\xf0\xf1\xf2\xf3" "dup /Private 5 dict dup begin /RD {string currentfile exch readstring pop} def /ND {def} def /BlueValues [] def"
                       " /lenIV 4 def /password 5839 def\n2 index /CharStrings " + QByteArray::number(glyphs) + " dict dup begin\n";
        for (int g = 0; g < glyphs; ++g) {
            QByteArray c = QByteArray(4, '\0') + number(0) + number(100) + '\x0d' + number(g % 90) + number(10) + '\x15';   // hsbw, rmoveto
            for (int i = 0; i < lines; ++i)
                c += number((i * 7 + g) % 60 - 30) + number((i * 5 + g) % 50 - 25) + '\x05';   // rlineto
            c = encrypt(c + "\x09\x0e", 4330);   // closepath, endchar
            p += (g ? "/g" + QByteArray::number(g) : QByteArray("/.notdef")) + ' ' + QByteArray::number(c.size()) + " RD " + c + " ND\n";
        }
        p += "end end readonly put noaccess put dup/FontName get exch definefont pop mark currentfile closefile\n";
        return "%!PS-AdobeFont-1.0: Big 1.0\n/FontInfo 1 dict dup begin /FamilyName (Big) def end def /FontName /Big def /Encoding StandardEncoding def"
               " /PaintType 0 def /FontType 1 def /FontMatrix [0.001 0 0 0.001 0 0] def /FontBBox {0 0 1000 1000} def currentfile eexec\n"
            + encrypt(p, 55665) + '\n' + QByteArray(512, '0') + "\ncleartomark\n";
    }
    // f, written to a file, mapped and changed like FT_New_Face does it
    static bool drop(QByteArray &f)
    {
        QTemporaryFile file;
        if (f.isEmpty() || !file.open() || file.write(f) != f.size() || !file.flush())
            return false;
        void *p = mmap(nullptr, size_t(f.size()), PROT_READ | PROT_WRITE, MAP_PRIVATE, file.handle(), 0);
        if (p == MAP_FAILED)
            return false;
        const bool done = SharedFonts::dropGlyphNames(static_cast<uchar *>(p), size_t(f.size()), file.handle());
        f = QByteArray(static_cast<const char *>(p), f.size());
        munmap(p, size_t(f.size()));
        return done;
    }

private Q_SLOTS:
    void initTestCase()
    {
        for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::FontsLocation) + QStringList{u"/usr/local/share/fonts"_s, u"/usr/share/fonts"_s}) {
            QDirIterator it(dir, {u"SF-Pro-Text-Regular.otf"_s, u"SF-Pro-Rounded-Bold.otf"_s, u"SF-Pro.ttf"_s, u"SF-Mono-Regular.otf"_s, u"NewYork.ttf"_s},
                            QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
            while (it.hasNext())
                if (const QString f = it.next(); !std::any_of(m_fonts.cbegin(), m_fonts.cend(), [&](const QString &o) { return QFileInfo(o).fileName() == QFileInfo(f).fileName(); }))
                    m_fonts << f;
        }
    }

    void onlyNamesGo_data()
    {
        QTest::addColumn<int>("names");
        QTest::addColumn<int>("subrs");
        for (const int names : {70'000, 77'777, 81'920, 100'000})
            for (const int subrs : {5, 3000, 4096, 9000, 200'000})
                QTest::addRow("%d names, %d subroutines", names, subrs) << names << subrs;
    }
    void onlyNamesGo()
    {
        QFETCH(int, names);
        QFETCH(int, subrs);
        const QByteArray before = font(names, 4, subrs);
        QByteArray after = before;
        QVERIFY(drop(after));
        QCOMPARE(after.size(), before.size());
        const qsizetype strings = before.indexOf("nnnn") - 11, old = strings + 11 + names, length = 11 + subrs;
        QCOMPARE(after.first(strings), before.first(strings));
        const auto offset = [&](qsizetype at) { return qFromBigEndian<quint32>(after.constData() + at); };
        QCOMPARE(after.sliced(strings, 3), QByteArray("\0\1\4", 3));
        QCOMPARE(offset(strings + 3), 1u);
        const qsizetype moved = strings + 11 + offset(strings + 7) - 1;   // where a reader finds the next INDEX
        QVERIFY(moved - strings < 5000);
        QVERIFY(after.sliced(moved, length) == before.sliced(old, length));
        QVERIFY(after.sliced(old + length) == before.sliced(old + length));   // everything found by offset
        QVERIFY(moved + length <= old + length);
    }

    void leavesOthersAlone()
    {
        QByteArray small = font(1000);
        QVERIFY(!drop(small));
        QCOMPARE(small, font(1000));
        // cut anywhere, or with any byte of the structure wrong: never a crash or a write outside
        const QByteArray whole = font(70'000);
        for (qsizetype n = 1; n < whole.size(); n += n < 200 ? 1 : 997) {
            QByteArray cut(whole.constData(), n);
            drop(cut);
        }
        for (qsizetype i = 0; i < 90; ++i)
            for (const char c : {'\0', '\1', '\x7f', '\xff'}) {
                QByteArray bad = whole;
                bad[i] = c;
                drop(bad);
            }
    }

    void sameGlyphs()
    {
        if (m_fonts.isEmpty())
            QSKIP("no San Francisco fonts here");
        FT_Library a, b;
        QCOMPARE(FT_Init_FreeType(&a), 0);
        QCOMPARE(FT_Init_FreeType(&b), 0);
        for (const QString &file : std::as_const(m_fonts)) {
            FT_Face x, y;
            QCOMPARE(original(a, file.toUtf8().constData(), 0, &x), 0);
            QCOMPARE(FT_New_Face(b, file.toUtf8().constData(), 0, &y), 0);
            QCOMPARE(y->num_glyphs, x->num_glyphs);
            QCOMPARE(QByteArray(y->family_name), QByteArray(x->family_name));
            QCOMPARE(QByteArray(y->style_name), QByteArray(x->style_name));
            QCOMPARE(y->face_flags & ~FT_FACE_FLAG_EXTERNAL_STREAM, x->face_flags & ~FT_FACE_FLAG_EXTERNAL_STREAM);
            QCOMPARE(y->num_charmaps, x->num_charmaps);
            for (FT_ULong c = 1; c < 0x30000; c += c < 0x3000 ? 1 : 13)
                QCOMPARE(FT_Get_Char_Index(y, c), FT_Get_Char_Index(x, c));
            for (const FT_ULong tag : {FT_MAKE_TAG('G', 'P', 'O', 'S'), FT_MAKE_TAG('G', 'S', 'U', 'B'), FT_MAKE_TAG('h', 'm', 't', 'x')}) {
                FT_ULong n = 0, m = 0;
                QCOMPARE(FT_Load_Sfnt_Table(y, tag, 0, nullptr, &m), FT_Load_Sfnt_Table(x, tag, 0, nullptr, &n));
                QCOMPARE(m, n);
                QByteArray t(qsizetype(n), '\0'), u = t;
                FT_Load_Sfnt_Table(x, tag, 0, reinterpret_cast<FT_Byte *>(t.data()), &n);
                FT_Load_Sfnt_Table(y, tag, 0, reinterpret_cast<FT_Byte *>(u.data()), &m);
                QVERIFY(t == u);
            }
            for (const FT_Int32 flags : {FT_Int32(FT_LOAD_NO_SCALE), FT_Int32(FT_LOAD_DEFAULT)}) {
                FT_Set_Pixel_Sizes(x, 0, 13);
                FT_Set_Pixel_Sizes(y, 0, 13);
                for (FT_Long g = 0; g < x->num_glyphs; g += flags == FT_LOAD_DEFAULT ? 7 : 1) {
                    QCOMPARE(FT_Load_Glyph(y, FT_UInt(g), flags), FT_Load_Glyph(x, FT_UInt(g), flags));
                    const FT_Outline &o = x->glyph->outline, &p = y->glyph->outline;
                    QCOMPARE(y->glyph->advance.x, x->glyph->advance.x);
                    QCOMPARE(p.n_points, o.n_points);
                    QCOMPARE(p.n_contours, o.n_contours);
                    QVERIFY(!o.n_points || !memcmp(o.points, p.points, sizeof(FT_Vector) * size_t(o.n_points)));
                }
            }
            FT_Done_Face(x);
            FT_Done_Face(y);
        }
        FT_Done_FreeType(a);
        FT_Done_FreeType(b);
    }

    void cheaperPerFace()
    {
        const auto otf = std::find_if(m_fonts.cbegin(), m_fonts.cend(), [](const QString &f) { return f.endsWith(u"SF-Pro-Text-Regular.otf"); });
        if (otf == m_fonts.cend())
            QSKIP("no San Francisco fonts here");
        const auto heap = [] { const auto m = mallinfo2(); return m.uordblks + m.hblkhd; };
        FT_Library l;
        QCOMPARE(FT_Init_FreeType(&l), 0);
        FT_Face x, y;
        const size_t h0 = heap();
        QCOMPARE(original(l, otf->toUtf8().constData(), 0, &x), 0);
        const size_t h1 = heap();
        QCOMPARE(FT_New_Face(l, otf->toUtf8().constData(), 0, &y), 0);
        const size_t h2 = heap();
        qInfo("one face: %zu KB, with Shelf's FT_New_Face %zu KB", (h1 - h0) / 1024, (h2 - h1) / 1024);
        QVERIFY(h2 - h1 < (h1 - h0) / 2);
        FT_Done_Face(y);
        FT_Done_Face(x);
        FT_Done_FreeType(l);
    }

    // equal tables are the same pages, a write stays in its own face, and with the last face they are gone
    void oneSetOfTables()
    {
        const auto otf = std::find_if(m_fonts.cbegin(), m_fonts.cend(), [](const QString &f) { return f.endsWith(u"SF-Pro-Text-Regular.otf"); });
        if (otf == m_fonts.cend())
            QSKIP("no San Francisco fonts here");
        struct Table { quintptr from, to; qint64 offset; };
        const auto tables = [] {
            QList<Table> r;
            QFile maps(u"/proc/self/maps"_s);
            if (maps.open(QIODevice::ReadOnly))
                for (const QByteArray &line : maps.readAll().split('\n'))
                    if (line.contains("shelf-font-tables")) {
                        const auto f = line.simplified().split(' ');
                        r.append({f[0].split('-')[0].toULongLong(nullptr, 16), f[0].split('-')[1].toULongLong(nullptr, 16), f[2].toLongLong(nullptr, 16)});
                    }
            return r;
        };
        const auto inUse = [] {   // bytes of the memory file
            for (const QFileInfo &f : QDir(u"/proc/self/fd"_s).entryInfoList(QDir::Files | QDir::System))
                if (struct stat st; f.symLinkTarget().contains(u"shelf-font-tables") && ::stat(qPrintable(f.filePath()), &st) == 0)
                    return qint64(st.st_blocks) * 512;
            return qint64(-1);
        };
        FT_Library l[2];
        FT_Face f[2];
        qint64 one = 0;
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(FT_Init_FreeType(&l[i]), 0);
            QCOMPARE(FT_New_Face(l[i], otf->toUtf8().constData(), 0, &f[i]), 0);
            if (!i)
                one = inUse();
        }
        QVERIFY2(one > 256 * 1024, qPrintable(QString::number(one)));
        QCOMPARE(inUse(), one);
        const QList<Table> all = tables();
        const auto twin = std::find_if(all.cbegin() + 1, all.cend(), [&](const Table &t) { return t.offset == all.first().offset; });
        QVERIFY(twin != all.cend());
        auto *a = reinterpret_cast<uchar *>(all.first().from), *b = reinterpret_cast<uchar *>(twin->from);
        const uchar was = b[100];
        a[100] = uchar(was + 1);
        QCOMPARE(b[100], was);
        a[100] = was;
        for (int i = 0; i < 2; ++i) {
            FT_Done_Face(f[i]);
            FT_Done_FreeType(l[i]);
        }
        QVERIFY(tables().isEmpty());
        QCOMPARE(inUse(), 0);
    }

    // run with SHELF_MEMORY_SAVERS=0 (shell-sharedfonts-off): every face is FreeType's own
    void switchedOff()
    {
        if (m_fonts.isEmpty())
            QSKIP("no San Francisco fonts here");
        FT_Library l;
        QCOMPARE(FT_Init_FreeType(&l), 0);
        FT_Face f;
        QCOMPARE(FT_New_Face(l, m_fonts.constFirst().toUtf8().constData(), 0, &f), 0);
        QCOMPARE(bool(f->face_flags & FT_FACE_FLAG_EXTERNAL_STREAM), qgetenv("SHELF_MEMORY_SAVERS") != "0");
        FT_Done_Face(f);
        FT_Done_FreeType(l);
    }

    void manyThreads()
    {
        if (m_fonts.isEmpty())
            QSKIP("no San Francisco fonts here");
        std::atomic<int> bad = 0;
        std::vector<std::thread> threads;
        for (int t = 0; t < 12; ++t)
            threads.emplace_back([&] {
                FT_Library l;
                FT_Init_FreeType(&l);
                for (int i = 0; i < 40; ++i) {
                    FT_Face f = nullptr;
                    if (FT_New_Face(l, m_fonts.at(i % m_fonts.size()).toUtf8().constData(), 0, &f)) { ++bad; continue; }
                    FT_Set_Pixel_Sizes(f, 0, 13);
                    if (FT_Load_Char(f, 'A', FT_LOAD_RENDER) || !f->glyph->bitmap.width) ++bad;
                    FT_Done_Face(f);
                }
                FT_Done_FreeType(l);
            });
        for (auto &t : threads)
            t.join();
        QCOMPARE(bad.load(), 0);
    }

    // a block that was given back while the font opened may already be another thread's
    void tablesThatMove()
    {
        QTemporaryDir dir;
        QByteArrayList files;
        for (const auto &[glyphs, lines] : {std::pair(400, 250), std::pair(900, 200), std::pair(300, 500), std::pair(1200, 120)}) {
            QFile f(dir.filePath(QString::number(glyphs) + u".pfa"_s));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(type1(glyphs, lines)) > 0);
            files << f.fileName().toUtf8();
        }
        const auto outlines = [](FT_Face f) {
            size_t h = 0;
            for (FT_Long g = 0; g < f->num_glyphs; ++g) {
                h = qHash(FT_Load_Glyph(f, FT_UInt(g), FT_LOAD_NO_SCALE), h);
                h = qHashBits(f->glyph->outline.points, sizeof(FT_Vector) * size_t(f->glyph->outline.n_points), h);
            }
            return h;
        };
        QList<size_t> right;
        FT_Library l;
        QCOMPARE(FT_Init_FreeType(&l), 0);
        for (const QByteArray &file : std::as_const(files)) {
            FT_Face f;
            QCOMPARE(original(l, file.constData(), 0, &f), 0);
            QVERIFY(f->num_glyphs >= 300);
            right << outlines(f);
            FT_Done_Face(f);
        }
        FT_Done_FreeType(l);
        std::atomic<int> bad = 0;
        std::vector<std::thread> threads;
        s_slow = true;
        for (int t = 0; t < 8; ++t)
            threads.emplace_back([&, t] {
                FT_Library own;
                FT_Init_FreeType(&own);
                for (int i = 0; i < 130; ++i) {
                    const int k = (i * 3 + t) % files.size();
                    FT_Face f = nullptr;
                    if (FT_New_Face(own, files.at(k).constData(), 0, &f)) { ++bad; continue; }
                    bad += outlines(f) != right.at(k);
                    FT_Done_Face(f);
                }
                FT_Done_FreeType(own);
            });
        for (auto &t : threads)
            t.join();
        s_slow = false;
        QCOMPARE(s_unfinished.load(), 0);
        QCOMPARE(bad.load(), 0);
    }

    void unreadable()
    {
        FT_Library l;
        QCOMPARE(FT_Init_FreeType(&l), 0);
        FT_Face f = nullptr;
        QVERIFY(FT_New_Face(l, "/nonexistent.otf", 0, &f) != 0);
        QTemporaryDir dir;
        QFile junk(dir.filePath(u"junk.otf"_s));
        QVERIFY(junk.open(QIODevice::WriteOnly) && junk.write(font(70'000)) > 0);
        junk.close();
        QVERIFY(FT_New_Face(l, junk.fileName().toUtf8().constData(), 0, &f) != 0);
        FT_Done_FreeType(l);
    }
};

QTEST_GUILESS_MAIN(TestSharedFonts)
#include "tst_sharedfonts.moc"
