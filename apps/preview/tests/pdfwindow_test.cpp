// Preview's window around PDFs: the password question, arranging pages by hand, and unsaved changes.
#include "alert.h"
#include "document.h"
#include "launch.h"
#include "pagelist.h"
#include "previewwindow.h"

#include <QAction>
#include <QLineEdit>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace Qt::StringLiterals;
using shelfui::Alert;

class PdfWindowTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir{QDir::currentPath() + u"/previewwin-XXXXXX"_s};
    int m_n = 0;

    QString pdf()
    {
        const QString p = m_dir.path() + u"/doc%1.pdf"_s.arg(++m_n);
        QPdfWriter w(p);
        w.setPageSize(QPageSize(QSizeF(300, 400), QPageSize::Point));
        QPainter painter(&w);
        for (int i = 1; i <= 3; ++i) {
            if (i > 1) w.newPage();
            painter.setFont(QFont(u"Helvetica"_s, 40));
            painter.drawText(QPoint(200, 2000), u"Page %1"_s.arg(i));
        }
        return p;
    }
    static QByteArray get(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
    static Alert *alert()
    {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *a = qobject_cast<Alert *>(w); a && a->isVisible()) return a;
        return nullptr;
    }
    static QAction *action(PreviewWindow &w, const QString &text)
    {
        for (QAction *a : w.findChildren<QAction *>()) if (a->text() == text) return a;
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.path() + u"/state"_s));
        if (QStandardPaths::findExecutable(u"qpdf"_s).isEmpty()) QSKIP("no qpdf");
    }
    void passwordQuestion()
    {
        QVERIFY(QGuiApplication::quitOnLastWindowClosed());
        const QString plain = pdf(), p = m_dir.path() + u"/locked.pdf"_s;
        QCOMPARE(QProcess::execute(u"qpdf"_s, {u"--encrypt"_s, u"--user-password=Zugspitze"_s, u"--owner-password=x"_s, u"--bits=256"_s, u"--"_s, plain, p}), 0);
        PreviewWindow w;
        QVERIFY(!openFromArguments(w, {u"shelf-preview"_s, p}));
        QVERIFY(alert());
        QVERIFY(alert()->title().contains(u"protected with a password"_s));
        QVERIFY(!QGuiApplication::quitOnLastWindowClosed());   // else the app is gone between two questions
        QVERIFY(!w.isVisible());
        QPointer<QLineEdit> field = alert()->findChild<QLineEdit *>();
        QVERIFY(field);
        QCOMPARE(field->echoMode(), QLineEdit::Password);
        QTest::keyClicks(field.data(), u"nope"_s);
        alert()->choose(u"open"_s);
        QTRY_VERIFY(!field && alert());                       // asked again
        field = alert()->findChild<QLineEdit *>();
        QCOMPARE(field->text(), QString());
        QTest::keyClicks(field.data(), u"Zugspitze"_s);
        alert()->choose(u"open"_s);
        QTRY_VERIFY(w.isVisible());
        QCOMPARE(w.document().pageCount(), 3);
        QTRY_VERIFY(!alert());
        QVERIFY(QGuiApplication::quitOnLastWindowClosed());
    }
    void insertFiles()
    {
        const QString p = pdf(), locked = m_dir.path() + u"/locked2.pdf"_s, broken = m_dir.path() + u"/broken.pdf"_s;
        const QString more = m_dir.path() + u"/more.pdf"_s;
        QVERIFY(QFile::copy(p, more));
        QCOMPARE(QProcess::execute(u"qpdf"_s, {u"--encrypt"_s, u"--user-password=Zugspitze"_s, u"--owner-password=x"_s, u"--bits=256"_s, u"--"_s, p, locked}), 0);
        QFile f(broken);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("%PDF-1.7 no") > 0);
        f.close();
        PreviewWindow w;
        QVERIFY(!action(w, u"Page from File…"_s)->isEnabled());
        QVERIFY(w.loadDocument(p));
        w.show();
        QVERIFY(action(w, u"Page from File…"_s)->isEnabled());
        auto *list = w.findChild<PageList *>();
        // dropped from outside: a copy, never a move
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(more), QUrl::fromLocalFile(broken), QUrl::fromLocalFile(locked)});
        const QPoint at = list->visualItemRect(list->item(1)).center() - QPoint(0, 5);
        QDragEnterEvent enter(at, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(list->viewport(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(at, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(list->viewport(), &drop);
        QCOMPARE(drop.dropAction(), Qt::CopyAction);
        QTRY_COMPARE(list->count(), 6);
        QCOMPARE(w.document().pageText(1).trimmed(), u"Page 1"_s);
        QTRY_VERIFY(alert());
        QVERIFY2(alert()->title().contains(u"broken.pdf"_s) && alert()->info().contains(u"damaged"_s), qPrintable(alert()->title()));
        alert()->choose(u"ok"_s);
        QTRY_VERIFY(alert() && alert()->title().contains(u"locked2.pdf"_s));
        QTest::keyClicks(alert()->findChild<QLineEdit *>(), u"Zugspitze"_s);
        alert()->choose(u"insert"_s);
        QTRY_COMPARE(list->count(), 9);
        QCOMPARE(list->selectedRows(), (QList<int>{4, 5, 6}));
        action(w, u"Undo"_s)->trigger();                       // all of the drop
        QCOMPARE(list->count(), 3);
        QVERIFY(!w.windowTitle().endsWith(u"Edited"_s));
    }
    void pagesFromAnotherWindow()
    {
        const QString one = pdf(), two = pdf(), locked = m_dir.path() + u"/locked3.pdf"_s;
        QCOMPARE(QProcess::execute(u"qpdf"_s, {u"--encrypt"_s, u"--user-password=Zugspitze"_s, u"--owner-password=x"_s, u"--bits=256"_s, u"--"_s, one, locked}), 0);
        const QByteArray lockedBytes = get(locked), twoBytes = get(two);
        // as they look now: turned, drawn on, in the order shown, and without the password
        Document from;
        QVERIFY(from.open(locked, nullptr, u"Zugspitze"_s));
        QVERIFY(from.movePages({2}, 0));
        from.setCurrentPage(0);
        from.rotatePages({0}, 90);
        Annotation a;
        a.kind = Annotation::Rectangle;
        a.start = {20, 20};
        a.end = {200, 200};
        from.addAnnotation(a);
        QString error;
        const QByteArray copy = from.copyOfPages({0, 1}, &error);
        QVERIFY2(copy.startsWith("%PDF"), qPrintable(error));
        QCOMPARE(from.pageCount(), 3);
        QVERIFY(from.edited() && from.reason().isEmpty());
        QCOMPARE(get(locked), lockedBytes);

        PreviewWindow w;
        QVERIFY(w.loadDocument(two));
        w.show();
        auto *list = w.findChild<PageList *>();
        const auto drop = [&](const QByteArray &sent) {
            QMimeData data;
            data.setData(u"application/x-shelf-preview-pages"_s, sent);
            const QPoint at = list->visualItemRect(list->item(1)).center() - QPoint(0, 5);
            QDragEnterEvent enter(at, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(list->viewport(), &enter);
            QVERIFY(enter.isAccepted());
            QCOMPARE(enter.dropAction(), Qt::CopyAction);
            QDropEvent e(at, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(list->viewport(), &e);
            QCOMPARE(e.dropAction(), Qt::CopyAction);
        };
        const QByteArray sent = PageList::wrap(copy, {});
        drop(sent);
        QTRY_COMPARE(list->count(), 5);
        QCOMPARE(list->selectedRows(), (QList<int>{1, 2}));
        QCOMPARE(w.document().pageText(1).trimmed(), u"Page 3"_s);
        QCOMPARE(w.document().pageText(2).trimmed(), u"Page 1"_s);
        QCOMPARE(w.document().pageSize(1), QSize(800, 600));
        QCOMPARE(get(two), twoBytes);                           // not before a save
        action(w, u"Undo"_s)->trigger();
        QCOMPARE(list->count(), 3);
        QVERIFY(!w.document().edited());
        action(w, u"Redo"_s)->trigger();
        QCOMPARE(list->count(), 5);
        action(w, u"Save"_s)->trigger();
        Document d;
        QVERIFY(d.open(two));
        QCOMPARE(d.pageCount(), 5);
        QCOMPARE(d.pageText(1).trimmed(), u"Page 3"_s);

        // half of it, nothing, and a reason: said, and nothing changes
        for (const QByteArray &bad : {sent.first(sent.size() / 2), QByteArray(), PageList::wrap({}, u"Cropped."_s)}) {
            drop(bad);
            QTRY_VERIFY(alert());
            QVERIFY(alert()->title().contains(u"couldn’t be inserted"_s));
            QCOMPARE(alert()->info() == u"Cropped."_s, bad.contains("Cropped"));
            alert()->choose(u"ok"_s);
            QTRY_VERIFY(!alert());
            QCOMPARE(list->count(), 5);
        }
        // a cropped page has no PDF of its own; the others of that document still can go
        from.setCurrentPage(1);
        QVERIFY(from.cropCurrentPage(QRect(10, 10, 100, 100)));
        QVERIFY(from.copyOfPages({1}, &error).isEmpty() && error.contains(u"Cropped"_s));
        QVERIFY(!from.copyOfPages({2}, &error).isEmpty());
        QVERIFY(from.copyOfPages({7}, &error).isEmpty());
    }
    void arrangeAndSave()
    {
        const QString p = pdf();
        PreviewWindow w;
        QVERIFY(w.loadDocument(p));
        w.show();
        auto *list = w.findChild<PageList *>();
        QCOMPARE(list->count(), 3);
        QCOMPARE(list->insertionRow(QPoint(50, 0)), 0);
        QCOMPARE(list->insertionRow(list->visualItemRect(list->item(1)).center() + QPoint(0, 5)), 2);
        Q_EMIT list->moveRequested({2}, 0);
        QCOMPARE(w.document().pageText(0).trimmed(), u"Page 3"_s);
        QCOMPARE(list->selectedRows(), QList<int>{0});
        QVERIFY(w.windowTitle().endsWith(u"Edited"_s));
        list->setFocus();
        list->setCurrentRow(1, QItemSelectionModel::ClearAndSelect);
        QTest::keyClick(list, Qt::Key_Backspace);
        QCOMPARE(list->count(), 2);
        action(w, u"Undo"_s)->trigger();
        QCOMPARE(list->count(), 3);
        action(w, u"Redo"_s)->trigger();
        QCOMPARE(list->count(), 2);
        list->selectAll();
        QTest::keyClick(list, Qt::Key_Delete);                 // all of them: refused
        QVERIFY(alert());
        alert()->choose(u"ok"_s);
        QCOMPARE(list->count(), 2);
        action(w, u"Rotate Right"_s)->trigger();               // both are selected
        QCOMPARE(w.document().renderedPage(0).size(), QSize(800, 600));
        QCOMPARE(w.document().renderedPage(1).size(), QSize(800, 600));
        action(w, u"Save"_s)->trigger();
        QVERIFY(!alert());
        QVERIFY(!w.document().edited());
        Document d;
        QVERIFY(d.open(p));
        QCOMPARE(d.pageCount(), 2);
        QCOMPARE(d.pageText(0).trimmed(), u"Page 3"_s);
        QCOMPARE(d.renderedPage(0).size(), QSize(800, 600));
    }
    void unsavedChanges()
    {
        const QString p = pdf();
        const QByteArray before = get(p);
        PreviewWindow w;
        QVERIFY(w.loadDocument(p));
        w.show();
        Q_EMIT w.findChild<PageList *>()->removeRequested({0});
        w.close();
        QVERIFY(w.isVisible());
        QVERIFY(alert());
        alert()->choose(u"cancel"_s);
        QVERIFY(w.isVisible());
        QCOMPARE(get(p), before);
        QFile f(p);                                            // someone else writes it meanwhile
        QVERIFY(f.open(QIODevice::Append));
        f.write("\n% more\n");
        f.close();
        w.close();
        alert()->choose(u"save"_s);
        QTRY_VERIFY(alert() && alert()->info().contains(u"another application"_s));
        alert()->choose(u"cancel"_s);
        QVERIFY(w.isVisible());
        QCOMPARE(get(p), before + "\n% more\n");
        w.close();
        alert()->choose(u"delete"_s);
        QTRY_VERIFY(!w.isVisible());
        QCOMPARE(get(p), before + "\n% more\n");
    }
};

QTEST_MAIN(PdfWindowTest)
#include "pdfwindow_test.moc"
