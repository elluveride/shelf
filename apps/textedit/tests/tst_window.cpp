// The window: closing never loses text without asking, find and replace, formats, locked documents, one window per file.
#include "alert.h"
#include "app.h"
#include "bars.h"
#include "document.h"
#include "editor.h"
#include "editorwindow.h"

#include <QAction>
#include <QClipboard>
#include <QFileDialog>
#include <QLineEdit>
#include <QMimeData>
#include <QPointer>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QtTest>

#include <sys/stat.h>

using namespace Qt::StringLiterals;
using shelfui::Alert;

class TestWindow : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/textedit-XXXXXX"_s};
    std::unique_ptr<App> m_app;
    int m_n = 0;

    QString file(const QByteArray &bytes, const QString &name = u"note.txt"_s)
    {
        const QString d = m_dir.path() + u'/' + QString::number(++m_n);
        QDir().mkpath(d);
        QFile f(d + u'/' + name);
        if (f.open(QIODevice::WriteOnly)) f.write(bytes);
        return f.fileName();
    }
    static QByteArray get(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<unreadable>"); }
    static Alert *alert()
    {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *a = qobject_cast<Alert *>(w); a && a->isVisible()) return a;
        return nullptr;
    }
    static QAction *action(EditorWindow *w, const QString &text)
    {
        for (QAction *a : w->findChildren<QAction *>()) if (a->text() == text) return a;
        return nullptr;
    }
    static void type(EditorWindow *w, const QString &t) { QTest::keyClicks(w->editor()->area(), t); }
    EditorWindow *open(const QString &path)
    {
        m_app->openPath(path);
        for (EditorWindow *w : m_app->windows()) if (w->document()->path() == path) return w;
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.path() + u"/state"_s));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_dir.path() + u"/config"_s));
        m_app = std::make_unique<App>();
    }
    void cleanup()
    {
        for (EditorWindow *w : m_app->windows()) { w->document()->text()->setModified(false); w->close(); }
        if (Alert *a = alert()) a->choose(u"cancel"_s);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(m_app->windows().size(), 0);
        Document::setAutosaveInPlace(true);
    }

    void lookingNeverWrites_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("plain") << u"a.txt"_s << QByteArray("a\r\nb\rc\n");
        QTest::newRow("rich") << u"a.rtf"_s << QByteArray("{\\rtf1\\ansi {\\b Bold} text}");
    }
    void lookingNeverWrites()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, bytes);
        const QString p = file(bytes, name);
        struct stat before, after;
        QVERIFY(::stat(QFile::encodeName(p).constData(), &before) == 0);
        QPointer<EditorWindow> w = open(p);
        QVERIFY(!w->document()->edited());
        QVERIFY(!w->document()->text()->isUndoAvailable());
        w->document()->autosave();
        w->close();
        QTRY_COMPARE(m_app->windows().size(), 0);
        QCOMPARE(get(p), bytes);
        QVERIFY(::stat(QFile::encodeName(p).constData(), &after) == 0);
        QCOMPARE(after.st_ino, before.st_ino);
        QCOMPARE(after.st_mtim.tv_nsec, before.st_mtim.tv_nsec);
    }
    void emptyWindowJustCloses()
    {
        QPointer<EditorWindow> w = m_app->newWindow();
        w->close();
        QVERIFY(!alert());
        QCOMPARE(m_app->windows().size(), 0);
    }
    void untitledAsks()
    {
        QPointer<EditorWindow> w = m_app->newWindow();
        type(w, u"hello"_s);
        QVERIFY(w->windowTitle().endsWith(u"Edited"_s));
        w->close();
        QVERIFY(alert());
        QVERIFY(alert()->title().contains(u"keep this new document"_s));
        alert()->choose(u"cancel"_s);
        QVERIFY(w && w->isVisible());
        QCOMPARE(w->document()->text()->toPlainText(), u"hello"_s);
        w->close();                      // Escape is Cancel
        QTest::keyClick(alert(), Qt::Key_Escape);
        QVERIFY(w && w->isVisible());
        w->close();
        alert()->choose(u"delete"_s);
        QTRY_COMPARE(m_app->windows().size(), 0);
        QVERIFY(Document::recoverable().isEmpty());
    }
    void namedSavesOnClose()
    {
        const QString p = file("one\n");
        QPointer<EditorWindow> w = open(p);
        QVERIFY(w);
        QTest::keyClick(w->editor()->area(), Qt::Key_End, Qt::ControlModifier);
        type(w, u"two"_s);
        w->close();
        QVERIFY(!alert());
        QTRY_COMPARE(m_app->windows().size(), 0);
        QCOMPARE(get(p), QByteArray("one\ntwo"));
    }
    void failedSaveKeepsTheWindow()
    {
        const QString p = file("one\n");
        QPointer<EditorWindow> w = open(p);
        type(w, u"x"_s);
        QVERIFY(::chmod(QFile::encodeName(p).constData(), 0444) == 0);
        w->close();
        QVERIFY(alert());
        QVERIFY(alert()->title().contains(u"could not be saved"_s));
        alert()->choose(u"cancel"_s);
        QVERIFY(w && w->isVisible());
        QCOMPARE(get(p), QByteArray("one\n"));
        ::chmod(QFile::encodeName(p).constData(), 0644);
        w->save();
        QCOMPARE(get(p), QByteArray("xone\n"));
    }
    void askToKeepChanges()
    {
        Document::setAutosaveInPlace(false);
        const QString p = file("one\n");
        QPointer<EditorWindow> w = open(p);
        type(w, u"x"_s);
        w->close();
        QVERIFY(alert());
        QVERIFY(alert()->title().contains(u"save the changes"_s));
        alert()->choose(u"save"_s);
        QTRY_COMPARE(m_app->windows().size(), 0);
        QCOMPARE(get(p), QByteArray("xone\n"));
        w = open(p);
        type(w, u"y"_s);
        w->close();
        alert()->choose(u"delete"_s);
        QTRY_COMPARE(m_app->windows().size(), 0);
        QCOMPARE(get(p), QByteArray("xone\n"));
    }
    void conflictSheet()
    {
        const QString p = file("one\n");
        QPointer<EditorWindow> w = open(p);
        type(w, u"mine "_s);
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("theirs\n");
        f.close();
        w->close();
        QVERIFY(alert());
        QVERIFY(alert()->info().contains(u"another application"_s));
        alert()->choose(u"revert"_s);
        QTRY_COMPARE(w->document()->text()->toPlainText(), u"theirs\n"_s);
        QVERIFY(w->isVisible());
        QCOMPARE(get(p), QByteArray("theirs\n"));
        QCOMPARE(w->editor()->cursor().position(), 5);
        type(w, u"!"_s);                 // the editor follows the reloaded document
        w->save();
        QCOMPARE(get(p), QByteArray("their!s\n"));
    }
    void lockedDocument()
    {
        const QString p = file("keep\n");
        ::chmod(QFile::encodeName(p).constData(), 0444);
        EditorWindow *w = open(p);
        QVERIFY(w->windowTitle().endsWith(u"Locked"_s));
        type(w, u"x"_s);
        QCOMPARE(w->document()->text()->toPlainText(), u"keep\n"_s);
        QVERIFY(alert());
        alert()->choose(u"duplicate"_s);
        QCOMPARE(m_app->windows().size(), 2);
        EditorWindow *copy = m_app->windows().last();
        QCOMPARE(copy->document()->name(), u"note copy.txt"_s);
        type(copy, u"x"_s);
        QCOMPARE(copy->document()->text()->toPlainText(), u"xkeep\n"_s);
        QVERIFY(copy->document()->path().isEmpty());
        QCOMPARE(get(p), QByteArray("keep\n"));
    }
    void oneWindowPerFile()
    {
        const QString p = file("a"), l = p + u".link"_s;
        QVERIFY(QFile::link(p, l));
        EditorWindow *blank = m_app->newWindow();
        QVERIFY(m_app->openPath(p));
        QCOMPARE(m_app->windows(), QList<EditorWindow *>{blank});   // it took the untouched window
        QVERIFY(m_app->openPath(l));
        QCOMPARE(m_app->windows().size(), 1);
        QCOMPARE(m_app->recent().first(), p);
        m_app->clearRecent();
        QVERIFY(m_app->recent().isEmpty());
        QVERIFY(!m_app->openPath(p + u".gone"_s));
        QVERIFY(alert());
        alert()->choose(u"ok"_s);
    }
    void findAndReplace()
    {
        const QString p = file("cat Cat concat\r\ncat\r\n");
        EditorWindow *w = open(p);
        action(w, u"Find and Replace\u2026"_s)->trigger();
        FindBar *bar = w->findBar();
        QVERIFY(bar->isVisible());
        auto *field = bar->findChild<QLineEdit *>(u"find"_s);
        QTest::keyClicks(field, u"cat"_s);
        QCOMPARE(w->editor()->cursor().selectedText(), u"cat"_s);
        QCOMPARE(w->editor()->cursor().selectionStart(), 0);
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(w->editor()->cursor().selectedText(), u"Cat"_s);
        QTest::keyClick(field, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClick(field, Qt::Key_Return, Qt::ShiftModifier);     // backwards around the start
        QCOMPARE(w->editor()->cursor().blockNumber(), 1);
        QCOMPARE(w->editor()->plain()->extraSelections().size(), 4);
        auto *with = bar->findChild<QLineEdit *>(u"replace"_s);
        QTest::keyClicks(with, u"catcat"_s);                         // contains what it replaces: must end
        bar->findChild<QAbstractButton *>(u"replaceAll"_s)->click();
        QCOMPARE(w->document()->text()->toPlainText(), u"catcat catcat concatcat\ncatcat\n"_s);
        w->editor()->undo();                                        // in one step
        QCOMPARE(w->document()->text()->toPlainText(), u"cat Cat concat\ncat\n"_s);
        QTest::keyClick(field, Qt::Key_Escape);
        QVERIFY(!bar->isVisible());
        w->save();
        QCOMPARE(get(p), QByteArray("cat Cat concat\r\ncat\r\n"));
    }
    void richFormatting()
    {
        EditorWindow *w = m_app->newWindow();
        QVERIFY(w->editor()->rich());
        type(w, u"plain "_s);
        action(w, u"Bold"_s)->trigger();
        type(w, u"bold"_s);
        w->editor()->selectAll();
        action(w, u"Bigger"_s)->trigger();
        const QString p = m_dir.path() + u"/made.rtf"_s;
        QCOMPARE(w->document()->saveAs(p, {}), Document::Saved::Ok);
        const QByteArray rtf = get(p);
        QVERIFY2(rtf.contains("\\fs26 plain ") && rtf.contains("\\fs26\\b bold"), rtf.constData());
        QVERIFY(!w->windowTitle().contains(u"Edited"_s));
    }
    void pastedWebPageLosesPicturesAtOnce()
    {
        EditorWindow *w = m_app->newWindow();
        auto *m = new QMimeData;
        m->setHtml(u"<table><tr><td>one</td><td>two</td></tr></table><p><b>bold</b> <img src='x.png'> end</p>"_s);
        m->setText(u"fallback"_s);
        QGuiApplication::clipboard()->setMimeData(m);
        w->editor()->paste();
        QTextDocument *d = w->document()->text();
        QVERIFY2(d->toPlainText().contains(u"bold"_s) && d->toPlainText().contains(u"two"_s), qPrintable(d->toPlainText()));
        QVERIFY(!d->toPlainText().contains(QChar(0xFFFC)));
        QVERIFY(d->rootFrame()->childFrames().isEmpty());
        QCOMPARE(w->document()->saveAs(m_dir.path() + u"/pasted.rtf"_s, {}), Document::Saved::Ok);
    }
    void makePlainLeavesTheOriginal()
    {
        const QByteArray rtf = "{\\rtf1\\ansi {\\b Bold} text}";
        const QString p = file(rtf, u"letter.rtf"_s);
        EditorWindow *w = open(p);
        QVERIFY(w->editor()->rich());
        action(w, u"Make Plain Text"_s)->trigger();
        QVERIFY(alert());
        alert()->choose(u"ok"_s);
        QVERIFY(w->editor()->plain());
        QCOMPARE(w->document()->name(), u"letter.txt"_s);
        QVERIFY(w->document()->path().isEmpty());
        QCOMPARE(w->document()->text()->toPlainText(), u"Bold text"_s);
        QCOMPARE(get(p), rtf);
    }
    void shiftReturnIsANewLine()
    {
        const QString p = file("");
        EditorWindow *w = open(p);
        type(w, u"a"_s);
        QTest::keyClick(w->editor()->area(), Qt::Key_Return, Qt::ShiftModifier);
        type(w, u"b"_s);
        w->save();
        QCOMPARE(get(p), QByteArray("a\nb"));
    }
    void restoredAfterACrash()
    {
        {
            Document d(Document::Kind::Plain);
            QTextCursor(d.text()).insertText(u"left behind"_s);
            d.text()->setModified(true);
            d.autosave();
        }
        m_app->restore();
        QCOMPARE(m_app->windows().size(), 1);
        EditorWindow *w = m_app->windows().first();
        QCOMPARE(w->document()->text()->toPlainText(), u"left behind"_s);
        QVERIFY(w->windowTitle().contains(u"Edited"_s));
        w->close();
        QVERIFY(alert());
        alert()->choose(u"delete"_s);
        QTRY_COMPARE(m_app->windows().size(), 0);
        QVERIFY(Document::recoverable().isEmpty());
    }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
