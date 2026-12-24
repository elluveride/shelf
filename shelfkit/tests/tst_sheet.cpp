// Sheet.qml: closed while it still opens, and opened again while it closes, the panel never jumps in size
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

class TestSheet : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void turnedRoundWithoutAJump()
    {
        QQmlEngine engine;
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport ShelfKit\nWindow { visible: true; width: 600; height: 400\n"
                  " property alias sheet: s; Sheet { id: s; anchors.fill: parent; panelWidth: 200; panelHeight: 100 } }", QUrl());
        QScopedPointer<QObject> win(c.create());
        QVERIFY2(win, qPrintable(c.errorString()));
        auto *sheet = win->property("sheet").value<QQuickItem *>();
        auto *frame = sheet->property("panel").value<QQuickItem *>()->parentItem();
        // the change of `open` itself must not change the size of a panel that is in sight
        const auto turn = [&](bool open) {
            const qreal before = frame->scale();
            sheet->setProperty("open", open);
            return std::abs(frame->scale() - before);
        };
        sheet->setProperty("open", true);
        QTRY_VERIFY(sheet->property("p").toReal() > 0.1);
        const qreal half = sheet->property("p").toReal();
        QVERIFY(half < 0.95 && frame->scale() < 0.999);
        QVERIFY(turn(false) < 0.0005);
        QTRY_VERIFY(sheet->property("p").toReal() < half);
        QVERIFY(turn(true) < 0.0005);
        QTRY_COMPARE(sheet->property("p").toReal(), 1.0);
        QTRY_COMPARE(frame->scale(), 1.0);
        QCOMPARE(turn(false), 0.0);
        QTRY_VERIFY(!sheet->property("shown").toBool());
    }
};
QTEST_MAIN(TestSheet)
#include "tst_sheet.moc"
