// Saving must not hold up the thread that asks for it (filesaver.h, inifile.h)
#include "inifile.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

using namespace Qt::StringLiterals;

class TestFileSaver : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    static void slowDisk(int ms) { FileSaver::run([ms] { QThread::msleep(ms); }); }
    static QByteArray onDisk(const QString &file)
    {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private Q_SLOTS:
    void atOnceWithoutTheThread()
    {
        const QString file = m_dir.filePath(u"new/a.json"_s);
        QVERIFY(FileSaver::write(file, "one"));
        QCOMPARE(onDisk(file), "one");
        QVERIFY(!FileSaver::write(u"/proc/nowhere/a"_s, "x"));
        IniFile ini(m_dir.filePath(u"s.ini"_s));
        ini.setValue(u"Dock/size"_s, 40);
        ini.setValue(u"Dock/pins"_s, QStringList{u"a"_s, u"b"_s});
        ini.sync();
        const IniFile again(m_dir.filePath(u"s.ini"_s));
        QCOMPARE(again.value(u"Dock/size"_s).toInt(), 40);
        QCOMPARE(again.value(u"Dock/pins"_s).toStringList().size(), 2);
    }

    void neverWaitsForTheDisk()
    {
        FileSaver::start();
        const QString file = m_dir.filePath(u"b.json"_s), conf = m_dir.filePath(u"t.ini"_s);
        IniFile ini(conf), other(conf);
        QElapsedTimer t;
        t.start();
        slowDisk(700);
        FileSaver::write(file, "one");
        FileSaver::write(file, "two");
        ini.setValue(u"Apps/a"_s, true);
        ini.sync();
        ini.setValue(u"Apps/b"_s, 0.5);
        ini.remove(u"Apps/a"_s);
        ini.sync();
        ini.sync();   // reads the file, which has none of it yet
        QVERIFY2(t.elapsed() < 300, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(FileSaver::read(file), "two");
        QVERIFY(onDisk(file).isEmpty());
        QVERIFY(!ini.contains(u"Apps/a"_s));
        QCOMPARE(ini.value(u"Apps/b"_s), QVariant(0.5));
        QVERIFY(FileSaver::flush(5000));
        QCOMPARE(onDisk(file), "two");
        QCOMPARE(FileSaver::read(file), "two");
        other.sync();
        QCOMPARE(other.allKeys(), QStringList{u"Apps/b"_s});
        ini.sync();
        QCOMPARE(ini.value(u"Apps/b"_s).typeId(), QMetaType::Double);   // our own value, not the file's text: nothing changed
    }

    void anotherProcessWritesTheSameFile()
    {
        const QString conf = m_dir.filePath(u"u.ini"_s);
        IniFile ini(conf);
        ini.setValue(u"Dock/size"_s, 40);
        ini.sync();
        QVERIFY(FileSaver::flush(5000));
        slowDisk(200);
        ini.setValue(u"NotificationApps/x/name"_s, u"X"_s);   // ours waits ...
        ini.sync();
        {
            QSettings settings(conf, QSettings::IniFormat);   // ... while System Settings writes
            settings.setValue(u"Dock/size"_s, 64);
            settings.setValue(u"Clock/seconds"_s, true);
        }
        ini.sync();
        QCOMPARE(ini.value(u"Dock/size"_s).toInt(), 64);
        QCOMPARE(ini.childGroups(u"NotificationApps"_s), QStringList{u"x"_s});
        QVERIFY(FileSaver::flush(5000));
        const IniFile all(conf);
        QCOMPARE(all.allKeys(), (QStringList{u"Clock/seconds"_s, u"Dock/size"_s, u"NotificationApps/x/name"_s}));
        QCOMPARE(all.value(u"Dock/size"_s).toInt(), 64);
    }

    void giveUpOnADiskThatDoesntAnswer()
    {
        slowDisk(600);
        QVERIFY(!FileSaver::flush(50));
        QVERIFY(FileSaver::flush(5000));
    }
};
QTEST_GUILESS_MAIN(TestFileSaver)
#include "tst_filesaver.moc"
