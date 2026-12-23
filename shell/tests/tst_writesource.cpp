// Write with Jarvis without a selection takes the clipboard, but never a password a password manager put there.
#include "jarvis.h"
#include "windows.h"
#include "windowshot.h"

#include <QFile>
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
};

QTEST_MAIN(TestWriteSource)
#include "tst_writesource.moc"
