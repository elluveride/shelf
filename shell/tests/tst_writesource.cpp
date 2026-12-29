// The shell's side of Jarvis. Write with Jarvis without a selection takes the clipboard, but never a password a password manager put
// there; rich cards belong to the question on the answer card.
#include "jarvis.h"
#include "windows.h"
#include "windowshot.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

// what this test has nothing to do with
WindowTracker *WindowTracker::instance() { return nullptr; }
QVariantMap WindowTracker::frontWindow() const { return {}; }
void captureWindow(const QString &, QObject *, std::function<void(const QImage &, const QString &)>) {}

class TestWriteSource : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    // a wl-paste whose selection is empty and whose clipboard holds `text`, offered as `types`
    void clipboard(const QByteArray &text, const QByteArray &types)
    {
        QFile f(m_dir.filePath(u"wl-paste"_s));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\ncase \"$*\" in *--primary*) exit 1;; *--list-types*) printf '" + types + "';; *) printf '" + text + "';; esac\n");
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
private Q_SLOTS:
    void initTestCase() { qputenv("PATH", QByteArray(m_dir.path().toUtf8() + ":" + qgetenv("PATH"))); }
    void passwordsStayOut()
    {
        Jarvis j;
        clipboard("some words", "text/plain\\n");
        j.openWrite({});
        QCOMPARE(j.writeSource(), u"some words"_s);
        clipboard("hunter2", "text/plain\\nx-kde-passwordManagerHint\\n");
        j.openWrite({});
        QCOMPARE(j.writeSource(), QString());
    }
    void cards()
    {
        Jarvis j;
        const auto card = [&j](const QString &cid, const QString &json) { QVERIFY(QMetaObject::invokeMethod(&j, "onCard", Q_ARG(QString, cid), Q_ARG(QString, json))); };
        const auto heard = [&j](const QString &cid) { QVERIFY(QMetaObject::invokeMethod(&j, "onTranscript", Q_ARG(QString, cid), Q_ARG(QString, u"?"_s))); };
        const QString sw = uR"({"type":"card","id":"%1","kind":"setting","data":{"setting":"wifi","on":%2}})"_s;
        card(u"c1"_s, sw.arg(u"a"_s, u"true"_s));
        QVERIFY(j.cards().isEmpty());   // nothing was asked here
        heard(u"c1"_s);
        QSignalSpy changed(&j, &Jarvis::cardsChanged);
        card(u"other"_s, sw.arg(u"x"_s, u"true"_s));
        card(u"c1"_s, u"no json"_s);
        QCOMPARE(changed.size(), 0);
        card(u"c1"_s, sw.arg(u"a"_s, u"true"_s));
        card(u"c1"_s, sw.arg(u"b"_s, u"true"_s));
        QVERIFY(QMetaObject::invokeMethod(&j, "onDone", Q_ARG(QString, u"c1"_s), Q_ARG(QString, QString())));
        card(u"c1"_s, sw.arg(u"a"_s, u"false"_s));   // clicked: the same card as it is now
        card(u"c1"_s, sw.arg(u"old"_s, u"false"_s));  // an earlier question's, clicked in the Jarvis app
        QCOMPARE(j.cards().size(), 2);
        QCOMPARE(j.cards().at(0).toMap().value(u"data"_s).toMap().value(u"on"_s).toBool(), false);
        QCOMPARE(j.cards().at(1).toMap().value(u"data"_s).toMap().value(u"on"_s).toBool(), true);
        heard(u"c1"_s);   // the next question
        QVERIFY(j.cards().isEmpty());
        card(u"c1"_s, sw.arg(u"c"_s, u"true"_s));
        QCOMPARE(j.cards().size(), 1);
        j.reset();
        QVERIFY(j.cards().isEmpty());
    }
};

QTEST_MAIN(TestWriteSource)
#include "tst_writesource.moc"
