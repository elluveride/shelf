// Menus blink before they act (MenuBlink.qml): whatever is clicked or pressed meanwhile, a command runs once or not at all.
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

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
};

QTEST_MAIN(TestMenuBlink)
#include "tst_menublink.moc"
