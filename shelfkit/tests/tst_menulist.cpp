// Menus inside windows (MenuList.qml): names, arrows of a long menu, press-drag-release, the current item over a pop-up button,
// and the way to a submenu (MenuAim.qml).
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

using namespace Qt::StringLiterals;

class TestMenuList : public QObject
{
    Q_OBJECT
    QQmlEngine m_engine;

    std::unique_ptr<QObject> make(const QByteArray &body)
    {
        QQmlComponent c(&m_engine);
        c.setData("import QtQuick\nimport QtQuick.Window\nimport ShelfKit\nimport \"file://" SETTINGS_CONTROLS "\"\n" + body, QUrl(u"file://" SETTINGS_CONTROLS "/inline.qml"_s));
        std::unique_ptr<QObject> o(c.create());
        if (!o) qWarning("%s", qPrintable(c.errorString()));
        return o;
    }
    static QByteArray options(int n)
    {
        QByteArray all;
        for (int i = 0; i < n; ++i) all += "{ value: " + QByteArray::number(i) + ", text: 'Item " + QByteArray::number(i) + "' },";
        return "[" + all + "]";
    }
    static QObject *popup(QObject *w)
    {
        for (QObject *o : w->findChildren<QObject *>()) if (o->inherits("QQuickPopup")) return o;
        return nullptr;
    }
    static QQuickItem *list(QObject *w) { return popup(w)->property("contentItem").value<QQuickItem *>(); }

private Q_SLOTS:
    void typing()
    {
        const auto o = make("MenuTyping { property var names: ['Open', 'Show View Options', '', 'Share', 'Show', 'Go to Folder', 'Get Info'] ; property int at: -1; function type(s) { for (const c of s) at = find(c, names, at); return at } }");
        QVERIFY(o);
        const auto type = [&](const QString &s) { QVariant r; QMetaObject::invokeMethod(o.get(), "type", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, s)); return r.toInt(); };
        const auto fresh = [&] { QMetaObject::invokeMethod(o.get(), "forget"); o->setProperty("at", -1); };
        QCOMPARE(type(u"sha"_s), 3);
        fresh();
        QCOMPARE(type(u"s"_s), 1);
        QCOMPARE(type(u"s"_s), 3);   // the same letter again: the next one
        QCOMPARE(type(u"s"_s), 4);
        fresh();
        QCOMPARE(type(u"go"_s), 5);
        QVariant space;
        QMetaObject::invokeMethod(o.get(), "wantsSpace", Q_RETURN_ARG(QVariant, space), Q_ARG(QVariant, o->property("names")));
        QVERIFY(space.toBool());
        fresh();
        QCOMPARE(type(u"x"_s), -1);
    }

    void aim()
    {
        const auto o = make("MenuAim { property int settledTimes: 0; onSettled: ++settledTimes; function go(x, y) { return heading(x, y, { x: 200, y: 100, width: 200, height: 300 }) } }");
        QVERIFY(o);
        const auto go = [&](double x, double y) { QVariant r; QMetaObject::invokeMethod(o.get(), "go", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, x), Q_ARG(QVariant, y)); return r.toBool(); };
        go(100, 110);
        QVERIFY(go(110, 122));       // down and to the right, at the submenu
        QVERIFY(go(120, 134));
        QTRY_COMPARE(o->property("settledTimes").toInt(), 1);   // and stopped there
        QMetaObject::invokeMethod(o.get(), "reset");
        go(100, 110);
        QVERIFY(!go(100, 134));      // straight down: to the next row
        QMetaObject::invokeMethod(o.get(), "reset");
        go(100, 110);
        QVERIFY(!go(90, 120));       // away from it
    }

    void currentItemOverTheButton_data()
    {
        QTest::addColumn<int>("n");
        QTest::addColumn<int>("current");
        QTest::newRow("first") << 6 << 0;
        QTest::newRow("last") << 6 << 5;
        QTest::newRow("long, middle") << 60 << 30;
        QTest::newRow("long, near the start") << 60 << 14;
    }
    void currentItemOverTheButton()
    {
        QFETCH(int, n);
        QFETCH(int, current);
        const auto o = make("Window { width: 400; height: 600; visible: true; PopupButton { objectName: 'b'; x: 100; y: 300; options: " + options(n) + "; value: " + QByteArray::number(current) + " } }");
        auto *w = qobject_cast<QQuickWindow *>(o.get());
        QVERIFY(w && QTest::qWaitForWindowExposed(w));
        QMetaObject::invokeMethod(popup(w), "open");
        QTRY_VERIFY(popup(w)->property("opened").toBool());
        QVariant row;
        QMetaObject::invokeMethod(list(w), "rowItem", Q_RETURN_ARG(QVariant, row), Q_ARG(QVariant, current));
        auto *r = row.value<QQuickItem *>(), *b = w->findChild<QQuickItem *>(u"b"_s);
        QVERIFY(r && b);
        const double off = r->mapToScene({0, r->height() / 2}).y() - b->mapToScene({0, b->height() / 2}).y();
        QVERIFY2(qAbs(off) < 1.5, qPrintable(QString::number(off)));
    }

    void longMenuHasArrows()
    {
        const auto o = make("Window { width: 400; height: 300; visible: true; PopupButton { x: 100; y: 100; options: " + options(40) + "; value: 0 } }");
        auto *w = qobject_cast<QQuickWindow *>(o.get());
        QVERIFY(w && QTest::qWaitForWindowExposed(w));
        QMetaObject::invokeMethod(popup(w), "open");
        QTRY_VERIFY(popup(w)->property("opened").toBool());
        QQuickItem *l = list(w), *down = l->findChild<QQuickItem *>(u"menuDown"_s), *up = l->findChild<QQuickItem *>(u"menuUp"_s);
        QVERIFY(down && up && down->isVisible() && !up->isVisible());
        const QPoint at = down->mapToScene({down->width() / 2, down->height() / 2}).toPoint();
        QTest::mouseMove(w, at - QPoint(0, 60));
        QTest::mouseMove(w, at);
        QTRY_VERIFY(l->property("scrolled").toDouble() > 100);
        QVERIFY(up->isVisible());
        QTest::mouseMove(w, QPoint(5, 5));
        // the keyboard brings its row into sight
        QTest::keyClick(w, Qt::Key_End);
        QCOMPARE(l->property("at").toInt(), 39);
        QVERIFY(!down->isVisible());
        QTest::keyClick(w, Qt::Key_Home);
        QCOMPARE(l->property("scrolled").toDouble(), 0.0);
        for (const char c : QByteArray("item 2")) QTest::keyClick(w, c);
        QCOMPARE(l->property("at").toInt(), 2);
        QTest::keyClick(w, '3');
        QCOMPARE(l->property("at").toInt(), 23);
    }

    void pressDragRelease()
    {
        const auto o = make("Window { width: 400; height: 400; visible: true; property int got: -1; PopupButton { objectName: 'b'; x: 100; y: 100; options: " + options(6) + "; value: 0; onActivated: (v) => parent.Window.window.got = v } }");
        auto *w = qobject_cast<QQuickWindow *>(o.get());
        QVERIFY(w && QTest::qWaitForWindowExposed(w));
        auto *b = w->findChild<QQuickItem *>(u"b"_s);
        const QPoint at = b->mapToScene({b->width() / 2, b->height() / 2}).toPoint();
        const auto rowAt = [&](int i) { QVariant v; QMetaObject::invokeMethod(list(w), "rowItem", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, i)); auto *r = v.value<QQuickItem *>(); return r->mapToScene({r->width() / 2, r->height() / 2}).toPoint(); };
        // a click only opens it
        QTest::mouseClick(w, Qt::LeftButton, {}, at);
        QTRY_VERIFY(popup(w)->property("opened").toBool());
        QCOMPARE(w->property("got").toInt(), -1);
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!popup(w)->property("visible").toBool());
        // press, drag to the fourth, let go
        QTest::mousePress(w, Qt::LeftButton, {}, at);
        QTRY_VERIFY(popup(w)->property("opened").toBool());
        QTest::qWait(400);
        QTest::mouseMove(w, rowAt(1));
        QTRY_COMPARE(list(w)->property("at").toInt(), 1);
        QTest::mouseMove(w, rowAt(3));
        QTRY_COMPARE(list(w)->property("at").toInt(), 3);
        QTest::mouseRelease(w, Qt::LeftButton, {}, rowAt(3));
        QTRY_COMPARE(w->property("got").toInt(), 3);
        QTRY_VERIFY(!popup(w)->property("visible").toBool());
        // let go outside: nothing is chosen
        w->setProperty("got", -1);
        QTest::mousePress(w, Qt::LeftButton, {}, at);
        QTRY_VERIFY(popup(w)->property("opened").toBool());
        QTest::qWait(400);
        QTest::mouseMove(w, QPoint(390, 390));
        QTest::mouseRelease(w, Qt::LeftButton, {}, QPoint(390, 390));
        QTRY_VERIFY(!popup(w)->property("visible").toBool());
        QCOMPARE(w->property("got").toInt(), -1);
    }
};

QTEST_MAIN(TestMenuList)
#include "tst_menulist.moc"
