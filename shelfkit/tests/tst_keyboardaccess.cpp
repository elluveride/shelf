// KeyboardAccess: Tab reaches what can be clicked and nothing else, Space clicks it once, names come from what is on it.
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include "keyboardaccess.h"
#include "providers.h"

using namespace Qt::StringLiterals;

static const char kQml[] = R"(
import QtQuick
import ShelfKit
Window {
    id: win
    visible: true; width: 400; height: 300
    property string log
    property bool sheet: false
    property alias field: field
    property alias files: files
    MouseArea { anchors.fill: parent; onClicked: win.log += "outside " }          // a click anywhere else
    Rectangle { id: one; x: 10; y: 10; width: 60; height: 24; radius: 12; Text { text: "Save <b>All</b>" } TapHandler { onTapped: win.log += "one " } }
    Item { x: 80; y: 10; width: 24; height: 24; SFSymbol { name: "xmark" } MouseArea { anchors.fill: parent; onClicked: win.log += "two " } }
    Item { x: 110; y: 10; width: 24; height: 24; visible: false; TapHandler { onTapped: win.log += "hidden " } }
    Item { x: 140; y: 10; width: 24; height: 24; Text { text: "off" } TapHandler { enabled: false } }
    Item { x: 170; y: 10; width: 24; height: 24; Text { text: "right" } TapHandler { acceptedButtons: Qt.RightButton } }
    TextInput { id: field; x: 10; y: 50; width: 100; height: 20; focus: true; Keys.onEscapePressed: win.log += "cancel "; Keys.onReturnPressed: win.log += "default " }
    Item {   // a row that is a button and has one
        x: 10; y: 80; width: 200; height: 24
        Text { text: "Row" }
        TapHandler { onTapped: win.log += "row " }
        Rectangle { x: 90; width: 30; height: 24; property bool checked: true; property string toolTip: "Inner"; TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: win.log += "inner " } }
    }
    Flickable {
        x: 10; y: 110; width: 100; height: 40; contentHeight: 200; clip: true
        Item { y: 10; width: 90; height: 20; Text { text: "near" } TapHandler { onTapped: win.log += "near " } }
        Item { y: 25; width: 90; height: 24; Text { text: "edge" } TapHandler { onTapped: win.log += "edge " } }
        Item { y: 160; width: 90; height: 20; Text { text: "far" } TapHandler { onTapped: win.log += "far " } }
    }
    ListView {
        id: files
        x: 200; y: 110; width: 100; height: 100; model: 3
        delegate: Item { required property int index; width: 100; height: 20; Text { text: "file" + index } TapHandler { onTapped: win.log += "file " } }
    }
    Rectangle {
        visible: win.sheet; anchors.fill: parent; color: "#80000000"
        MouseArea { anchors.fill: parent }
        Rectangle { x: 100; y: 100; width: 60; height: 24; Text { text: "OK" } TapHandler { onTapped: win.log += "ok " } }
    }
}
)";

class TestKeyboardAccess : public QObject
{
    Q_OBJECT
    QQmlEngine m_engine;
    QScopedPointer<QQuickWindow> m_win;

    QStringList names()
    {
        QStringList out;
        for (const auto &c : KeyboardAccess::controls(m_win.data())) if (c.tab) out << (c.own ? u"*"_s : c.name);
        return out;
    }
    QString log() { const QString s = m_win->property("log").toString(); m_win->setProperty("log", QString()); return s; }
    QQuickItem *ring() { return m_win->contentItem()->findChild<QQuickItem *>(u"focusRing"_s, Qt::FindDirectChildrenOnly); }

private Q_SLOTS:
    void initTestCase() { ShelfKit::registerImageProviders(&m_engine); }
    void init()
    {
        QQmlComponent c(&m_engine);
        c.setData(kQml, QUrl());
        m_win.reset(qobject_cast<QQuickWindow *>(c.create()));
        QVERIFY2(m_win, qPrintable(c.errorString()));
        QVERIFY(QTest::qWaitForWindowActive(m_win.data()));
    }

    void whatIsAControl()
    {
        QCOMPARE(names(), (QStringList{u"Save All"_s, u"Close"_s, u"*"_s, u"Row"_s, u"Inner"_s, u"near"_s, u"edge"_s, u"file0"_s, u"file1"_s, u"file2"_s}));
        m_win->property("files").value<QQuickItem *>()->setFocus(true);   // its rows are the arrows' now
        QVERIFY(!names().contains(u"file0"_s));
        m_win->setProperty("sheet", true);                                // what lies under it can't be reached
        QCOMPARE(names(), QStringList{u"OK"_s});
    }

    void tabAndSpace()
    {
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QVERIFY(ring() && ring()->isVisible());
        QString all;
        QStringList seen;
        for (int i = 0; i < 12; ++i) {
            seen << KeyboardAccess::nameOf(m_win->activeFocusItem());
            if (!m_win->activeFocusItem()->inherits("QQuickTextInput"))
                QTest::keyClick(m_win.data(), Qt::Key_Space);
            all += log();
            QTest::keyClick(m_win.data(), Qt::Key_Tab);
        }
        for (const char *w : {"one ", "two ", "row ", "inner ", "near ", "edge "})
            QVERIFY2(all.contains(QLatin1StringView(w)), qPrintable(all + seen.join(u'|')));
        for (const char *w : {"outside", "hidden"})
            QVERIFY2(!all.contains(QLatin1StringView(w)), qPrintable(all));
        QVERIFY2(!all.contains(u"one one"_s), qPrintable(all));
    }

    void navigationOff()   // System Settings > Keyboard > Keyboard navigation
    {
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").contains(u"access-test"_s));   // never the developer's own settings
        auto *behavior = m_engine.singletonInstance<QObject *>("ShelfKit", "TextBehavior");
        QVERIFY(behavior && behavior->property("keyboardNavigation").toBool());   // on unless somebody turns it off
        behavior->setProperty("keyboardNavigation", false);
        auto *field = m_win->property("field").value<QQuickItem *>();
        field->forceActiveFocus();
        for (int i = 0; i < 12; ++i) {
            QTest::keyClick(m_win.data(), Qt::Key_Tab);
            const QQuickItem *on = m_win->activeFocusItem();
            QVERIFY2(on->inherits("QQuickTextInput") || on->inherits("QQuickTextEdit") || on->inherits("QQuickItemView"), on->metaObject()->className());
        }
        behavior->setProperty("keyboardNavigation", true);
        field->forceActiveFocus();
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QVERIFY(!m_win->activeFocusItem()->inherits("QQuickTextInput"));
    }

    void ringFollowsAndGoes()
    {
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QQuickItem *on = m_win->activeFocusItem();
        QVERIFY(ring());
        QVERIFY(ring()->mapRectToScene(QRectF(0, 0, ring()->width(), ring()->height())).contains(on->mapRectToScene(QRectF(0, 0, on->width(), on->height())).center()));
        QTest::mouseClick(m_win.data(), Qt::LeftButton, {}, QPoint(350, 280));
        QVERIFY(!ring()->isVisible());
        QCOMPARE(m_win->activeFocusItem(), m_win->property("field").value<QQuickItem *>());   // typing goes on where it was
    }

    void typingGoesBackToTheField()
    {
        auto *field = m_win->property("field").value<QQuickItem *>();
        QCOMPARE(m_win->activeFocusItem(), field);
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QVERIFY(m_win->activeFocusItem() != field);
        QTest::keyClick(m_win.data(), Qt::Key_A);
        QCOMPARE(m_win->activeFocusItem(), field);
        QCOMPARE(field->property("text").toString(), u"a"_s);
        QTest::keyClick(m_win.data(), Qt::Key_Space);   // and Space is a space there
        QCOMPARE(field->property("text").toString(), u"a "_s);
        QCOMPARE(log(), QString());
    }

    void escapeAndReturnAreForTheWindow()   // a dialog's Cancel and default button, also after a Tab
    {
        for (const auto &[key, what] : {std::pair(Qt::Key_Escape, u"cancel "_s), std::pair(Qt::Key_Return, u"default "_s)}) {
            QTest::keyClick(m_win.data(), Qt::Key_Tab);
            QVERIFY(!m_win->activeFocusItem()->inherits("QQuickTextInput"));
            QTest::keyClick(m_win.data(), key);
            QCOMPARE(log(), what);
        }
    }

    void arrows()
    {
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        for (int i = 0; i < 12 && KeyboardAccess::nameOf(m_win->activeFocusItem()) != u"file0"; ++i) QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QTest::keyClick(m_win.data(), Qt::Key_Down);
        QTest::keyClick(m_win.data(), Qt::Key_Down);
        QTest::keyClick(m_win.data(), Qt::Key_Down);   // the last one: stays
        QCOMPARE(KeyboardAccess::nameOf(m_win->activeFocusItem()), u"file2"_s);
        QTest::keyClick(m_win.data(), Qt::Key_Up);
        QCOMPARE(KeyboardAccess::nameOf(m_win->activeFocusItem()), u"file1"_s);
        QTest::keyClick(m_win.data(), Qt::Key_Space);
        QCOMPARE(log(), u"file "_s);
        QTest::keyClick(m_win.data(), Qt::Key_Tab);     // the list is one stop
        QVERIFY(!KeyboardAccess::nameOf(m_win->activeFocusItem()).startsWith(u"file"));
    }

    void backAndGone()
    {
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        const QPointer<QQuickItem> first = m_win->activeFocusItem();
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QTest::keyClick(m_win.data(), Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(m_win->activeFocusItem(), first);
        m_win.reset();   // with the ring in it
        init();
        QTest::keyClick(m_win.data(), Qt::Key_Tab);
        QVERIFY(ring());
    }
};

QTEST_MAIN(TestKeyboardAccess)
#include "tst_keyboardaccess.moc"
