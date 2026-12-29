// jarvis-app-flow (run by tests/app-flow.sh inside dbus-run-session with the daemon + mock API): the Jarvis app's
// real QML against the real daemon. Asks something consequential, clicks Don't Allow on the sheet (nothing runs),
// asks again and clicks Allow (runs exactly once, in the daemon's dry run), then pins, searches and attaches a file.
#include <QDBusConnection>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/QQmlExtensionPlugin>
#include <QtQuickTest/QtQuickTest>
#include <sys/stat.h>

#include "agent.h"
#include "picture.h"
#include "providers.h"

Q_IMPORT_QML_PLUGIN(ShelfJarvisPlugin)

namespace
{
int dryRuns()
{
    QFile f(qEnvironmentVariable("JARVIS_FLOW_LOG"));
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    return QString::fromUtf8(f.readAll()).count(QStringLiteral("would run"));
}

QVariantList requests(Agent *a)
{
    QVariantList out;
    for (const auto &v : a->transcript())
        if (v.toMap().value(QStringLiteral("type")).toString() == QLatin1String("request"))
            out << v;
    return out;
}

// the visual tree: ListView/Repeater/Loader delegates aren't always QObject children of the window
void collect(QQuickItem *root, const QString &name, QList<QQuickItem *> &out)
{
    if (root->objectName() == name)
        out << root;
    for (auto *c : root->childItems())
        collect(c, name, out);
}

QList<QQuickItem *> items(QQuickWindow *w, const QString &name)
{
    QList<QQuickItem *> out;
    collect(w->contentItem(), name, out);
    return out;
}

QQuickItem *visibleButton(QQuickWindow *w, const QString &name)
{
    for (auto *it : items(w, name))
        if (it->isVisible() && it->width() > 0)
            return it;
    return nullptr;
}

bool armed(QQuickItem *button)   // the sheet it is on takes Allow by now
{
    for (QQuickItem *i = button; i; i = i->parentItem())
        if (const QVariant v = i->property("armed"); v.isValid())
            return v.toBool();
    return false;
}

void click(QQuickWindow *w, QQuickItem *it)
{
    // The transcript scrolls to its end while the sheet zooms in, and a new transcript rebuilds its rows: click once the
    // button has stopped moving (a click within milliseconds hit where it had been).
    const QString name = it->objectName();
    QPointF c, last(-1, -1);
    for (int still = 0, tries = 0; still < 5 && tries < 100; ++tries) {
        QQuickTest::qWaitForPolish(w);
        QTest::qWait(20);
        it = visibleButton(w, name);
        if (!it) {
            still = 0;
            continue;
        }
        c = it->mapToScene(QPointF(it->width() / 2, it->height() / 2));
        still = c == last ? still + 1 : 0;
        last = c;
    }
    QVERIFY2(it, qPrintable(name + QStringLiteral(" went away")));
    QTest::mouseClick(w, Qt::LeftButton, {}, c.toPoint());
}
}

// The shell's part of "+" > Take Screenshot: the area selector and its answer
class ShellStandIn : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Shell")
public:
    QList<int> asked;
public Q_SLOTS:
    Q_SCRIPTABLE void Screenshot(int kind) { asked << kind; }
    Q_SCRIPTABLE bool ActivateApp(const QString &app) { return app == QLatin1String("org.shelf.jarvis"); }
Q_SIGNALS:
    Q_SCRIPTABLE void ScreenshotDone(const QString &file);
};

class TestJarvisApp : public QObject
{
    Q_OBJECT
    QQmlApplicationEngine *m_engine = nullptr;
    QQuickWindow *m_win = nullptr;
    Agent *m_agent = nullptr;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY2(!qEnvironmentVariable("JARVIS_FLOW_LOG").isEmpty(), "run through tests/app-flow.sh");
        m_engine = new QQmlApplicationEngine(this);
        ShelfKit::registerImageProviders(m_engine);
        m_engine->addImageProvider(QStringLiteral("attached"), new AttachedPictures);
        m_engine->loadFromModule(QStringLiteral("ShelfJarvis"), QStringLiteral("Main"));
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
        QVERIFY(m_win);
        m_agent = m_engine->singletonInstance<Agent *>(QStringLiteral("ShelfJarvis"), QStringLiteral("Agent"));
        QVERIFY(m_agent);
        QTRY_VERIFY_WITH_TIMEOUT(m_agent->daemonRunning(), 5000);
        QVERIFY(QTest::qWaitForWindowExposed(m_win));
    }

    void denyThenAllow()
    {
        QSignalSpy finished(m_agent, &Agent::finished);
        m_agent->send(QStringLiteral("Clean up the old screenshots on my Desktop"));
        QTRY_COMPARE_WITH_TIMEOUT(requests(m_agent).size(), 1, 10000);
        const auto req = requests(m_agent).constFirst().toMap();
        QVERIFY(req.value(QStringLiteral("command")).toString().startsWith(QLatin1String("find ~/Desktop")));
        QTRY_VERIFY_WITH_TIMEOUT(visibleButton(m_win, QStringLiteral("jarvisDeny")), 5000);
        // the sheet shows the exact command
        bool shown = false;
        for (auto *it : items(m_win, QStringLiteral("jarvisCommand")))
            shown = shown || it->property("text").toString() == req.value(QStringLiteral("command")).toString();
        QVERIFY(shown);
        QTest::qWait(200);
        QCOMPARE(dryRuns(), 0);   // nothing ran while the sheet waited
        click(m_win, visibleButton(m_win, QStringLiteral("jarvisDeny")));
        QTRY_VERIFY_WITH_TIMEOUT(finished.size() >= 1, 10000);
        QCOMPARE(dryRuns(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(requests(m_agent).constFirst().toMap().value(QStringLiteral("state")).toString(),
                                  QStringLiteral("denied"), 5000);

        const QString cid = m_agent->currentId();
        QVERIFY(!cid.isEmpty());
        m_agent->send(QStringLiteral("Please delete the old screenshots"));
        QTRY_COMPARE_WITH_TIMEOUT(requests(m_agent).size(), 2, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(visibleButton(m_win, QStringLiteral("jarvisAllow")), 5000);
        QTRY_VERIFY(armed(visibleButton(m_win, QStringLiteral("jarvisAllow"))));   // it takes no press at once
        click(m_win, visibleButton(m_win, QStringLiteral("jarvisAllow")));
        QTRY_COMPARE_WITH_TIMEOUT(dryRuns(), 1, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(finished.size() >= 2, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(requests(m_agent).last().toMap().value(QStringLiteral("state")).toString(),
                                  QStringLiteral("allowed"), 5000);
        QCOMPARE(m_agent->currentId(), cid);   // follow-up stayed in the same conversation
        QCOMPARE(dryRuns(), 1);
    }

    void historyPinAndSearch()
    {
        const QString cid = m_agent->currentId();
        QTRY_VERIFY_WITH_TIMEOUT(!m_agent->conversations().isEmpty(), 5000);
        m_agent->setPinnedFor(cid, true);
        QTRY_VERIFY_WITH_TIMEOUT(m_agent->conversations().constFirst().toMap().value(QStringLiteral("pinned")).toBool(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!items(m_win, QStringLiteral("section-Pinned")).isEmpty(), 5000);
        m_agent->newConversation();
        QVERIFY(m_agent->transcript().isEmpty());
        m_agent->setQuery(QStringLiteral("screenshots"));
        QTRY_COMPARE_WITH_TIMEOUT(m_agent->conversations().size(), 1, 5000);
        m_agent->setQuery(QStringLiteral("no such words anywhere"));
        QTRY_COMPARE_WITH_TIMEOUT(m_agent->conversations().size(), 0, 5000);
        m_agent->setQuery(QString());
        m_agent->open(cid);
        QTRY_VERIFY_WITH_TIMEOUT(requests(m_agent).size() == 2, 5000);   // reloaded from the daemon's history
        QCOMPARE(requests(m_agent).constFirst().toMap().value(QStringLiteral("state")).toString(), QStringLiteral("denied"));
    }

    void askAboutFiles()
    {
        QSignalSpy finished(m_agent, &Agent::finished);
        m_agent->newConversation();
        // a WebP (4 x 3, lossless): Qt has no decoder for it here, the thumbnail and what Jarvis gets come from libwebp
        QTemporaryDir dir;
        const QString webp = dir.filePath(QStringLiteral("a #1 50%?.webp"));
        const QByteArray bytes = QByteArray::fromBase64("UklGRh4AAABXRUJQVlA4TBEAAAAvA4AAAAdQjyLXo/+BiOh/AAA=");
        QFile file(webp);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
        file.close();
        QVERIFY(isPicture(webp));
        const QImage sent = QImage::fromData(pictureForJarvis(webp));
        QCOMPARE(sent.size(), QSize(4, 3));
        QCOMPARE(sent.pixelColor(1, 1), QColor(200, 30, 30));
        m_agent->attach({webp});
        QCOMPARE(m_agent->attachments().size(), 1);
        QList<QQuickItem *> thumb;
        QTRY_VERIFY((thumb.clear(), collect(m_win->contentItem(), QStringLiteral("attachmentPicture"), thumb), !thumb.isEmpty()));
        QTRY_COMPARE(thumb.first()->property("status").toInt(), 1);   // Image.Ready
        m_agent->removeAttachment(0);
        QFile half(dir.filePath(QStringLiteral("half.webp")));
        QVERIFY(half.open(QIODevice::WriteOnly) && half.write(bytes.first(24)) == 24);
        half.close();
        QVERIFY(pictureForJarvis(half.fileName()).isEmpty());
        // 16383 x 16383 in 38 bytes; an SVG that takes for ever, called .png; a pipe nobody writes to
        QFile bomb(dir.filePath(QStringLiteral("bomb.webp")));
        QVERIFY(bomb.open(QIODevice::WriteOnly));
        bomb.write(QByteArray::fromBase64("UklGRh4AAABXRUJQVlA4TBEAAAAv/r//DwdQiirUo/+BiOh/AAA="));
        bomb.close();
        QVERIFY(pictureForJarvis(bomb.fileName()).isEmpty());
        QFile svg(dir.filePath(QStringLiteral("svg.png")));
        QVERIFY(svg.open(QIODevice::WriteOnly));
        svg.write("<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"9\" height=\"9\"><g id=\"a0\"><rect width=\"1\" height=\"1\"/></g>");
        for (int i = 1; i < 40; ++i)
            svg.write(QStringLiteral("<g id=\"a%1\"><use xlink:href=\"#a%2\"/><use xlink:href=\"#a%2\"/></g>").arg(i).arg(i - 1).toLatin1());
        svg.write("<use xlink:href=\"#a39\"/></svg>");
        svg.close();
        QVERIFY(pictureForJarvis(svg.fileName()).isEmpty());
        const QString pipe = dir.filePath(QStringLiteral("pipe.png"));
        QCOMPARE(::mkfifo(qPrintable(pipe), 0600), 0);
        QVERIFY(pictureForJarvis(pipe).isEmpty());

        m_agent->attach({qEnvironmentVariable("JARVIS_FLOW_FILE")});
        QCOMPARE(m_agent->attachments().size(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(visibleButton(m_win, QStringLiteral("attachment-0")), 3000);
        m_agent->send(QStringLiteral("What's in this file?"));
        QTRY_VERIFY_WITH_TIMEOUT(finished.size() >= 1, 10000);
        QVERIFY(m_agent->attachments().isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(m_agent->tainted(), 5000);   // the daemon's record says outside content
        const auto first = m_agent->transcript().constFirst().toMap();
        QCOMPARE(first.value(QStringLiteral("files")).toStringList().size(), 1);
        QCOMPARE(dryRuns(), 1);
    }

    void plusMenu()
    {
        m_agent->newConversation();
        QQuickItem *plus = visibleButton(m_win, QStringLiteral("plusButton"));
        QVERIFY(plus);
        QObject *menu = m_win->findChild<QObject *>(QStringLiteral("plusMenu"));
        QVERIFY(menu);
        click(m_win, plus);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());

        // without a shell nothing comes back: the window does
        QTemporaryDir dir;
        const QString shot = dir.filePath(QStringLiteral("Screenshot 1.png"));
        QImage picture(8, 6, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(shot));
        m_agent->attachScreenshot();
        QCOMPARE(m_win->visibility(), QWindow::Minimized);
        QTRY_VERIFY_WITH_TIMEOUT(m_win->visibility() != QWindow::Minimized, 8000);
        QVERIFY(m_agent->attachments().isEmpty());

        ShellStandIn shell;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("shell"));
        QVERIFY(bus.registerObject(QStringLiteral("/Shell"), &shell, QDBusConnection::ExportScriptableContents));
        QVERIFY(bus.registerService(QStringLiteral("org.shelf.Shell")));
        // given up
        m_agent->attachScreenshot();
        QTRY_COMPARE(shell.asked, QList<int>{4});
        QCOMPARE(m_win->visibility(), QWindow::Minimized);
        Q_EMIT shell.ScreenshotDone(QString());
        QTRY_VERIFY(m_win->visibility() != QWindow::Minimized);
        QVERIFY(m_agent->attachments().isEmpty());
        // taken
        m_agent->attachScreenshot();
        QTRY_COMPARE(shell.asked.size(), 2);
        Q_EMIT shell.ScreenshotDone(shot);
        QTRY_VERIFY(m_win->visibility() != QWindow::Minimized);
        QCOMPARE(m_agent->attachments(), QStringList{shot});
        m_agent->clearAttachments();
        // one the user takes with the keyboard is not ours
        Q_EMIT shell.ScreenshotDone(shot);
        QTest::qWait(200);
        QVERIFY(m_agent->attachments().isEmpty());
        // the shell stops under its selector
        m_agent->attachScreenshot();
        QTRY_COMPARE(shell.asked.size(), 3);
        QVERIFY(bus.unregisterService(QStringLiteral("org.shelf.Shell")));
        QTRY_VERIFY(m_win->visibility() != QWindow::Minimized);
        QDBusConnection::disconnectFromBus(QStringLiteral("shell"));
    }

    void cards()
    {
        QSignalSpy finished(m_agent, &Agent::finished);
        m_agent->newConversation();
        m_agent->send(QStringLiteral("remind me"));
        QTRY_VERIFY_WITH_TIMEOUT(finished.size() >= 1, 10000);
        const auto reminder = [this] {
            for (const auto &v : m_agent->transcript())
                if (v.toMap().value(QStringLiteral("type")).toString() == QLatin1String("card"))
                    return v.toMap().value(QStringLiteral("data")).toMap().value(QStringLiteral("reminders")).toList().value(0).toMap();
            return QVariantMap{};
        };
        QCOMPARE(reminder().value(QStringLiteral("text")).toString(), QStringLiteral("Call the dentist"));
        QTRY_VERIFY(visibleButton(m_win, QStringLiteral("cardRow-0")));
        QVERIFY(!reminder().value(QStringLiteral("done")).toBool());
        click(m_win, visibleButton(m_win, QStringLiteral("cardRow-0")));   // ticked in the daemon, which answers with the card
        QTRY_VERIFY_WITH_TIMEOUT(reminder().value(QStringLiteral("done")).toBool(), 5000);
        const QString cid = m_agent->currentId();
        m_agent->newConversation();
        m_agent->open(cid);
        QTRY_VERIFY_WITH_TIMEOUT(reminder().value(QStringLiteral("done")).toBool(), 5000);   // and kept

        // what a card shows is text from outside: never markup
        const QString evil = QStringLiteral("<b>bold</b><img src='file:///etc/passwd'>");
        const QString json = QStringLiteral(R"({"type":"card","id":"w","kind":"windows","data":{"windows":[{"id":"1","app":"Terminal","appId":"org.shelf.terminal","title":"%1"}],"more":2}})").arg(evil);
        QVERIFY(QMetaObject::invokeMethod(m_agent, "onCard", Q_ARG(QString, cid), Q_ARG(QString, json)));
        const auto line = [this, &evil] {
            QQuickItem *found = nullptr;
            const std::function<void(QQuickItem *)> look = [&](QQuickItem *i) {
                if (i->property("text").toString() == evil)
                    found = i;
                for (auto *c : i->childItems())
                    look(c);
            };
            look(m_win->contentItem());
            return found;
        };
        QTRY_VERIFY(line());
        QCOMPARE(line()->property("textFormat").toInt(), int(Qt::PlainText));

        // the same id again changes the card, and the switch says what is
        const QString on = QStringLiteral(R"({"type":"card","id":"s","kind":"setting","data":{"setting":"dark_mode","label":"Dark Mode","on":%1}})");
        const auto count = m_agent->transcript().size();
        for (const char *state : {"true", "false"}) {
            QVERIFY(QMetaObject::invokeMethod(m_agent, "onCard", Q_ARG(QString, cid), Q_ARG(QString, on.arg(QLatin1String(state)))));
            QCOMPARE(m_agent->transcript().size(), count + 1);
            QTRY_VERIFY(visibleButton(m_win, QStringLiteral("cardSwitch")));
            QTRY_COMPARE(visibleButton(m_win, QStringLiteral("cardSwitch"))->property("checked").toBool(), state[0] == 't');
        }
    }

    // a calendar file: shown, added after a click, and taken back
    void calendarFile()
    {
        QTemporaryDir dir;
        const auto open = [&](const char *title) {
            QFile f(dir.filePath(QStringLiteral("team.ics")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART:20310305\r\nSUMMARY:") + title + "\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nUID:2\r\nDTSTART:20310306\r\nSUMMARY:Same\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
            f.close();
            m_agent->openCalendarFiles({f.fileName()});
        };
        const auto kind = [this] { return m_agent->calendar().value(QStringLiteral("kind")).toString(); };
        const auto press = [this](const char *name) {
            QTRY_VERIFY_WITH_TIMEOUT(visibleButton(m_win, QString::fromLatin1(name)), 5000);
            QTest::qWait(500);      // the sheet has come down
            click(m_win, visibleButton(m_win, QString::fromLatin1(name)));
        };
        open("Meet");
        press("calendarAdd");
        QTRY_COMPARE_WITH_TIMEOUT(kind(), QStringLiteral("added"), 5000);
        press("calendarDone");
        QTRY_COMPARE(kind(), QString());
        m_agent->undoCalendar();        // put away: nothing to undo here
        QTest::qWait(300);
        QCOMPARE(kind(), QString());
        open("Meet (moved)");
        press("calendarAdd");
        QTRY_COMPARE_WITH_TIMEOUT(kind(), QStringLiteral("added"), 5000);
        press("calendarUndo");
        QTRY_COMPARE_WITH_TIMEOUT(kind(), QStringLiteral("undone"), 5000);
        QCOMPARE(m_agent->calendar().value(QStringLiteral("restored")).toInt(), 1);
        QVERIFY(!visibleButton(m_win, QStringLiteral("calendarUndo")));
        press("calendarDone");
        m_agent->openEvent(QStringLiteral("1"));
        QTRY_COMPARE_WITH_TIMEOUT(m_agent->calendar().value(QStringLiteral("title")).toString(), QStringLiteral("Meet"), 5000);
        m_agent->closeCalendar();
    }

    // the calendar's rows only say what is on; a note's row opens it. Both are text from outside
    void eventsAndNotes()
    {
        QQmlEngine engine;
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport ShelfJarvis\nWindow { visible: true; width: 420; height: 300; property alias card: shown\n"
                  "JarvisCard { id: shown; height: implicitHeight } }", {});
        QScopedPointer<QObject> made(c.create());
        QVERIFY2(made, qPrintable(c.errorString()));
        auto *win = qobject_cast<QQuickWindow *>(made.data());
        auto *card = made->property("card").value<QQuickItem *>();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QSignalSpy used(card, SIGNAL(used(QString)));
        const auto show = [&](const char *json) { card->setProperty("item", QJsonDocument::fromJson(json).object().toVariantMap()); };
        show(R"({"id":"e","kind":"events","data":{"events":[{"id":1,"title":"<b>Practice</b>","when":"today at 15:00","place":"Field"},{"id":2,"title":"Trip","when":"Friday, all day","place":""}],"more":0}})");
        QTRY_COMPARE(items(win, QStringLiteral("cardRow-1")).size(), 1);
        auto *row = visibleButton(win, QStringLiteral("cardRow-0"));
        QCOMPARE(row->property("head").toString(), QStringLiteral("<b>Practice</b>"));
        QCOMPARE(row->property("line").toString(), QStringLiteral("today at 15:00 \u00b7 Field"));
        QCOMPARE(visibleButton(win, QStringLiteral("cardRow-1"))->property("line").toString(), QStringLiteral("Friday, all day"));
        QVERIFY(!row->property("activeFocusOnTab").toBool());
        QTest::mouseClick(win, Qt::LeftButton, {}, row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QCOMPARE(used.size(), 0);
        show(R"({"id":"n","kind":"notes","data":{"notes":[{"name":"Lab","path":"/home/x/Documents/Notes/Lab.txt","when":"today"}],"more":0}})");
        QTRY_COMPARE(items(win, QStringLiteral("cardRow-1")).size(), 0);
        QVERIFY(card->property("leaves").toBool());
        row = visibleButton(win, QStringLiteral("cardRow-0"));
        QTest::mouseClick(win, Qt::LeftButton, {}, row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QTRY_COMPARE(used.size(), 1);
        QCOMPARE(used.at(0).at(0).toString(), QStringLiteral("open:/home/x/Documents/Notes/Lab.txt"));
    }

    // Spotlight shows the same card on glass that is dark in both appearances: white ink, and a click is handed on
    void cardOnGlass()
    {
        QQmlEngine engine;
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport ShelfJarvis\nWindow { visible: true; width: 420; height: 300; property alias card: shown\n"
                  "JarvisCard { id: shown; onGlass: true; height: implicitHeight\n"
                  "item: ({ id: 'r', kind: 'reminders', data: { reminders: [{ id: 7, text: 'Stretch', when: 'today at 18:00', done: false }], more: 0 } }) } }", {});
        QScopedPointer<QObject> made(c.create());
        QVERIFY2(made, qPrintable(c.errorString()));
        auto *win = qobject_cast<QQuickWindow *>(made.data());
        auto *card = made->property("card").value<QQuickItem *>();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QTRY_VERIFY(visibleButton(win, QStringLiteral("cardRow-0")));
        QPointer<QQuickItem> row = visibleButton(win, QStringLiteral("cardRow-0"));
        QCOMPARE(card->property("ink").value<QColor>(), QColor(Qt::white));
        QVERIFY(!card->property("leaves").toBool());
        QSignalSpy used(card, SIGNAL(used(QString)));
        click(win, row);
        QCOMPARE(used.size(), 1);
        QCOMPARE(used.at(0).at(0).toString(), QStringLiteral("done:7"));
        row->forceActiveFocus();
        auto item = card->property("item").value<QJSValue>().toVariant().toMap();
        item[QStringLiteral("data")] = QVariantMap{{QStringLiteral("reminders"), QVariantList{QVariantMap{{QStringLiteral("id"), 7}, {QStringLiteral("text"), QStringLiteral("Stretch")}, {QStringLiteral("done"), true}}}}};
        card->setProperty("item", item);
        QCoreApplication::processEvents();
        QVERIFY(row && row->hasActiveFocus());   // ticked with the keyboard: it stays there
        QTest::keyClick(win, Qt::Key_Space);
        QCOMPARE(used.at(1).at(0).toString(), QStringLiteral("open:7"));
    }

    // an error that points at Settings > Jarvis (signed out, no key, cap) carries the same link as Spotlight's card
    void errorLinksToSettings()
    {
        QVERIFY(!m_agent->currentId().isEmpty());
        QVERIFY(!visibleButton(m_win, QStringLiteral("jarvisOpenSettings")));
        QVERIFY(QMetaObject::invokeMethod(m_agent, "onError", Q_ARG(QString, m_agent->currentId()),
                                          Q_ARG(QString, QStringLiteral("Jarvis isn't signed in to Claude. Open Settings > Jarvis and choose Sign In\u2026"))));
        QTRY_VERIFY_WITH_TIMEOUT(visibleButton(m_win, QStringLiteral("jarvisOpenSettings")), 5000);
    }
};

QTEST_MAIN(TestJarvisApp)
#include "tst_jarvisapp.moc"
