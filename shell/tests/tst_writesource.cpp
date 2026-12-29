// The shell's side of Jarvis. Write with Jarvis without a selection takes the clipboard, but never a password a password manager put
// there; rich cards belong to the question on the answer card.
#include "jarvis.h"
#include "../../shelfkit/typing/fieldreply.h"
#include "windows.h"
#include "windowshot.h"

#include <QDBusConnection>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

// what this test has nothing to do with
WindowTracker *WindowTracker::instance() { return nullptr; }
QVariantMap WindowTracker::frontWindow() const { return {}; }
void captureWindow(const QString &, QObject *, std::function<void(const QImage &, const QString &)>) {}

// an app with the field the text is from (shelfkit/typing/textbridge.h), and the daemon
class FieldStandIn : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Field")
public:
    int can = FieldReply::Done, will = FieldReply::Done;
    QStringList asked, put;
    qint64 age = 0;
public Q_SLOTS:
    Q_SCRIPTABLE int CanReplace(const QString &id) { asked << id; return can; }
    Q_SCRIPTABLE int Replace(const QString &id, const QString &text, qlonglong stamp) { put << id << text; age = FieldReply::now() - stamp; return will; }
};
class DaemonStandIn : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Agent1")
public Q_SLOTS:
    Q_SCRIPTABLE QString Rewrite(const QString &, const QString &) { return u"w"_s; }
    Q_SCRIPTABLE bool Cancel(const QString &) { return true; }
};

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
    void initTestCase()
    {
        QVERIFY2(qEnvironmentVariableIsSet("SHELF_PRIVATE_BUS"), "start it through ctest: it asks the daemon on the session bus");
        qputenv("PATH", QByteArray(m_dir.path().toUtf8() + ":" + qgetenv("PATH")));
    }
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
    void replace()
    {
        auto app = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"app"_s);
        FieldStandIn f;
        DaemonStandIn d;
        QVERIFY(app.registerObject(u"/Field"_s, &f, QDBusConnection::ExportScriptableSlots) && app.registerObject(u"/org/shelf/Agent1"_s, &d, QDBusConnection::ExportScriptableSlots)
                && app.registerService(u"org.shelf.Agent1"_s));
        Jarvis j;
        const auto write = [&j](const QString &result) {
            j.rewrite(u"rewrite"_s);
            QCOMPARE(j.writePhase(), u"streaming"_s);
            QCOMPARE(j.writeReplace(), j.writeReplace().isEmpty() ? QString() : u"waiting"_s);
            QTest::qWait(100);      // the conversation's id
            QVERIFY(QMetaObject::invokeMethod(&j, "onDelta", Q_ARG(QString, u"w"_s), Q_ARG(QString, result)));
            QVERIFY(QMetaObject::invokeMethod(&j, "onDone", Q_ARG(QString, u"w"_s), Q_ARG(QString, QString())));
            QCOMPARE(j.writePhase(), u"done"_s);
        };
        // offered only for a field, only when there is a result, done only by the click
        j.openWrite(u"some words"_s);
        QCOMPARE(j.writeReplace(), QString());
        j.openWrite(u"some words"_s, u"org.example.Named"_s, u"1"_s);      // no app writes this
        QCOMPARE(j.writeReplace(), QString());
        j.openWrite(u"some words"_s, QDBusConnection::sessionBus().baseService(), u"1"_s);      // Spotlight's: closed by now
        QCOMPARE(j.writeReplace(), QString());
        j.openWrite(u" their going\n"_s, app.baseService(), u"1"_s);
        QCOMPARE(j.writeReplace(), u"waiting"_s);
        j.replaceWithWriteResult();
        write(u"They're going"_s);
        QTRY_COMPARE(j.writeReplace(), u"ready"_s);
        j.rewrite(u"concise"_s);                                       // another way of saying it
        QCOMPARE(j.writeReplace(), u"waiting"_s);
        j.replaceWithWriteResult();
        QTest::qWait(100);
        QVERIFY(f.put.isEmpty());
        QVERIFY(QMetaObject::invokeMethod(&j, "onDelta", Q_ARG(QString, u"w"_s), Q_ARG(QString, u"Off they go\n"_s)));
        QVERIFY(QMetaObject::invokeMethod(&j, "onDone", Q_ARG(QString, u"w"_s), Q_ARG(QString, QString())));
        QTRY_COMPARE(j.writeReplace(), u"ready"_s);
        QVERIFY(f.put.isEmpty());
        j.replaceWithWriteResult();
        j.replaceWithWriteResult();                                    // a double click
        QTRY_VERIFY(!j.writeOpen());
        QCOMPARE(f.put, (QStringList{u"1"_s, u" Off they go\n"_s}));      // the space around it stays
        QVERIFY(f.age >= 0 && f.age < 1000);
        QCOMPARE(j.writeNote(), QString());

        // changed while Jarvis wrote; changed between that and the click
        f.can = FieldReply::Changed;
        j.openWrite(u"their going"_s, app.baseService(), u"2"_s);
        write(u"They're going"_s);
        QTRY_VERIFY(j.writeNote().contains(u"has changed"_s));
        QCOMPARE(j.writeReplace(), QString());
        QVERIFY(j.writeOpen());
        f.can = FieldReply::Done;
        f.will = FieldReply::Changed;
        j.openWrite(u"their going"_s, app.baseService(), u"3"_s);
        QCOMPARE(j.writeNote(), QString());
        write(u"They're going"_s);
        QTRY_COMPARE(j.writeReplace(), u"ready"_s);
        j.replaceWithWriteResult();
        QTRY_VERIFY(j.writeNote().contains(u"has changed"_s));
        QVERIFY(j.writeOpen());
        QCOMPARE(j.writeResult(), u"They're going"_s);                 // still there to copy
        // the app is gone
        j.openWrite(u"their going"_s, u":1.99999"_s, u"4"_s);
        write(u"They're going"_s);
        QTRY_VERIFY(j.writeNote().contains(u"any more"_s));
        // an answer about a text that is no longer on the panel
        j.openWrite(u"their going"_s, app.baseService(), u"5"_s);
        write(u"They're going"_s);
        j.openWrite(u"other words"_s, app.baseService(), u"6"_s);
        QTest::qWait(200);
        QCOMPARE(j.writeReplace(), u"waiting"_s);
        // nothing came: nothing is put there
        write({});
        QTest::qWait(100);
        QCOMPARE(j.writeReplace(), u"waiting"_s);
        app.unregisterService(u"org.shelf.Agent1"_s);
        QDBusConnection::disconnectFromBus(u"app"_s);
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
