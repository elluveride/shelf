// Sheet.qml: closed while it still opens, and opened again while it closes, the panel never jumps: a sheet
// not in position (it comes down), an alert not in size (it zooms in)
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include <functional>

#include "providers.h"

class TestSheet : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void turnedRoundWithoutAJump_data()
    {
        QTest::addColumn<bool>("alert");
        QTest::newRow("sheet") << false;
        QTest::newRow("alert") << true;
    }
    void turnedRoundWithoutAJump()
    {
        QFETCH(bool, alert);
        QQmlEngine engine;
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport ShelfKit\nWindow { visible: true; width: 600; height: 400\n"
                  " property alias sheet: s; Sheet { id: s; anchors.fill: parent; panelWidth: 200; panelHeight: 100 } }", QUrl());
        QScopedPointer<QObject> win(c.create());
        QVERIFY2(win, qPrintable(c.errorString()));
        auto *sheet = win->property("sheet").value<QQuickItem *>();
        auto *frame = sheet->property("panel").value<QQuickItem *>()->parentItem();
        sheet->setProperty("alert", alert);
        // the change of `open` itself must not move or resize a panel that is in sight
        const auto turn = [&](bool open) {
            const qreal scale = frame->scale(), y = frame->y();
            sheet->setProperty("open", open);
            return std::abs(frame->scale() - scale) + std::abs(frame->y() - y);
        };
        sheet->setProperty("open", true);
        QTRY_VERIFY(sheet->property("p").toReal() > 0.1);
        const qreal half = sheet->property("p").toReal();
        QVERIFY(half < 0.95);
        const qreal home = sheet->property("panelY").toReal();   // the window has its size by now
        QCOMPARE(frame->scale() < 0.999, alert);
        QCOMPARE(frame->y() < home - 0.5, !alert);
        QVERIFY(turn(false) < 0.0005);
        QTRY_VERIFY(sheet->property("p").toReal() < half);
        QVERIFY(turn(true) < 0.0005);
        QTRY_COMPARE(sheet->property("p").toReal(), 1.0);
        QTRY_COMPARE(frame->scale(), 1.0);
        QTRY_COMPARE(frame->y(), home);
        QCOMPARE(turn(false), 0.0);
        QTRY_VERIFY(!sheet->property("shown").toBool());
    }

    // Two requests in a row in the same place: the second click of a double click on the first Allow doesn't approve the
    // second, which nobody has read yet
    void allowTakesOneRequestAtATime()
    {
        QQmlEngine engine;
        ShelfKit::registerImageProviders(&engine);
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport ShelfKit\nWindow { id: w; visible: true; width: 500; height: 400\n"
                  " property int allowed: 0; property int denied: 0; property int n: 1; property alias sheet: s\n"
                  " ConfirmSheet { id: s; width: 460; height: implicitHeight; request: ({ requestId: \"r\" + w.n, tool: \"run_shell_command\", command: \"echo \" + w.n })\n"
                  "  onAllow: { w.allowed++; w.n++ } onDeny: { w.denied++; w.n++ } } }", QUrl());
        QScopedPointer<QObject> object(c.create());
        QVERIFY2(object, qPrintable(c.errorString()));
        auto *win = qobject_cast<QQuickWindow *>(object.get());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        const std::function<QQuickItem *(QQuickItem *, const QString &)> find = [&](QQuickItem *from, const QString &name) -> QQuickItem * {
            for (QQuickItem *i : from->childItems()) {
                if (i->objectName() == name) return i;
                if (QQuickItem *f = find(i, name)) return f;
            }
            return nullptr;
        };
        const auto at = [&](const char *name) { auto *b = find(win->contentItem(), QString::fromLatin1(name)); return b->mapToScene(QPointF(b->width() / 2, b->height() / 2)).toPoint(); };
        const auto ready = [&] { return win->property("sheet").value<QQuickItem *>()->property("armed").toBool(); };
        QTest::mouseClick(win, Qt::LeftButton, {}, at("jarvisAllow"));   // at once: too early
        QCOMPARE(win->property("allowed").toInt(), 0);
        QTRY_VERIFY(ready());
        QTest::qWait(50);
        const QPoint allow = at("jarvisAllow");
        QTest::mouseClick(win, Qt::LeftButton, {}, allow);
        QTest::mouseClick(win, Qt::LeftButton, {}, allow, 50);
        QCOMPARE(win->property("allowed").toInt(), 1);
        QTRY_VERIFY(ready());
        QTest::mouseClick(win, Qt::LeftButton, {}, allow);
        QCOMPARE(win->property("allowed").toInt(), 2);
        QTest::mouseClick(win, Qt::LeftButton, {}, at("jarvisDeny"));    // no is always taken
        QCOMPARE(win->property("denied").toInt(), 1);
    }
};
QTEST_MAIN(TestSheet)
#include "tst_sheet.moc"
