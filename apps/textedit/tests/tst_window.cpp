// The window: closing never loses text without asking, find and replace, formats, locked documents, one window per file.
#include "alert.h"
#include "app.h"
#include "bars.h"
#include "document.h"
#include "documenttitle.h"
#include "ruler.h"
#include "editor.h"
#include "editorwindow.h"
#include "printsheet.h"
#include "rtf.h"
#include "theme.h"

#include <QSpinBox>
#include <QTextTable>
#include <QTextList>
#include <QTextFrame>
#include <QTimer>
#include <QAction>
#include <QClipboard>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QShortcut>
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
        for (EditorWindow *w : m_app->windows()) { for (Document *d : w->documents()) d->text()->setModified(false); w->close(); }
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
    void pageTurnsWithTheTheme()
    {
        // both ways and more than once: the page itself, not only the palette that was asked for
        using namespace shelfui;
        const bool was = theme().dark;
        Editor e;
        e.resize(300, 200);
        e.show();
        QVERIFY(QTest::qWaitForWindowExposed(&e));
        for (const bool dark : {true, false, true, false}) {
            setDarkTheme(dark);
            e.applyTheme();
            QCoreApplication::processEvents();
            const QColor page = e.grab().toImage().pixelColor(150, 150);
            QVERIFY2((page.lightness() < 128) == dark, qPrintable(u"%1 %2"_s.arg(dark).arg(page.name())));
        }
        setDarkTheme(was);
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
        QVERIFY(alert());
        QCOMPARE(alert()->findChildren<QShortcut *>().size(), 2);   // Cmd+D: Don't Save
        Q_EMIT alert()->findChild<QShortcut *>()->activated();      // (offscreen has no active window to press it in)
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
        QCOMPARE(d->rootFrame()->childFrames().size(), 1);   // the table stays one
        QCOMPARE(w->document()->saveAs(m_dir.path() + u"/pasted.rtf"_s, {}), Document::Saved::Ok);
    }
    void listsFromTheBar()
    {
        EditorWindow *w = m_app->newWindow();
        RichEdit *r = w->editor()->rich();
        auto *bar = w->findChild<FormatBar *>();
        Q_EMIT bar->changeList(4);   // 1.
        type(w, u"one"_s);
        QTest::keyClick(r, Qt::Key_Return);
        QTest::keyClick(r, Qt::Key_Tab);
        type(w, u"inside"_s);
        QTest::keyClick(r, Qt::Key_Return);
        QTest::keyClick(r, Qt::Key_Backtab);
        type(w, u"two"_s);
        QTest::keyClick(r, Qt::Key_Return);
        QTest::keyClick(r, Qt::Key_Return);   // an empty item: the list ends
        type(w, u"text"_s);
        QTextDocument *d = w->document()->text();
        QCOMPARE(Rtf::plainText(d).replace(QChar(0x2029), u'\n'), u"1. one\n\t1. inside\n2. two\ntext"_s);
        const QString p = m_dir.path() + u"/list.rtf"_s;
        QCOMPARE(w->document()->saveAs(p, {}), Document::Saved::Ok);
        Document again(Document::Kind::Rich);
        QString error;
        QVERIFY(again.open(p, &error) && again.lost().isEmpty());
        QCOMPARE(Rtf::outline(again.text()), Rtf::outline(d));
        w->editor()->selectAll();
        Q_EMIT bar->changeList(0);
        QCOMPARE(Rtf::plainText(d).replace(QChar(0x2029), u'\n'), u"one\ninside\ntwo\ntext"_s);
        QCOMPARE(d->firstBlock().blockFormat().leftMargin(), 0.0);
        w->editor()->undo();
        QVERIFY(Rtf::plainText(d).startsWith(u"1. one"_s));
    }
    void tablesFromTheMenu()
    {
        EditorWindow *w = m_app->newWindow();
        RichEdit *r = w->editor()->rich();
        QVERIFY(!action(w, u"Add Row Below"_s)->isEnabled());
        QTimer::singleShot(0, this, [] {
            QWidget *d = QApplication::activeModalWidget();
            QVERIFY(d);
            d->findChild<QSpinBox *>(u"tableColumns"_s)->setValue(3);
            static_cast<QDialog *>(d)->accept();
        });
        action(w, u"Insert Table\u2026"_s)->trigger();
        QTextTable *t = r->textCursor().currentTable();
        QVERIFY(t && t->rows() == 2 && t->columns() == 3);
        for (const QString &s : {u"a"_s, u"b"_s, u"c"_s, u"d"_s, u"e"_s, u"f"_s, u"g"_s}) {
            type(w, s);
            QTest::keyClick(r, Qt::Key_Tab);      // in the last cell it makes a row
        }
        QCOMPARE(t->rows(), 3);
        QCOMPARE(t->cellAt(2, 0).firstCursorPosition().block().text(), u"g"_s);
        QVERIFY(!r->textCursor().charFormat().hasProperty(Rtf::CellWords));
        QCOMPARE(t->cellAt(0, 0).firstCursorPosition().block().begin().fragment().charFormat().fontFamilies().toStringList(), QStringList{u"Helvetica"_s});
        action(w, u"Add Column After"_s)->trigger();
        QCOMPARE(t->columns(), 4);
        QTextCursor c = t->cellAt(0, 0).firstCursorPosition();
        c.setPosition(t->cellAt(0, 1).lastPosition(), QTextCursor::KeepAnchor);
        r->setTextCursor(c);
        action(w, u"Merge Cells"_s)->trigger();
        QCOMPARE(t->cellAt(0, 0).columnSpan(), 2);
        const QString p = m_dir.path() + u"/grid.rtf"_s;
        QCOMPARE(w->document()->saveAs(p, {}), Document::Saved::Ok);
        QVERIFY2(get(p).count("\\clbrdrt\\brdrs") == 11, get(p).constData());      // new cells have the lines of the old ones
        QVERIFY(!get(p).contains("\\cb"));
        Document again(Document::Kind::Rich);
        QString error;
        QVERIFY(again.open(p, &error) && again.lost().isEmpty());
        QCOMPARE(Rtf::outline(again.text()), Rtf::outline(w->document()->text()));
        r->setTextCursor(t->cellAt(0, 0).firstCursorPosition());
        action(w, u"Split Cell"_s)->trigger();
        QCOMPARE(t->cellAt(0, 0).columnSpan(), 1);
        QCOMPARE(w->document()->save(), Document::Saved::Ok);
        action(w, u"Delete Row"_s)->trigger();
        QCOMPARE(t->rows(), 2);
        action(w, u"Delete Column"_s)->trigger();
        QCOMPARE(t->columns(), 3);
        action(w, u"Delete Table"_s)->trigger();
        QVERIFY(w->document()->text()->rootFrame()->childFrames().isEmpty());
        w->editor()->undo();
        QCOMPARE(w->document()->text()->rootFrame()->childFrames().size(), 1);
        QCOMPARE(w->document()->save(), Document::Saved::Ok);
    }
    void rulerAndTypeface()
    {
        EditorWindow *w = m_app->newWindow();
        type(w, u"text"_s);
        auto *ruler = w->findChild<Ruler *>();
        QVERIFY(ruler->isVisible());
        QTest::qWait(20);
        const auto drag = [&](QPoint from, QPoint to) {
            QTest::mousePress(ruler, Qt::LeftButton, {}, from);
            QTest::mouseMove(ruler, to);
            QTest::mouseRelease(ruler, Qt::LeftButton, {}, to);
        };
        drag({5, 12}, {5 + 36, 12});              // the left indent, and the first line with it
        QTextBlockFormat f = w->document()->text()->firstBlock().blockFormat();
        QVERIFY2(qAbs(f.leftMargin() - 36) < 3 && f.textIndent() == 0, qPrintable(QString::number(f.leftMargin())));
        drag({5 + int(f.leftMargin()), 3}, {5, 3});
        f = w->document()->text()->firstBlock().blockFormat();
        QCOMPARE(f.textIndent(), -f.leftMargin());
        QVERIFY(f.tabPositions().isEmpty());
        drag({5 + 108 + 2, 10}, {5 + 108 + 2, 80});   // a tab stop, off the ruler
        f = w->document()->text()->firstBlock().blockFormat();
        QCOMPARE(f.tabPositions().size(), 11);
        const QByteArray before = Rtf::write(w->document()->text(), 1);
        drag({300, 25}, {320, 25});               // among the numbers: nothing
        QCOMPARE(Rtf::write(w->document()->text(), 1), before);
        QVERIFY(before.contains("\\tx720\\tx1440\\tx2880"));
        action(w, u"Hide Ruler"_s)->trigger();
        QVERIFY(!ruler->isVisible());
        QVERIFY(!m_app->newWindow()->findChild<Ruler *>()->isVisible());
        action(w, u"Show Ruler"_s)->trigger();
        QVERIFY(ruler->isVisible());

        const auto faces = FormatBar::faces(u"No such font"_s);
        QCOMPARE(faces.size(), 4);
        w->editor()->selectAll();
        QTextCharFormat light;
        light.setFontWeight(300);
        Q_EMIT w->findChild<FormatBar *>()->changeText(light);
        QVERIFY(Rtf::write(w->document()->text(), 1).contains("Helvetica-Light;"));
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

    // ---- tabs
    void tabsKeepTheirText()
    {
        EditorWindow *w = m_app->newWindow();
        QVERIFY(w->findChild<QWidget *>(u"tabRow"_s)->isHidden());
        type(w, u"one"_s);
        action(w, u"New Tab"_s)->trigger();
        QCOMPARE(w->tabCount(), 2);
        QCOMPARE(m_app->windows().size(), 1);
        QVERIFY(!w->findChild<QWidget *>(u"tabRow"_s)->isHidden());
        type(w, u"two"_s);
        QCOMPARE(w->document()->text()->toPlainText(), u"two"_s);
        action(w, u"Show Previous Tab"_s)->trigger();
        QCOMPARE(w->document()->text()->toPlainText(), u"one"_s);
        w->editor()->undo();
        QVERIFY(w->document()->text()->toPlainText() != u"one"_s);
        action(w, u"Show Next Tab"_s)->trigger();
        QCOMPARE(w->document()->text()->toPlainText(), u"two"_s);
        for (Document *d : w->documents()) d->text()->setModified(false);
    }
    void closingATabAsksAboutThatText()
    {
        EditorWindow *w = m_app->newWindow();
        type(w, u"keep"_s);
        w->addTab(new Document(Document::Kind::Plain));
        type(w, u"draft"_s);
        w->closeTab(1);
        QVERIFY(alert());
        QCOMPARE(w->tabCount(), 2);
        alert()->choose(u"cancel"_s);
        QCOMPARE(w->tabCount(), 2);
        w->setCurrentTab(0);
        w->closeTab(1);                       // the one behind comes to the front with its question
        QCOMPARE(w->currentTab(), 1);
        alert()->choose(u"delete"_s);
        QCOMPARE(w->tabCount(), 1);
        QCOMPARE(w->document()->text()->toPlainText(), u"keep"_s);
        // the deleted draft is gone for good, not a "recovered" one at the next start
        for (const QString &id : Document::recoverable()) {
            const std::unique_ptr<Document> d(Document::recover(id));
            QVERIFY(d->text()->toPlainText() != u"draft"_s);
        }
        w->document()->text()->setModified(false);
    }
    void closingTheWindowAsksForEveryTab()
    {
        const QString path = file("disk");
        EditorWindow *w = open(path);
        type(w, u"named "_s);
        for (const QString &t : {u"first"_s, u"second"_s}) {
            w->addTab(new Document(Document::Kind::Plain));
            type(w, t);
        }
        w->close();
        QTRY_VERIFY(alert());
        QCOMPARE(w->document()->text()->toPlainText(), u"first"_s);
        alert()->choose(u"delete"_s);
        QTRY_VERIFY(alert() && w->document()->text()->toPlainText() == u"second"_s);
        alert()->choose(u"cancel"_s);         // now nothing goes, not even the first
        QTest::qWait(50);
        QCOMPARE(w->tabCount(), 3);
        QCOMPARE(w->documents().at(1)->text()->toPlainText(), u"first"_s);
        QCOMPARE(get(path), QByteArray("named disk"));
        w->close();
        QTRY_VERIFY(alert());
        alert()->choose(u"delete"_s);
        QTRY_VERIFY(alert());
        alert()->choose(u"delete"_s);
        QTRY_COMPARE(m_app->windows().size(), 0);
    }
    void backgroundTabConflictComesForward()
    {
        const QString path = file("one");
        EditorWindow *w = open(path);
        type(w, u"mine "_s);
        w->document()->autosave();
        type(w, u"more "_s);
        w->addTab(new Document(Document::Kind::Plain));   // leaving the tab saves it
        QCOMPARE(get(path), QByteArray("mine more one"));
        QCOMPARE(w->currentTab(), 1);
        QTextCursor(w->documents().at(0)->text()).insertText(u"again "_s);
        QTest::qWait(20);
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("other program"); }
        QTRY_VERIFY(alert());
        QCOMPARE(w->currentTab(), 0);
        const int before = w->currentTab();
        w->setCurrentTab(1);                  // not while the question is open
        QCOMPARE(w->currentTab(), before);
        alert()->choose(u"cancel"_s);
        QCOMPARE(get(path), QByteArray("other program"));
        for (Document *d : w->documents()) d->text()->setModified(false);
    }
    // Leaving a tab saves it. When that save has a question, the answer must reach that text and not the tab one was going to:
    // "Save as UTF-8" once rewrote the other document, and "Revert" would have thrown its changes away.
    void aQuestionOnTheWayOutStaysWithItsTab_data()
    {
        QTest::addColumn<int>("way");
        QTest::newRow("another tab") << 0;
        QTest::newRow("a new tab") << 1;
        QTest::newRow("closing the other tab") << 2;
    }
    void aQuestionOnTheWayOutStaysWithItsTab()
    {
        QFETCH(int, way);
        const QByteArray other = "na\xefve\n";
        const QString a = file("caf\xe9\n"), b = file(other, u"other.txt"_s);
        EditorWindow *w = open(a);
        auto *second = new Document(Document::Kind::Plain);
        QString error;
        QVERIFY(second->open(b, &error));
        w->addTab(second, false);
        QTextCursor(w->document()->text()).insertText(u"\u4f60 "_s);   // not in Latin-1
        if (way == 0) w->setCurrentTab(1);
        else if (way == 1) w->addTab(new Document(Document::Kind::Plain));
        else { QTextCursor(second->text()).insertText(u"x"_s); w->closeTab(1); }
        QVERIFY(alert());
        QVERIFY2(alert()->title().contains(u"note.txt"_s), qPrintable(alert()->title()));
        QCOMPARE(w->currentTab(), 0);
        QCOMPARE(w->tabCount(), way == 1 ? 3 : 2);
        alert()->choose(u"utf8"_s);
        QCOMPARE(get(a), QByteArray("\xe4\xbd\xa0 caf\xc3\xa9\n"));
        QCOMPARE(get(b), other);
        QVERIFY(!alert());
        w->setCurrentTab(1);
        QCOMPARE(w->currentTab(), 1);
        for (Document *d : w->documents()) d->text()->setModified(false);
    }
    void tabsMoveBetweenWindows()
    {
        const QString path = file("file text");
        EditorWindow *w = open(path);
        EditorWindow *x = m_app->newWindow();
        type(x, u"untitled"_s);
        action(w, u"Merge All Windows"_s)->trigger();
        QTRY_COMPARE(m_app->windows().size(), 1);
        QCOMPARE(w->tabCount(), 2);
        QCOMPARE(w->documents().at(1)->text()->toPlainText(), u"untitled"_s);
        m_app->openPath(path);                // brings its tab forward, no second copy
        QCOMPARE(w->tabCount(), 2);
        QCOMPARE(w->currentTab(), 0);
        w->setCurrentTab(1);
        action(w, u"Move Tab to New Window"_s)->trigger();
        QCOMPARE(m_app->windows().size(), 2);
        QCOMPARE(w->tabCount(), 1);
        EditorWindow *y = m_app->windows().last();
        QCOMPARE(y->document()->text()->toPlainText(), u"untitled"_s);
        type(y, u"!"_s);
        QVERIFY(y->document()->text()->toPlainText().contains(u'!'));
        QVERIFY(!w->document()->edited());
        y->document()->text()->setModified(false);
    }

    // ---- pictures
    void pastedPictureIsSaved()
    {
        const QString path = file("{\\rtf1\\ansi Before after}", u"p.rtf"_s);
        EditorWindow *w = open(path);
        QImage img(40, 30, QImage::Format_RGB32);
        img.fill(Qt::darkGreen);
        QApplication::clipboard()->setImage(img);
        QTextCursor c(w->document()->text());
        c.setPosition(7);
        w->editor()->setCursor(c);
        action(w, u"Paste"_s)->trigger();
        type(w, u"x"_s);                      // typing goes on as text
        QCOMPARE(Rtf::pictures(w->document()->text()).size(), 1);
        QVERIFY(w->document()->text()->toRawText().contains(u"\uFFFCx"_s));
        QCOMPARE(w->document()->save(), Document::Saved::Ok);
        Document again(Document::Kind::Rich);
        QString error;
        QVERIFY(again.open(path, &error));
        QCOMPARE(Rtf::pictures(again.text()), Rtf::pictures(w->document()->text()));
        QVERIFY(again.lost().isEmpty());
        const QImage back = again.text()->resource(QTextDocument::ImageResource, QUrl(Rtf::pictures(again.text()).first())).value<QImage>();
        QCOMPARE(back.convertToFormat(QImage::Format_RGB32), img);
    }

    // ---- printing: fakes stand in for lp and lpstat, no printer is ever reached
    void printSheet()
    {
        const QString tools = m_dir.path() + u"/tools"_s;
        QDir().mkpath(tools);
        const auto tool = [&](const QString &name, const QByteArray &body) {
            QFile f(tools + u'/' + name);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("#!/bin/sh\n" + body);
            f.close();
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        const QByteArray out = QFile::encodeName(m_dir.path());
        tool(u"lpstat"_s, "[ \"$1\" = -e ] && printf 'Office_Laser\\nPhoto\\n' || echo 'system default destination: Photo'\n");
        tool(u"lpoptions"_s, "printf 'PageSize/Media Size: Letter *A4 A5\\nDuplex/2-Sided: *None DuplexNoTumble DuplexTumble\\n'\n");
        tool(u"lp"_s, "[ -e '" + out + "/refuse' ] && { echo 'lp: The printer is off.' >&2; exit 1; }\nprintf '%s\\n' \"$@\" > '" + out + "/args'\nfor f; do :; done\ncp \"$f\" '" + out + "/sent.pdf'\n");
        qputenv("SHELF_PRINT_TOOL_DIR", QFile::encodeName(tools));
        EditorWindow *w = open(file("line\n"_ba.repeated(200)));
        action(w, u"Print\u2026"_s)->trigger();
        auto *sheet = w->findChild<shelfui::PrintSheet *>();
        QVERIFY(sheet);
        QTRY_VERIFY(sheet->ready());
        QVERIFY(sheet->pages() > 2);
        const auto button = [&](const QString &n) { return sheet->findChild<QAbstractButton *>(n); };
        QCOMPARE(button(u"printPrinter"_s)->text(), u"Photo"_s);      // the default one
        QCOMPARE(button(u"printPaper"_s)->text(), u"A4"_s);
        const int upright = sheet->pages();
        button(u"printLandscape"_s)->click();
        QVERIFY(sheet->pages() > upright);
        button(u"printPortrait"_s)->click();
        // a range that isn't one can't be printed
        auto *from = sheet->findChild<QLineEdit *>(u"printFrom"_s), *to = sheet->findChild<QLineEdit *>(u"printTo"_s);
        from->selectAll(); QTest::keyClicks(from, u"3"_s);
        to->selectAll(); QTest::keyClicks(to, u"2"_s);
        QVERIFY(button(u"printRange"_s)->isChecked() && !button(u"printPrint"_s)->isEnabled());
        from->selectAll(); QTest::keyClicks(from, u"2"_s);
        QVERIFY(button(u"printPrint"_s)->isEnabled());
        // the service refuses: the sheet stays, and says why
        { QFile f(m_dir.path() + u"/refuse"_s); QVERIFY(f.open(QIODevice::WriteOnly)); }
        button(u"printPrint"_s)->click();
        QTRY_VERIFY(alert());
        QVERIFY(alert()->info().contains(u"The printer is off."_s));
        alert()->choose({});
        QVERIFY(sheet->isVisible());
        QFile::remove(m_dir.path() + u"/refuse"_s);
        const QPointer<shelfui::PrintSheet> gone(sheet);
        button(u"printPrint"_s)->click();
        QTRY_VERIFY(!gone);
        const QStringList args = QString::fromUtf8(get(m_dir.path() + u"/args"_s)).split(u'\n');
        QCOMPARE(args.mid(0, 4), (QStringList{u"-d"_s, u"Photo"_s, u"-n"_s, u"1"_s}));
        QVERIFY(args.contains(u"media=A4"_s) && args.contains(u"sides=one-sided"_s));
        QVERIFY(get(m_dir.path() + u"/sent.pdf"_s).startsWith("%PDF"));
        QVERIFY(!w->asking());
        qunsetenv("SHELF_PRINT_TOOL_DIR");
    }
    void pdfIsWholeOrNotThere()
    {
        shelfui::PrintSource src;
        src.title = u"t"_s;
        src.layOut = [](const shelfui::PrintLayout &) { return 2; };
        src.draw = [](QPainter &p, int i) { p.drawText(QPointF(72, 72), QString::number(i)); };
        QString error;
        const QString good = m_dir.path() + u"/good.pdf"_s;
        QVERIFY2(shelfui::PrintSheet::savePdfTo(src, shelfui::PrintSheet::defaultLayout(), good, 0, 0, &error), qPrintable(error));
        QVERIFY(get(good).startsWith("%PDF") && get(good).trimmed().endsWith("%%EOF"));
        // a folder one can't write to, and a full disk
        QVERIFY(!shelfui::PrintSheet::savePdfTo(src, shelfui::PrintSheet::defaultLayout(), u"/proc/nope.pdf"_s, 0, 0, &error));
        QVERIFY(!error.isEmpty());
        error.clear();
        QVERIFY(!shelfui::PrintSheet::writePdf(src, shelfui::PrintSheet::defaultLayout(), u"/dev/full"_s, 0, 0, &error));
        QVERIFY(!error.isEmpty());
    }
    void namesFromTheTitle()
    {
        QString why;
        QCOMPARE(shelfui::checkedName(u" new "_s, u"/a/old.txt"_s, false, &why), u"new.txt"_s);
        QCOMPARE(shelfui::checkedName(u"new.md"_s, u"/a/old.txt"_s, false, &why), u"new.md"_s);
        QCOMPARE(shelfui::checkedName(u"new.md"_s, u"/a/old.rtf"_s, true, &why), u"new.md.rtf"_s);
        QCOMPARE(shelfui::checkedName(u"new.RTF"_s, u"/a/old.rtf"_s, true, &why), u"new.RTF"_s);
        QCOMPARE(shelfui::checkedName(u"new"_s, u"/a/README"_s, false, &why), u"new"_s);
        QVERIFY(why.isEmpty());
        for (const QString &bad : {u""_s, u"  "_s, u"a/b"_s, u".."_s, u".hidden"_s, u"a\nb"_s, u"new.rtf"_s}) {
            why.clear();
            QVERIFY2(shelfui::checkedName(bad, u"/a/old.txt"_s, false, &why).isEmpty(), qPrintable(bad));
            QVERIFY(!why.isEmpty());
        }
    }
    void renamedFromTheTitle()
    {
        const QString p = file("one"), dir = QFileInfo(p).path();
        { QFile f(dir + u"/taken.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("theirs"); }
        EditorWindow *w = open(p);
        QVERIFY(w && !w->windowIcon().isNull());
        type(w, u"x"_s);
        w->titleClicked(80, false);
        auto *pop = w->findChild<shelfui::DocumentPopover *>();
        QVERIFY(pop);
        auto *name = pop->findChild<QLineEdit *>(u"documentName"_s);
        QCOMPARE(name->selectedText(), u"note"_s);
        name->setText(u"taken"_s);
        QTest::keyClick(name, Qt::Key_Return);
        QVERIFY(pop->isVisible());                          // says so and stays
        QVERIFY(!pop->findChild<QLabel *>(u"documentError"_s)->text().isEmpty());
        QCOMPARE(get(dir + u"/taken.txt"_s), QByteArray("theirs"));
        name->setText(u"new"_s);
        QTest::keyClick(name, Qt::Key_Return);
        QTRY_VERIFY(!w->findChild<shelfui::DocumentPopover *>());
        QCOMPARE(w->document()->path(), dir + u"/new.txt"_s);
        QVERIFY(w->windowTitle().startsWith(u"new.txt"_s));
        w->document()->autosave();                          // what was typed goes to the new name
        QCOMPARE(get(dir + u"/new.txt"_s), QByteArray("xone"));
        QVERIFY(!QFileInfo::exists(p));
        // Esc: nothing
        w->titleClicked(80, false);
        pop = w->findChild<shelfui::DocumentPopover *>();
        pop->findChild<QLineEdit *>(u"documentName"_s)->setText(u"other"_s);
        QTest::keyClick(pop->findChild<QLineEdit *>(u"documentName"_s), Qt::Key_Escape);
        QTRY_VERIFY(!w->findChild<shelfui::DocumentPopover *>());
        QCOMPARE(w->document()->path(), dir + u"/new.txt"_s);
        // the folders it is in
        w->titleClicked(80, true);
        auto *menu = w->findChild<QMenu *>(u"documentPath"_s);
        QVERIFY(menu);
        QCOMPARE(menu->actions().first()->text(), u"new.txt"_s);
        QCOMPARE(menu->actions().at(1)->text(), QFileInfo(dir).fileName());
        QCOMPARE(menu->actions().last()->text(), u"Computer"_s);
        menu->close();
        // deleted meanwhile: the question that saving asks
        QVERIFY(QFile::remove(dir + u"/new.txt"_s));
        w->titleClicked(80, false);
        QVERIFY(alert());
        alert()->choose(u"cancel"_s);
        QCOMPARE(w->document()->text()->toPlainText(), u"xone"_s);
        QVERIFY(!QFileInfo::exists(dir + u"/new.txt"_s));
    }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
