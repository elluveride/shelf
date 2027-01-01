// VoiceOver and Read & Speak against stand-ins for orca and spd-say that only write down what they are told. No sound.
#include "speech.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestSpeech : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QString log() const
    {
        QFile f(m_dir.filePath(u"log"_s));
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }
    void program(const QString &name, const QByteArray &body)
    {
        QFile f(m_dir.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\nL=" + QFile::encodeName(m_dir.filePath(u"log"_s)) + "\n" + body);
        f.close();
        QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

private Q_SLOTS:
    void init()
    {
        for (const QString &f : QDir(m_dir.path()).entryList(QDir::Files)) QFile::remove(m_dir.filePath(f));
        qputenv("PATH", QFile::encodeName(m_dir.path()));   // nothing of the computer's own
    }
    void notInstalled()
    {
        Speech s([] { return u"text"_s; });
        QSignalSpy missing(&s, &Speech::missing);
        s.setReader(true);
        s.speakSelection(0);
        QCOMPARE(missing.size(), 2);
        QCOMPARE(missing.at(0).at(0).toString(), u"orca"_s);
        QCOMPARE(missing.at(1).at(0).toString(), u"spd-say"_s);
        QVERIFY(!s.reading() && !s.speaking());
    }
    void reader()
    {
        program(u"orca"_s, "trap 'echo end >> $L; exit 0' TERM\necho \"orca $*\" >> $L\nwhile :; do /usr/bin/sleep 0.05; done\n");
        Speech s([] { return QString(); });
        s.setReader(true);
        QTRY_COMPARE(log(), u"orca --replace\n"_s);
        s.setReader(false);
        QTRY_VERIFY(!s.reading());
        QCOMPARE(log(), u"orca --replace\nend\n"_s);
        s.setReader(true);
        QTRY_VERIFY(log().count(u"orca --replace"_s) == 2);
        s.setReader(false);                  // off and on again before it has ended: it runs in the end
        s.setReader(true);
        QTRY_VERIFY_WITH_TIMEOUT(log().count(u"orca --replace"_s) == 3, 5000);
        QVERIFY(s.reading());
    }
    void readerThatCannotStart()
    {
        program(u"orca"_s, "echo orca >> $L\nexit 1\n");
        Speech s([] { return QString(); });
        QSignalSpy gaveUp(&s, &Speech::gaveUp);
        s.setReader(true);
        QVERIFY(gaveUp.wait(3000));
        QTest::qWait(1500);
        QCOMPARE(log(), u"orca\n"_s);        // once, not for ever
    }
    void selection()
    {
        program(u"spd-say"_s, "echo \"say $*\" >> $L\n[ \"$1\" = --cancel ] && exit 0\n/usr/bin/cat >> $L\nexec /usr/bin/sleep 20\n");
        QString marked;
        Speech s([&] { return marked; });
        QSignalSpy nothing(&s, &Speech::nothingSelected);
        s.speakSelection(0);
        QCOMPARE(nothing.size(), 1);
        marked = u"  Über $(echo no) \"two\"\nlines "_s;
        s.speakSelection(30);
        QTRY_COMPARE(log(), u"say --pipe-mode --wait --application-name shelf --rate 30\nÜber $(echo no) \"two\"\nlines\n"_s);
        QVERIFY(s.speaking());
        s.speakSelection(30);                // the same key again stops it
        QTRY_VERIFY(log().endsWith(u"say --cancel\n"));
        QVERIFY(!s.speaking());
    }
};

QTEST_GUILESS_MAIN(TestSpeech)
#include "tst_speech.moc"
