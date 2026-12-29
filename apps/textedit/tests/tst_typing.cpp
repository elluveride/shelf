// Typing in TextEdit (shelfkit/typing through apps/common/widgets/widgettyping): what is replaced, what one Undo takes back, where
// it stays off, and that spelling lines never reach the file. With a megabyte of text a key must not get slower.
#include "document.h"
#include "editor.h"
#include "smarttext.h"
#include "spellmarks.h"
#include "textbridge.h"
#include "textinputsettings.h"
#include "typing.h"
#include "widgetaccess.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QWindow>

#include "widgettyping.h"

using namespace Qt::StringLiterals;

constexpr Qt::KeyboardModifiers kCtrl = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;

class TestTyping : public QObject
{
    Q_OBJECT
    std::unique_ptr<Editor> m_editor;
    std::unique_ptr<Document> m_doc;

    void show(Document *doc)
    {
        m_editor.reset();
        m_doc.reset(doc);
        m_editor = std::make_unique<Editor>();
        m_editor->resize(500, 300);
        m_editor->setDocument(doc);
        m_editor->show();
        m_editor->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_editor.get()));
        m_editor->setFocus();
    }
    Document *file(const QString &path, const QByteArray &bytes)
    {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) qFatal("can't write");
        f.close();
        auto *d = new Document(Document::Kind::Plain);
        QString error;
        if (!d->open(path, &error)) qFatal("%s", qPrintable(error));
        return d;
    }
    static QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("?");
    }
    void type(const QString &s)
    {
        for (const QChar c : s) {
            if (c == u'\n') QTest::keyClick(m_editor->windowHandle(), Qt::Key_Return);
            else QTest::keyClick(m_editor->windowHandle(), c.toLatin1());
        }
    }
    QString text() const { return m_doc->text()->toPlainText(); }
    SpellMarks *marks() { return SpellMarks::of(m_editor->area()); }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").contains(u"typing-test"_s));
        QVERIFY2(qEnvironmentVariableIsSet("SHELF_PRIVATE_BUS"), "start it through ctest: it calls the shell on the session bus");
        shelfui::installWidgetAccess();
    }
    void init() { for (int i = 0; i < 4; ++i) TextInputSettings::instance()->set(TextInputSettings::Option(i), true); }
    void cleanupTestCase() { m_editor.reset(); }

    void smartInRichText()
    {
        show(new Document(Document::Kind::Rich));
        type(u"\"hello,\" he said -- and i don't. then"_s);
        QCOMPARE(text(), u"“Hello,” he said — and I don’t. then"_s);
        type(u" "_s);
        QCOMPARE(text(), u"“Hello,” he said — and I don’t. Then "_s);
        type(u"x\nnext \n"_s);
        QCOMPARE(text(), u"“Hello,” he said — and I don’t. Then x\nNext \n"_s);
    }

    void oneUndoEach_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("becomes");
        QTest::addColumn<QString>("undone");
        QTest::newRow("quote") << u"A \""_s << u"A “"_s << u"A \""_s;
        QTest::newRow("dash") << u"A --"_s << u"A —"_s << u"A --"_s;
        QTest::newRow("capital") << u"hello "_s << u"Hello "_s << u"hello "_s;
        QTest::newRow("capital, return") << u"hello\n"_s << u"Hello\n"_s << u"hello\n"_s;
    }
    void oneUndoEach()
    {
        QFETCH(QString, typed);
        QFETCH(QString, becomes);
        QFETCH(QString, undone);
        for (const auto kind : {Document::Kind::Rich, Document::Kind::Plain}) {
            show(new Document(kind));
            type(typed);
            QCOMPARE(text(), becomes);
            m_editor->undo();
            QCOMPARE(text(), undone);
            type(u"y"_s);                    // and it isn't done again
            QCOMPARE(text(), undone + u'y');
        }
    }

    void keepsTheStyle()
    {
        show(new Document(Document::Kind::Rich));
        type(u"A "_s);
        m_editor->rich()->setFontWeight(QFont::Bold);
        type(u"\"b"_s);
        QTextCursor c(m_doc->text());
        c.setPosition(3);
        QCOMPARE(c.charFormat().fontWeight(), int(QFont::Bold));
        c.setPosition(4);
        QCOMPARE(c.charFormat().fontWeight(), int(QFont::Bold));
    }

    void whatIsProse_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("prose");
        for (const auto &[n, p] : {std::pair("letter.txt", true), {"NOTES.TXT", true}, {"main.py", false}, {"index.html", false}, {"README.md", false}, {"Makefile", false},
                                   {"CMakeLists.txt", false}, {"requirements-dev.txt", false}, {"data.json", false}, {"shelf.conf", false}, {".bashrc", false}})
            QTest::newRow(n) << QString::fromLatin1(n) << p;
    }
    void whatIsProse()
    {
        QFETCH(QString, name);
        QFETCH(bool, prose);
        QTemporaryDir dir;
        show(file(dir.filePath(name), "Zzqx \n"));
        QTextCursor end = m_editor->cursor();
        end.movePosition(QTextCursor::End);
        m_editor->setCursor(end);
        type(u"\"a--\" "_s);
        QCOMPARE(text(), prose ? u"Zzqx \n“a—” "_s : u"Zzqx \n\"a--\" "_s);
        QTest::qWait(400);
        QCOMPARE(marks()->underlines().size(), prose ? 1 : 0);
    }

    void switchesAndLatin1()
    {
        show(new Document(Document::Kind::Rich));
        TextInputSettings::instance()->set(TextInputSettings::SmartQuotes, false);
        TextInputSettings::instance()->set(TextInputSettings::Capitals, false);
        type(u"hello \"a\" -- "_s);
        QCOMPARE(text(), u"hello \"a\" -- "_s);
        TextInputSettings::instance()->set(TextInputSettings::SmartQuotes, true);
        type(u"\""_s);
        QCOMPARE(text(), u"hello \"a\" -- “"_s);
    }

    // The file is the same, byte for byte, whether words were underlined or not
    void underlinesStayOutOfTheFile()
    {
        QTemporaryDir dir;
        const QByteArray bytes = "the quikc brown fxo\r\njumps ovr\r\n";
        const QString path = dir.filePath(u"letter.txt"_s);
        show(file(path, bytes));
        const QFileInfo before(path);
        QTRY_COMPARE(marks()->underlines().size(), 3);
        QVERIFY(!m_doc->edited() && !m_doc->text()->isUndoAvailable());
        m_doc->autosave();
        QCOMPARE(read(path), bytes);
        QCOMPARE(QFileInfo(path).lastModified(), before.lastModified());
        type(u"X"_s);
        QTRY_VERIFY(marks()->underlines().size() >= 2);
        QCOMPARE(m_doc->save(), Document::Saved::Ok);
        QCOMPARE(read(path), "X" + bytes);

        // rich text too: the same document written with and without
        QByteArray written[2];
        for (const bool on : {false, true}) {
            TextInputSettings::instance()->set(TextInputSettings::Spelling, on);
            show(new Document(Document::Kind::Rich));
            type(u"The quikc brown fxo jumps. "_s);
            if (on) QTRY_COMPARE(marks()->underlines().size(), 2);
            const QString to = dir.filePath(on ? u"on.rtf"_s : u"off.rtf"_s);
            QCOMPARE(m_doc->saveAs(to, {}), Document::Saved::Ok);
            written[on] = read(to);
        }
        QVERIFY(written[0].size() > 50);
        QCOMPARE(written[0], written[1]);
    }

    void suggestions()
    {
        show(new Document(Document::Kind::Rich));
        type(u"The quikc fox "_s);
        QTRY_COMPARE(marks()->underlines().size(), 1);
        const QPoint at = marks()->underlines().first().center().toPoint();
        QMenu menu;
        menu.addAction(u"Cut"_s);
        QVERIFY(shelfui::addSpelling(&menu, m_editor->area(), at));
        QStringList names;
        for (const QAction *a : menu.actions()) names << a->text();
        QCOMPARE(names.first(), u"quick"_s);
        QVERIFY(names.contains(u"Ignore Spelling"_s) && names.contains(u"Learn Spelling"_s));
        QCOMPARE(names.last(), u"Cut"_s);
        menu.actions().first()->trigger();
        QCOMPARE(text(), u"The quick fox "_s);
        m_editor->undo();
        QCOMPARE(text(), u"The quikc fox "_s);
        QMenu none;
        QVERIFY(!shelfui::addSpelling(&none, m_editor->area(), QPoint(480, at.y())));   // beside the text
    }

    void writeWithJarvis()
    {
        using namespace FieldReply;
        for (const auto kind : {Document::Kind::Rich, Document::Kind::Plain}) {
            show(new Document(kind));
            m_doc->text()->setPlainText(u"their going home"_s);
            QMenu none, menu;
            shelfui::addJarvis(&none, m_editor->area());
            QVERIFY(none.actions().isEmpty());      // nothing is selected
            const auto choose = [this](int a, int b) { QTextCursor c(m_doc->text()); c.setPosition(a); c.setPosition(b, QTextCursor::KeepAnchor); m_editor->setCursor(c); };
            choose(0, 11);
            if (kind == Document::Kind::Rich) {
                QTextCharFormat bold;
                bold.setFontWeight(QFont::Bold);
                QTextCursor c = m_editor->cursor();
                c.mergeCharFormat(bold);
            }
            shelfui::addJarvis(&menu, m_editor->area());
            QCOMPARE(menu.actions().last()->text(), u"Write with Jarvis…"_s);
            const QString id = TextBridge::writeFromField(m_editor->area(), u"their going"_s, 0, 11);
            QCOMPARE(TextBridge::replace(id, u"They're\ngoing"_s), Done);
            QCOMPARE(text(), u"They're\ngoing home"_s);
            QVERIFY(!m_editor->cursor().hasSelection());
            QCOMPARE(m_editor->cursor().position(), 13);
            if (kind == Document::Kind::Rich) {      // looks as the text it stands for, and what comes after as before
                QTextCursor c(m_doc->text());
                c.setPosition(10);
                QCOMPARE(c.charFormat().fontWeight(), int(QFont::Bold));
                c.setPosition(16);
                QVERIFY(c.charFormat().fontWeight() != int(QFont::Bold));
            }
            QVERIFY(m_doc->text()->isModified());
            type(u"!"_s);
            m_editor->undo();
            QCOMPARE(text(), u"They're\ngoing home"_s);
            m_editor->undo();
            QCOMPARE(text(), u"their going home"_s);
            // typed in meanwhile; another document in the window
            const QString late = TextBridge::writeFromField(m_editor->area(), u"home"_s, 12, 16);
            type(u"x"_s);
            const QString now = text();
            QCOMPARE(TextBridge::replace(late, u"away"_s), Changed);
            QCOMPARE(text(), now);
            const QString other = TextBridge::writeFromField(m_editor->area(), u"their"_s, 0, 5);
            std::unique_ptr<Document> second(new Document(kind));
            second->text()->setPlainText(now);
            m_editor->setDocument(second.get());
            QCOMPARE(TextBridge::canReplace(other), Changed);
            m_editor->setDocument(m_doc.get());
        }
        QLineEdit line(u"one two"_s);
        line.show();
        const QString id = TextBridge::writeFromField(&line, u"two"_s, 4, 7);
        QCOMPARE(TextBridge::replace(id, u"2"_s), Done);
        QCOMPARE(line.text(), u"one 2"_s);
        line.undo();
        QCOMPARE(line.text(), u"one two"_s);
        line.setEchoMode(QLineEdit::Password);
        QCOMPARE(TextBridge::writeFromField(&line, u"two"_s, 4, 7), QString());
    }

    void accentsAndEmacs()
    {
        show(new Document(Document::Kind::Rich));
        type(u"Caf"_s);
        QWindow *w = m_editor->windowHandle();
        const auto send = [&](QEvent::Type t, bool again) { QKeyEvent e(t, Qt::Key_E, {}, u"e"_s, again); QCoreApplication::sendEvent(w, &e); };
        send(QEvent::KeyPress, false);
        send(QEvent::KeyPress, true);
        send(QEvent::KeyPress, true);
        send(QEvent::KeyRelease, false);
        QVERIFY(Typing::instance()->popover());
        QTest::keyClick(w, Qt::Key_2);
        QCOMPARE(text(), u"Café"_s);
        m_editor->undo();
        QCOMPARE(text(), u"Cafe"_s);
        QTest::keyClick(w, Qt::Key_A, kCtrl);
        QCOMPARE(m_editor->cursor().position(), 0);
        QTest::keyClick(w, Qt::Key_K, kCtrl);
        QTest::keyClick(w, Qt::Key_Y, kCtrl);
        QTest::keyClick(w, Qt::Key_Y, kCtrl);
        QCOMPARE(text(), u"CafeCafe"_s);
        // a line edit is the same to it
        QLineEdit line;
        line.show();
        line.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&line));
        line.setFocus();
        line.setText(u"one two"_s);
        QTest::keyClick(line.windowHandle(), Qt::Key_A, kCtrl);
        QCOMPARE(line.cursorPosition(), 0);
        QTest::keyClick(line.windowHandle(), Qt::Key_K, kCtrl);
        QCOMPARE(line.text(), QString());
    }

    void aMegabyte()
    {
        const auto median = [&](bool on, bool heavy) {
            TextInputSettings::instance()->set(TextInputSettings::Spelling, on);
            QByteArray bytes;
            while (bytes.size() < (heavy ? 1 << 20 : 2000)) bytes += "The quikc brown fox jumps ovr the lazy dog and it says hello world, then settles in.\n";
            QTemporaryDir dir;
            show(file(dir.filePath(u"long.txt"_s), bytes));
            QTest::qWait(500);
            QTextCursor c(m_doc->text());
            c.setPosition(m_doc->text()->findBlockByNumber(m_doc->text()->blockCount() / 2).position());
            m_editor->setCursor(c);
            QTest::qWait(500);
            QList<qint64> took;
            for (int i = 0; i < 200; ++i) {
                QElapsedTimer t;
                t.start();
                QTest::keyClick(m_editor->windowHandle(), i % 6 == 5 ? ' ' : 'e');
                m_editor->area()->viewport()->repaint();
                took << t.nsecsElapsed();
                QCoreApplication::processEvents();
            }
            std::sort(took.begin(), took.end());
            if (on) [&] { QTRY_VERIFY(marks()->underlines().size() > 5); }();
            qInfo("%s, spelling %s: a key with its repaint takes %.2f ms (median), %.2f ms (95%%)", heavy ? "1 MB" : "2 KB", on ? "on" : "off", took.at(100) / 1e6, took.at(190) / 1e6);
            return took.at(100) / 1e6;
        };
        median(false, false);
        const double off = median(false, true), on = median(true, true);
        QVERIFY2(on < off + 4, "spelling slows typing in a long document");
    }
};

QTEST_MAIN(TestTyping)
#include "tst_typing.moc"
