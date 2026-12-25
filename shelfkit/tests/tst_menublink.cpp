// Menus blink before they act (MenuBlink.qml): whatever is clicked or pressed meanwhile, a command runs once or not at all.
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <utility>

using namespace Qt::StringLiterals;

class TestMenuBlink : public QObject
{
    Q_OBJECT
    QQmlEngine m_engine;

    // System Settings' two menus and one like Finder's, each with the items a, b and c; `log` is what ran
    std::unique_ptr<QQuickWindow> window(const QByteArray &menu)
    {
        QQmlComponent c(&m_engine);
        c.setData("import QtQuick\nimport QtQuick.Window\nimport ShelfKit\nimport \"file://" SETTINGS_CONTROLS "\"\n"
                  "Window { id: w; width: 500; height: 400; visible: true; property string log: \"\"\n" + menu + "}",
                  QUrl(u"file://" SETTINGS_CONTROLS "/inline.qml"_s));
        std::unique_ptr<QObject> o(c.create());
        if (!o) qWarning("%s", qPrintable(c.errorString()));
        return std::unique_ptr<QQuickWindow>(qobject_cast<QQuickWindow *>(o.release()));
    }
    static QQuickItem *text(QQuickItem *in, const QString &t)
    {
        for (QQuickItem *i : in->childItems()) {
            if (i->isVisible() && i->property("text").toString() == t && i->inherits("QQuickText")) return i;
            if (QQuickItem *found = text(i, t)) return found;
        }
        return nullptr;
    }
    static QPoint middle(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); }

private Q_SLOTS:
    void once_data()
    {
        QTest::addColumn<QByteArray>("menu");
        const QByteArray three = "[{ text: \"a\", value: \"a\" }, { text: \"b\", value: \"b\" }, { text: \"c\", value: \"c\" }]";
        QTest::newRow("pop-up button") << "PopupButton { x: 200; y: 150; options: " + three + "; value: \"c\"; onActivated: (v) => w.log += v }";
        QTest::newRow("action menu") << "ActionMenu { x: 200; y: 150; actions: " + three + "; onActivated: (v) => w.log += v }";
    }
    void once()
    {
        QFETCH(QByteArray, menu);
        const auto w = window(menu);
        QVERIFY(w);
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QObject *popup = nullptr;
        for (QObject *o : w->findChildren<QObject *>()) if (o->inherits("QQuickPopup")) popup = o;
        QVERIFY(popup);
        // the second click this long after the first: in the blink, in the fade, after it
        for (const int gap : {0, 40, 90, 130, 165, 180, 200, 230, 260, 300}) {
            w->setProperty("log", QString());
            QMetaObject::invokeMethod(popup, "open");
            QTRY_VERIFY(popup->property("opened").toBool());
            QQuickItem *a = nullptr;
            QTRY_VERIFY((a = text(w->contentItem(), u"a"_s)));
            const QPoint at = middle(a), below = at + QPoint(0, int(a->parentItem()->height()));
            QTest::mouseClick(w.get(), Qt::LeftButton, {}, at);
            QTest::qWait(gap);
            QTest::mouseClick(w.get(), Qt::LeftButton, {}, at);       // the same one again, and its neighbour
            QTest::mouseClick(w.get(), Qt::LeftButton, {}, below);
            QTest::qWait(500);
            QVERIFY2(w->property("log").toString() == u"a", qPrintable(u"%1 ms: ran \"%2\""_s.arg(gap).arg(w->property("log").toString())));
            QMetaObject::invokeMethod(popup, "close");
            QTRY_VERIFY(!popup->property("visible").toBool());
        }
        // Escape while it blinks: nothing was chosen
        w->setProperty("log", QString());
        QMetaObject::invokeMethod(popup, "open");
        QTRY_VERIFY(popup->property("opened").toBool());
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(text(w->contentItem(), u"a"_s)));
        QTest::qWait(30);
        QMetaObject::invokeMethod(popup, "close");
        QTest::qWait(400);
        QCOMPARE(w->property("log").toString(), QString());
        // and the next opening works again
        QMetaObject::invokeMethod(popup, "open");
        QTRY_VERIFY(popup->property("opened").toBool());
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(text(w->contentItem(), u"b"_s)));
        QTRY_COMPARE(w->property("log").toString(), u"b"_s);
    }

    // Everything on a sheet still answers although the panel takes the press, and nothing under the sheet does
    void sheetControls()
    {
        const auto w = window(R"QML(
            Rectangle { anchors.fill: parent; TapHandler { onTapped: w.log += "UNDER " } HoverHandler { id: under } }
            Sheet { id: s; anchors.fill: parent; open: true; panelWidth: 400; panelHeight: 340; panelY: 20; onDismissed: { w.log += "dismissed "; s.open = false }
                Shortcut { sequences: ["Escape", "Meta+."]; onActivated: w.log += "escape " }
                PushButton { objectName: "push"; x: 10; y: 10; text: "Push"; onClicked: w.log += "push " }
                Switch { objectName: "switch"; x: 120; y: 10; onToggled: (v) => w.log += "switch " }
                CheckBox { objectName: "check"; x: 200; y: 10; onToggled: (v) => w.log += "check " }
                PopupButton { objectName: "popup"; x: 250; y: 10; options: [{ text: "one", value: 1 }, { text: "two", value: 2 }]; value: 1; onActivated: (v) => w.log += "popup" + v + " " }
                Rectangle { objectName: "plain"; x: 10; y: 60; width: 60; height: 20; TapHandler { onTapped: w.log += "plain " } }
                Rectangle { objectName: "area"; x: 80; y: 60; width: 60; height: 20; MouseArea { anchors.fill: parent; onClicked: w.log += "area " } }
                Rectangle { objectName: "drag"; x: 150; y: 60; width: 60; height: 20; DragHandler { target: null; onActiveChanged: if (active) w.log += "drag " } }
                Rectangle { objectName: "right"; x: 220; y: 60; width: 60; height: 20; TapHandler { acceptedButtons: Qt.RightButton; onTapped: w.log += "right " } }
                TextInput { objectName: "field"; x: 10; y: 100; width: 200; height: 20; text: "abc"; selectByMouse: true }
                Flickable { objectName: "list"; x: 10; y: 140; width: 200; height: 100; contentHeight: 600; clip: true
                    Column { Repeater { model: 30; Rectangle { width: 200; height: 20; TapHandler { onTapped: w.log += "row " } } } } }
            })QML");
        QVERIFY(w);
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QTest::qWait(600);   // it comes down first
        const auto item = [&](const char *name) { return w->findChild<QQuickItem *>(QString::fromLatin1(name)); };
        const auto log = [&] { return std::exchange(m_log, w->property("log").toString()); };
        const auto did = [&] { const QString was = m_log, now = w->property("log").toString(); (void)log(); return now.mid(was.size()).trimmed(); };
        m_log.clear();
        for (const char *name : {"push", "switch", "check", "plain", "area"}) {
            QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(item(name)));
            QCOMPARE(did(), QString::fromLatin1(name));
        }
        QTest::mouseClick(w.get(), Qt::RightButton, {}, middle(item("right")));
        QCOMPARE(did(), u"right"_s);
        const auto drag = [&](QPoint from, QPoint by) {
            QTest::mousePress(w.get(), Qt::LeftButton, {}, from);
            for (int i = 1; i <= 10; ++i) { QTest::mouseMove(w.get(), from + by * i / 10); QTest::qWait(10); }
            QTest::mouseRelease(w.get(), Qt::LeftButton, {}, from + by);
        };
        drag(middle(item("drag")), {60, 0});
        QCOMPARE(did(), u"drag"_s);
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(item("field")));
        QVERIFY(item("field")->hasActiveFocus());
        drag(item("field")->mapToScene({1, 10}).toPoint(), {80, 0});
        QCOMPARE(item("field")->property("selectedText").toString(), u"abc"_s);
        QCOMPARE(did(), QString());
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(item("list")));
        QCOMPARE(did(), u"row"_s);
        QTRY_VERIFY((QTest::wheelEvent(w.get(), item("list")->mapToScene({100, 50}), {0, -240}), item("list")->property("contentY").toReal() > 0));
        QCOMPARE(did(), QString());
        // the panel itself: nothing
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, item("list")->mapToScene({300, 50}).toPoint());
        QCOMPARE(did(), QString());
        // a menu on the sheet: its entry, and nothing else; outside and Escape close it, the sheet stays
        QObject *popup = nullptr;
        for (QObject *o : item("popup")->findChildren<QObject *>()) if (o->inherits("QQuickPopup")) popup = o;
        QVERIFY(popup);
        const auto openMenu = [&] {
            QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(item("popup")));
            return QTest::qWaitFor([&] { return popup->property("opened").toBool(); });
        };
        QVERIFY(openMenu());
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(text(w->contentItem(), u"two"_s)));
        QTRY_VERIFY(!popup->property("visible").toBool());
        QCOMPARE(did(), u"popup2"_s);
        QVERIFY(openMenu());
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(item("area")));
        QTRY_VERIFY(!popup->property("visible").toBool());
        QCOMPARE(did(), QString());
        QVERIFY(openMenu());
        QTest::keyClick(w.get(), Qt::Key_Escape);
        QTRY_VERIFY(!popup->property("visible").toBool());
        QCOMPARE(did(), QString());   // not the sheet's own Escape
        QTest::keyClick(w.get(), Qt::Key_Escape);
        QCOMPARE(did(), u"escape"_s);
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, middle(item("push")));   // and everything answers again
        QCOMPARE(did(), u"push"_s);
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, {5, 5});
        QCOMPARE(did(), u"dismissed"_s);
        QTest::qWait(600);
        QTest::mouseClick(w.get(), Qt::LeftButton, {}, {5, 5});
        QCOMPARE(did(), u"UNDER"_s);
    }

    // The menus with the keyboard alone: Tab, Space, the arrows, Return
    void byKeyboard()
    {
        const auto w = window(R"QML(
            PopupButton { id: a; objectName: "popup"; x: 200; y: 50; options: [{ text: "one", value: 1 }, { text: "two", value: 2 }, { text: "three", value: 3 }]; value: 2; onActivated: (v) => w.log += "popup" + v + " " }
            ActionMenu { objectName: "actions"; x: 200; y: 250; actions: [{ text: "x", value: "x" }, { text: "y", value: "y" }]; onActivated: (v) => w.log += v + " " })QML");
        QVERIFY(w);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w.get()));
        const auto popupOf = [&](const char *name) -> QObject * {
            for (QObject *o : w->findChild<QQuickItem *>(QString::fromLatin1(name))->findChildren<QObject *>()) if (o->inherits("QQuickPopup")) return o;
            return nullptr;
        };
        const auto key = [&](Qt::Key k) { QTest::keyClick(w.get(), k); };
        for (const auto &[name, keys, says] : {std::tuple{"popup", QList{Qt::Key_Down, Qt::Key_Return}, u"popup3 "_s}, std::tuple{"actions", QList{Qt::Key_Down, Qt::Key_Down, Qt::Key_Space}, u"y "_s}}) {
            QObject *popup = popupOf(name);
            key(Qt::Key_Tab);
            QVERIFY(w->findChild<QQuickItem *>(QString::fromLatin1(name))->hasActiveFocus());
            w->setProperty("log", QString());
            key(Qt::Key_Space);
            QTRY_VERIFY(popup->property("opened").toBool());
            for (const Qt::Key k : keys) key(k);
            QTRY_COMPARE(w->property("log").toString(), says);
            QTRY_VERIFY(!popup->property("visible").toBool());
            QVERIFY(w->findChild<QQuickItem *>(QString::fromLatin1(name))->hasActiveFocus());   // Tab goes on from there
            key(Qt::Key_Space);   // and away again
            QTRY_VERIFY(popup->property("opened").toBool());
            key(Qt::Key_Escape);
            QTRY_VERIFY(!popup->property("visible").toBool());
            QCOMPARE(w->property("log").toString(), says);
        }
    }

private:
    QString m_log;
};

QTEST_MAIN(TestMenuBlink)
#include "tst_menublink.moc"
