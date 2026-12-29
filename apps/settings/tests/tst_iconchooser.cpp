// Settings > Appearance > Customize Icons…: the picture is read by a process of its own, and whatever happens to that, the sheet says so
#include "iconchooser.h"
#include "icons.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using ShelfKit::Icons;

class TstIconChooser : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QString write(const QString &name, const QByteArray &data)
    {
        QFile f(m_dir.filePath(name));
        if (f.open(QIODevice::WriteOnly))
            f.write(data);
        return f.fileName();
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_dir.filePath(u"data"_s).toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(u"config"_s).toLocal8Bit());
        IconChooser::s_reader = QString::fromLocal8Bit(SHELF_SETTINGS);
        (void)ShelfKit::IconWatcher::instance();
    }

    void aPictureAndBack()
    {
        IconChooser c;
        QSignalSpy news(&c, &IconChooser::revisionChanged);
        QImage red(300, 300, QImage::Format_ARGB32);
        red.fill(Qt::red);
        const QString file = m_dir.filePath(u"a b#%41 \u05d0.png"_s);
        QVERIFY(red.save(file));
        c.choose(u"finder"_s, QUrl::fromLocalFile(file));
        QVERIFY(c.busy());
        QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 15000);
        QCOMPARE(c.problem(), QString());
        QTRY_VERIFY_WITH_TIMEOUT(c.own(u"finder"_s), 2000);
        QVERIFY(!news.isEmpty() && !c.asIs(u"finder"_s));
        QCOMPARE(Icons::render(u"finder"_s, 64).pixelColor(32, 32), QColor(Qt::red));
        c.setAsIs(u"finder"_s, true);
        QTRY_VERIFY_WITH_TIMEOUT(c.asIs(u"finder"_s), 2000);
        // dropped by Finder: its own list counts, Qt's may hold a key of the document portal
        c.useOriginal(u"finder"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!c.own(u"finder"_s), 2000);
        c.chooseDropped(u"finder"_s, {QUrl(u"key"_s)}, QString::fromLatin1(QUrl::fromLocalFile(file).toEncoded()) + u"\r\n"_s);
        QTRY_VERIFY_WITH_TIMEOUT(c.own(u"finder"_s), 15000);
        QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 2000);
        c.setAsIs(u"finder"_s, true);
        QTRY_VERIFY_WITH_TIMEOUT(c.asIs(u"finder"_s), 2000);
        // a bad one afterwards changes nothing
        c.choose(u"finder"_s, QUrl::fromLocalFile(write(u"bad.png"_s, "no picture")));
        QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 15000);
        QVERIFY(c.problem().contains(u"PNG and SVG"));
        QVERIFY(c.asIs(u"finder"_s));
        c.useOriginal(u"finder"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!c.own(u"finder"_s), 2000);
        QCOMPARE(c.problem(), QString());
    }

    void saysWhatIsWrong()
    {
        IconChooser c;
        const QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 9 9\">";
        const std::pair<QUrl, QString> bad[] = {
            {QUrl(u"https://example.com/a.png"_s), u"on this computer"_s},
            {QUrl::fromLocalFile(m_dir.filePath(u"gone.png"_s)), u"any more"_s},
            {QUrl::fromLocalFile(u"/dev/zero"_s), u"any more"_s},
            {QUrl::fromLocalFile(write(u"out.svg"_s, svg + "<image width=\"9\" height=\"9\" xlink:href=\"/etc/hostname\"/></svg>")), u"other files"_s},
            {QUrl::fromLocalFile(write(u"none.svg"_s, svg + "</svg>")), u"nothing to see"_s}};
        for (const auto &[url, says] : bad) {
            c.choose(u"com.example.x"_s, url);
            QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 15000);
            QVERIFY2(c.problem().contains(says), qPrintable(url.toString() + u": "_s + c.problem()));
            QVERIFY(!c.own(u"com.example.x"_s));
        }
    }

    void aReaderThatHangsOrIsGone()
    {
        IconChooser c;
        const QString reader = IconChooser::s_reader, file = write(u"some.png"_s, "x");
        IconChooser::s_patience = 300;
        for (const QByteArray &script : {QByteArray("#!/bin/sh\nexec sleep 30\n"), QByteArray("#!/bin/sh\nkill -SEGV $$\n"), QByteArray("#!/bin/sh\nexit 99\n")}) {
            IconChooser::s_reader = write(u"reader.sh"_s, script);
            QVERIFY(QFile::setPermissions(IconChooser::s_reader, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
            c.choose(u"com.example.x"_s, QUrl::fromLocalFile(file));
            QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 5000);
            QVERIFY(c.problem().contains(u"couldn"));
        }
        IconChooser::s_reader = m_dir.filePath(u"no such program"_s);
        c.choose(u"com.example.x"_s, QUrl::fromLocalFile(file));
        QTRY_VERIFY_WITH_TIMEOUT(!c.busy(), 5000);
        QVERIFY(c.problem().contains(u"couldn"));
        IconChooser::s_reader = reader;
        IconChooser::s_patience = 15000;
    }

    void setsAndNames()
    {
        const QString theme = m_dir.filePath(u"data/icons/Reds"_s);
        QVERIFY(QDir().mkpath(theme + u"/64/apps"_s));
        QImage red(64, 64, QImage::Format_ARGB32);
        red.fill(Qt::red);
        QVERIFY(red.save(theme + u"/64/apps/thing.png"_s));
        write(u"data/icons/Reds/index.theme"_s, "[Icon Theme]\nName=Red Things\nDirectories=64/apps\n");
        IconChooser c;
        c.findSets();
        QTRY_VERIFY_WITH_TIMEOUT(c.sets().contains(QVariantMap{{u"value"_s, u"Reds"_s}, {u"text"_s, u"Red Things"_s}}), 5000);
        QCOMPARE(c.sets().constFirst().toMap()[u"value"_s].toString(), QString());   // Shelf's own first
        c.findNames(u"Reds"_s);
        QTRY_COMPARE_WITH_TIMEOUT(c.names(), QStringList{u"thing"_s}, 5000);
        c.chooseFromSet(u"com.example.y"_s, u"Reds"_s, u"thing"_s);
        QTRY_VERIFY_WITH_TIMEOUT(c.own(u"com.example.y"_s), 15000);
        QCOMPARE(c.problem(), QString());
    }
};

QTEST_MAIN(TstIconChooser)
#include "tst_iconchooser.moc"
