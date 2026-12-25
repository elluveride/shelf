// jarvis-app-flow (run by tests/app-flow.sh inside dbus-run-session with the daemon + mock API): the Jarvis app's
// real QML against the real daemon. Asks something consequential, clicks Don't Allow on the sheet (nothing runs),
// asks again and clicks Allow (runs exactly once, in the daemon's dry run), then pins, searches and attaches a file.
#include <QFile>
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
