// Profiles (kept in terminal.conf, applied to running terminals) and split panes, with real shells in Konsole's part.
#include "profile.h"
#include "settingswindow.h"
#include "splitview.h"
#include "terminalview.h"
#include "terminalwindow.h"

#include <QAction>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QPointer>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QClipboard>
#include <QtTest>

#include <csignal>

using namespace Qt::StringLiterals;

// output without an end, and an ordinary end when told to: a shell that is killed leaves Konsole's notice standing in its pane
static const QString kBusy = u"trap 'kill $!; exit 0' TERM; yes output & wait"_s;

class TerminalTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/terminal-XXXXXX"_s};
    static QAction *action(TerminalWindow *w, const QString &text)
    {
        for (QAction *a : w->findChildren<QAction *>()) if (a->text() == text) return a;
        return nullptr;
    }

    static QElapsedTimer started() { QElapsedTimer t; t.start(); return t; }
    static bool zombie(int pid)
    {
        QFile f(u"/proc/%1/stat"_s.arg(pid));
        return !f.open(QIODevice::ReadOnly) || f.readAll().contains(") Z");
    }

private Q_SLOTS:
    void initTestCase()
    {
        for (const char *v : {"HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME"}) {
            const QString d = m_dir.path() + u'/' + QString::fromLatin1(v);
            QDir().mkpath(d);
            qputenv(v, QFile::encodeName(d));
        }
        qputenv("SHELF_TERMINAL_APPEARANCE", "dark");
        QApplication::setQuitOnLastWindowClosed(false);
    }

    void builtInProfiles()
    {
        Profile *p = Profile::instance();
        QCOMPARE(p->defaultName(), u"Basic"_s);
        QCOMPARE(p->profiles().size(), 9);
        QCOMPARE(p->profile(u"Homebrew"_s).background, QColor(Qt::black));
        QCOMPARE(p->profile(u"no such"_s).name, u"Basic"_s);
        QVERIFY(p->profile({}).background.isValid());
        const QString basic = p->konsoleProfile(u"Basic"_s), grass = p->konsoleProfile(u"Grass"_s);
        QVERIFY(basic != grass && QFile::exists(basic) && QFile::exists(grass));
        QCOMPARE(p->konsoleProfile(u"Grass"_s), grass);
    }
    void ownProfilesAreKept()
    {
        Profile *p = Profile::instance();
        QSignalSpy changed(p, &Profile::changed);
        TermProfile mine = p->profile(u"Ocean"_s);
        mine.name = p->unusedName(u"Ocean"_s);
        QCOMPARE(mine.name, u"Ocean 2"_s);
        mine.builtIn = false;
        mine.size = 15;
        mine.background = QColor(1, 2, 3);
        const QString ocean = p->konsoleProfile(u"Ocean"_s);
        p->save(mine);
        p->setDefault(mine.name);
        QCOMPARE(changed.size(), 2);
        QVERIFY(p->konsoleProfile(mine.name) != ocean);
        QCOMPARE(p->konsoleProfile({}), p->konsoleProfile(mine.name));
        QSettings file(qEnvironmentVariable("XDG_CONFIG_HOME") + u"/shelf/terminal.conf"_s, QSettings::IniFormat);
        QCOMPARE(file.value(u"default"_s).toString(), mine.name);
        QCOMPARE(file.value(u"profiles/1/background"_s).toString(), u"#010203"_s);
        // a changed built-in one comes back as it was
        TermProfile grass = p->profile(u"Grass"_s);
        grass.size = 20;
        p->save(grass);
        QCOMPARE(p->profile(u"Grass"_s).size, 20);
        QVERIFY(p->profile(u"Grass"_s).builtIn);
        p->remove(u"Grass"_s);
        QCOMPARE(p->profile(u"Grass"_s).size, 11);
        p->remove(mine.name);
        QCOMPARE(p->defaultName(), u"Basic"_s);
        QCOMPARE(p->profiles().size(), 9);
    }
    void opacity()
    {
        Profile *p = Profile::instance();
        const QString before = p->konsoleProfile(u"Ocean"_s);
        TermProfile o = p->profile(u"Ocean"_s);
        QCOMPARE(o.opacity, 100);
        QVERIFY(o.blur);
        const auto scheme = [](const QString &profile) {
            QFile f(QFileInfo(profile).path() + u"/../data/konsole/"_s + QFileInfo(profile).completeBaseName() + u".colorscheme"_s);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        QVERIFY(scheme(before).contains("Opacity=1\n"));
        o.opacity = 70;
        p->save(o);
        QVERIFY(p->konsoleProfile(u"Ocean"_s) != before);
        QVERIFY(scheme(p->konsoleProfile(u"Ocean"_s)).contains("Opacity=0.7\n"));
        TerminalWindow w(QDir::homePath(), {}, u"Ocean"_s);
        QCOMPARE(w.palette().color(QPalette::Window).alpha(), 179);
        p->remove(u"Ocean"_s);
        QCOMPARE(w.palette().color(QPalette::Window).alpha(), 255);
        QCOMPARE(p->konsoleProfile(u"Ocean"_s), before);
    }
    void splitPanes()
    {
        QPointer<TerminalWindow> w = TerminalWindow::open(m_dir.path(), {u"/bin/sh"_s});
        if (!w->current() || !w->current()->isValid()) QSKIP("no konsolepart");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        TerminalView *a = w->current();
        TerminalView *b = w->splitPane(Qt::Horizontal);
        QCOMPARE(w->current(), b);
        TerminalView *c = w->splitPane(Qt::Vertical);               // b above c, both right of a
        SplitView *tab = w->currentTab();
        QCOMPARE(tab->views(), (QList<TerminalView *>{a, b, c}));
        QTRY_VERIFY(a->width() > 100 && qAbs(a->width() - b->width()) < 12);
        QVERIFY(qAbs(b->height() - c->height()) < 12);
        QCOMPARE(b->width(), c->width());
        QVERIFY(a->height() > b->height() + c->height() - 2);
        tab->step(1);
        QCOMPARE(w->current(), a);
        tab->step(-1);
        QCOMPARE(w->current(), c);
        tab->setCurrent(b);
        QPointer<TerminalView> gone = b;
        action(w, u"Close"_s)->trigger();
        QTRY_VERIFY(!gone);
        QCOMPARE(tab->views(), (QList<TerminalView *>{a, c}));
        QTRY_VERIFY(qAbs(c->height() - a->height()) < 3);           // it got the room
        TerminalView *d = w->splitPane(Qt::Vertical);
        QCOMPARE(tab->views().size(), 3);
        action(w, u"New Tab"_s)->trigger();
        QCOMPARE(w->tabCount(), 2);
        QVERIFY(w->currentTab() != tab);
        action(w, u"Close"_s)->trigger();                           // the only terminal: the tab goes
        QTRY_COMPARE(w->tabCount(), 1);
        QCOMPARE(w->currentTab(), tab);
        Q_UNUSED(d)
        while (tab->views().size() > 1) action(w, u"Close"_s)->trigger();
        QVERIFY(w->isVisible());
        action(w, u"Close"_s)->trigger();
        QTRY_VERIFY(!w);
    }
    void optionSelectsARectangle()
    {
        QPointer<TerminalWindow> w = TerminalWindow::open(m_dir.path(), {u"/bin/sh"_s, u"-c"_s, u"printf 'abcdef\\nghijkl\\nmnopqr\\n'; exec sleep 60"_s});
        if (!w->current() || !w->current()->isValid()) QSKIP("no konsolepart");
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QWidget *d = nullptr;
        for (QWidget *c : w->current()->findChildren<QWidget *>())
            if (QByteArrayView(c->metaObject()->className()) == "Konsole::TerminalDisplay") d = c;
        QVERIFY(d);
        const QFontMetrics fm(d->font());
        const qreal cw = fm.horizontalAdvance(u'M'), ch = fm.height();
        const auto at = [&](qreal column, int row) { return QPoint(int(Profile::kMargin + column * cw), int(Profile::kMargin + (row + 0.5) * ch)); };
        const auto drag = [&](Qt::KeyboardModifiers mods) {
            QGuiApplication::clipboard()->clear();
            QTest::mousePress(d, Qt::LeftButton, mods, at(1.1, 0));
            for (qreal t : {0.3, 0.6, 1.0}) {
                QMouseEvent move(QEvent::MouseMove, at(1.1 + 2 * t, qRound(2 * t)), d->mapToGlobal(at(1.1 + 2 * t, qRound(2 * t))), Qt::NoButton, Qt::LeftButton, mods);
                QCoreApplication::sendEvent(d, &move);
            }
            QTest::mouseRelease(d, Qt::LeftButton, mods, at(3.1, 2));
            w->current()->copyClipboard();
            return QGuiApplication::clipboard()->text().simplified();
        };
        QTRY_COMPARE_WITH_TIMEOUT(drag(Qt::AltModifier), u"bcd hij nop"_s, 8000);
        QCOMPARE(drag(Qt::NoModifier), u"bcdef ghijkl mno"_s);
        w->close();
    }
    void shellEndsInOnePane()
    {
        QPointer<TerminalWindow> w = TerminalWindow::open(m_dir.path(), {u"/bin/sh"_s, u"-c"_s, u"sleep 1"_s});
        if (!w->current() || !w->current()->isValid()) QSKIP("no konsolepart");
        QPointer<TerminalView> a = w->current();
        TerminalView *b = w->splitPane(Qt::Horizontal);
        QTRY_VERIFY_WITH_TIMEOUT(!a, 8000);
        QVERIFY(w && w->isVisible());
        QCOMPARE(w->currentTab()->views(), QList<TerminalView *>{b});
        w->close();
    }
    // A terminal is asked for its title, folder and look at any moment, also in the one between its shell's end and its own:
    // Konsole's part then calls a session that is gone (a crash on 27 December, from the timer that refreshes the title)
    void askedAfterTheShellEnded()
    {
        QPointer<TerminalWindow> w = TerminalWindow::open(m_dir.path(), {u"/bin/sh"_s, u"-c"_s, kBusy});
        if (!w->current() || !w->current()->isValid()) QSKIP("no konsolepart");
        const auto ask = [](TerminalView *v) {
            if (!v) return;
            QVERIFY(!v->currentDir().isEmpty());
            QMetaObject::invokeMethod(v, "refresh");
            v->applyProfile();
            v->clear();
            v->zoomIn();
            v->copyClipboard();
            v->tabTitle();
        };
        for (int round = 0; round < 6; ++round) {
            QPointer<TerminalView> v = w->newTab(m_dir.path(), {u"/bin/sh"_s, u"-c"_s, kBusy});
            QVERIFY(v);
            QTRY_VERIFY(v->shellPid() > 0);
            QTest::qWait(150);
            ::kill(v->shellPid(), SIGTERM);
            // every single step of the event loop, without the deferred deletions qWait would do in between
            for (QElapsedTimer t = started(); v && t.elapsed() < 1500;) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
                ask(v);
            }
            QTRY_VERIFY_WITH_TIMEOUT(!v, 5000);
        }
        QVERIFY(w);
        w->close();
        QTRY_VERIFY(!w);
    }
    void closedHardWhileOutputRuns()
    {
        for (int round = 0; round < 3; ++round) {
            QPointer<TerminalWindow> w = TerminalWindow::open(m_dir.path(), {u"/bin/sh"_s, u"-c"_s, kBusy});
            if (!w->current() || !w->current()->isValid()) QSKIP("no konsolepart");
            QList<int> shells;
            for (int i = 0; i < 6; ++i) {
                TerminalView *v = i % 2 ? w->splitPane(i % 4 == 1 ? Qt::Horizontal : Qt::Vertical) : w->newTab(m_dir.path(), {u"/bin/sh"_s, u"-c"_s, kBusy});
                QTRY_VERIFY(v->shellPid() > 0);
                shells << v->shellPid();
            }
            QTest::qWait(60 * round);
            // Cmd+W, again and again, some with their shell killed in the same moment; the last ones go with the window
            for (int i = 0; i < 5; ++i) {
                if (i % 2) ::kill(w->current()->shellPid(), i == 1 ? SIGTERM : SIGKILL);
                action(w, u"Close"_s)->trigger();
                if (i % 3 == 0) QCoreApplication::processEvents();
            }
            w->close();
            QTRY_VERIFY(!w);
            for (const int pid : std::as_const(shells)) QTRY_VERIFY2(::kill(pid, 0) != 0 || zombie(pid), qPrintable(QString::number(pid)));
        }
        QTest::qWait(1200);   // a refresh later nothing asks for them any more
    }
    void profileOfOnePane()
    {
        QPointer<TerminalWindow> w = TerminalWindow::open(m_dir.path(), {u"/bin/sh"_s}, u"Novel"_s);
        if (!w->current() || !w->current()->isValid()) QSKIP("no konsolepart");
        QCOMPARE(w->palette().color(QPalette::Window), QColor(0xdf, 0xdb, 0xc3));
        TerminalView *a = w->current();
        TerminalView *b = w->splitPane(Qt::Horizontal);
        QCOMPARE(b->profileName(), u"Novel"_s);                     // like the one it came from
        b->setProfile(u"Pro"_s);
        QCOMPARE(a->profileName(), u"Novel"_s);
        w->close();
    }
    void settings()
    {
        SettingsWindow s;
        s.show();
        auto *list = s.findChild<QListWidget *>(u"profiles"_s);
        QCOMPARE(list->count(), 9);
        list->setCurrentRow(2);                                     // Homebrew
        s.findChild<QAbstractButton *>(u"add"_s)->click();
        QCOMPARE(list->count(), 10);
        QCOMPARE(list->currentItem()->text(), u"Homebrew copy"_s);
        s.findChild<QSpinBox *>(u"size"_s)->setValue(18);
        QCOMPARE(Profile::instance()->profile(u"Homebrew copy"_s).size, 18);
        QCOMPARE(Profile::instance()->profile(u"Homebrew"_s).size, 11);
        list->currentItem()->setText(u"Night"_s);
        QCOMPARE(list->currentItem()->text(), u"Night"_s);
        s.findChild<QAbstractButton *>(u"default"_s)->click();
        QCOMPARE(Profile::instance()->defaultName(), u"Night"_s);
        s.findChild<QAbstractButton *>(u"remove"_s)->click();
        QCOMPARE(list->count(), 9);
        QCOMPARE(Profile::instance()->defaultName(), u"Basic"_s);
    }
};

QTEST_MAIN(TerminalTest)
#include "tst_terminal.moc"
