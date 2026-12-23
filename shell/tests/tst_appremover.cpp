// Apps view > Move to Trash: what an app is and what goes with it, against a fake pacman and a fake removal helper.
// Nothing here can reach the real package manager.
#include "appremover.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestAppRemover : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/shelf-rm-XXXXXX"_s};
    QList<QVariantMap> m_asked;
    QString m_answer;
    QString write(const QString &name, const QByteArray &body, bool exec = false)
    {
        const QString p = m_dir.filePath(name);
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly) || f.write(body) != body.size())
            qFatal("write");
        f.close();
        if (exec)
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
        return p;
    }
    void prepare(AppRemover &r, const QString &answer, bool helper = true)
    {
        m_asked.clear();
        m_answer = answer;
        r.setTools(m_dir.filePath(u"tools"_s));
        r.setHelper(helper ? m_dir.filePath(u"tools/helper"_s) : QString());
        r.setAsker([this](const QVariantMap &p, std::function<void(const QString &, bool)> reply) {
            m_asked << p;
            reply(p.value(u"buttons"_s).toList().size() == 1 ? u"ok"_s : m_answer, false);
        });
    }
    QByteArray helperLog()
    {
        QFile f(m_dir.filePath(u"tools/log"_s));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QString info(int i) { return m_asked.at(i).value(u"info"_s).toString(); }

private Q_SLOTS:
    void init()
    {
        QDir().mkpath(m_dir.filePath(u"data"_s));
        qputenv("XDG_DATA_HOME", m_dir.filePath(u"data"_s).toUtf8());
        write(u"tools/pacman"_s, R"sh(#!/bin/sh
case "$1 $*" in
  "-Qqo "*/pkg.desktop) echo game ;;
  "-Qqo "*/lib.desktop) echo lib ;;
  "-Qqo "*/shelf.desktop) echo shelf-finder ;;
  "-Rs "*--print*game) printf 'game-data\ngame\n' ;;
  "-Rs "*--print*lib) echo "error: failed to prepare transaction (could not satisfy dependencies)" >&2
     echo ":: removing lib breaks dependency 'lib' required by desktop" >&2; exit 1 ;;
  *) echo "error: No package owns it" >&2; exit 1 ;;
esac
)sh", true);
        write(u"tools/helper"_s, "#!/bin/sh\necho \"$*\" >> \"$(dirname \"$0\")/log\"\nexit ${FAKE_CODE:-0}\n", true);
        QFile::remove(m_dir.filePath(u"tools/log"_s));
        qunsetenv("FAKE_CODE");
    }
    void aPackage()
    {
        AppRemover r;
        QSignalSpy gone(&r, &AppRemover::removed);
        const QString f = write(u"apps/pkg.desktop"_s, "x");
        prepare(r, u"cancel"_s);
        r.ask(u"pkg"_s, u"Game"_s, u"game"_s, f, false);
        QTRY_COMPARE(m_asked.size(), 1);
        QVERIFY(info(0).contains(u"game-data"_s));
        QCOMPARE(m_asked[0].value(u"buttons"_s).toList().at(0).toMap().value(u"id"_s).toString(), u"cancel"_s);   // Return = Cancel
        QTest::qWait(100);
        QVERIFY(helperLog().isEmpty());   // cancelled: nothing ran
        prepare(r, u"delete"_s);
        r.ask(u"pkg"_s, u"Game"_s, u"game"_s, f, false);
        QTRY_COMPARE(gone.count(), 1);
        QCOMPARE(helperLog(), QByteArray("pacman game\n"));
        qputenv("FAKE_CODE", "3");
        prepare(r, u"delete"_s);
        r.ask(u"pkg"_s, u"Game"_s, u"game"_s, f, false);
        QTRY_COMPARE(m_asked.size(), 2);   // the question, then the failure
        QCOMPARE(gone.count(), 1);
    }
    void withoutAHelperNothingRuns()
    {
        AppRemover r;
        QSignalSpy gone(&r, &AppRemover::removed);
        prepare(r, u"delete"_s, false);
        r.ask(u"pkg"_s, u"Game"_s, u"game"_s, write(u"apps/pkg.desktop"_s, "x"), false);
        QTRY_COMPARE(m_asked.size(), 2);
        QVERIFY(info(1).contains(u"pacman -Rs game"_s));
        QCOMPARE(gone.count(), 0);
    }
    void refusals()
    {
        AppRemover r;
        prepare(r, u"delete"_s);
        r.ask(u"pkg"_s, u"Game"_s, u"game"_s, write(u"apps/pkg.desktop"_s, "x"), true);   // open
        QCOMPARE(m_asked.size(), 1);
        r.ask(u"org.shelf.finder"_s, u"Finder"_s, u"finder"_s, write(u"apps/f.desktop"_s, "x"), false);
        QCOMPARE(m_asked.size(), 2);
        r.ask(u"x"_s, u"X"_s, u"x"_s, write(u"apps/shelf.desktop"_s, "x"), false);   // from a shelf package
        QTRY_COMPARE(m_asked.size(), 3);
        r.ask(u"lib"_s, u"Lib"_s, u"x"_s, write(u"apps/lib.desktop"_s, "x"), false);
        QTRY_COMPARE(m_asked.size(), 4);
        QVERIFY(info(3).contains(u"desktop"_s));
        r.ask(u"gone"_s, u"Gone"_s, u"x"_s, m_dir.filePath(u"apps/none.desktop"_s), false);
        QCOMPARE(m_asked.size(), 5);
        QVERIFY(helperLog().isEmpty());
    }
    void flatpakAndLauncher()
    {
        AppRemover r;
        QSignalSpy gone(&r, &AppRemover::removed);
        prepare(r, u"delete"_s);
        r.ask(u"com.example.App"_s, u"App"_s, u"x"_s, write(u"flatpak/exports/share/applications/com.example.App.desktop"_s, "[Desktop Entry]\nX-Flatpak=com.example.App\n"), false);
        QTRY_COMPARE(gone.count(), 1);
        QCOMPARE(helperLog(), QByteArray("flatpak-user com.example.App\n"));
        const QString own = write(u"apps/mine.desktop"_s, "x");
        r.ask(u"mine"_s, u"Mine"_s, u"x"_s, own, false);
        QTRY_COMPARE(gone.count(), 2);
        QVERIFY(!QFile::exists(own));
        QVERIFY(QFile::exists(m_dir.filePath(u"data/Trash/files/mine.desktop"_s)));   // recoverable
        QCOMPARE(helperLog(), QByteArray("flatpak-user com.example.App\n"));
    }
};

QTEST_GUILESS_MAIN(TestAppRemover)
#include "tst_appremover.moc"
