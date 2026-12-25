// Apple menu Recent Items: app launch history + documents from a freedesktop recently-used.xbel (temp files only).
#include "recentitems.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestRecentItems : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    QString touch(const QString &name)
    {
        const QString p = m_dir.filePath(name);
        QFile f(p);
        f.open(QIODevice::WriteOnly);
        f.write("x");
        return p;
    }
    static QByteArray bookmark(const QString &path, const char *visited, const char *mime, const char *title = nullptr)
    {
        QByteArray b = "  <bookmark href=\"" + QUrl::fromLocalFile(path).toEncoded() + "\" added=\"2026-01-01T00:00:00Z\" modified=\""
            + visited + "\" visited=\"" + visited + "\">\n    <info><metadata owner=\"http://freedesktop.org\">"
            "<mime:mime-type type=\"" + mime + "\"/><bookmark:applications><bookmark:application name=\"kate\" exec=\"kate %u\" modified=\""
            + visited + "\" count=\"1\"/></bookmark:applications></metadata></info>\n";
        if (title)
            b += QByteArray("    <title>") + title + "</title>\n";
        return b + "  </bookmark>\n";
    }
    static QByteArray xbel(const QByteArray &body)
    {
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" "
               "xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\" "
               "xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n" + body + "</xbel>\n";
    }

private Q_SLOTS:
    void parseXbel()
    {
        const QByteArray x = xbel(
            bookmark(u"/home/u/a.txt"_s, "2026-03-01T10:00:00Z", "text/plain")
            + bookmark(u"/home/u/b.png"_s, "2026-03-05T10:00:00.123Z", "image/png", "Holiday")
            + "  <bookmark href=\"https://example.com/\" added=\"2026-03-09T00:00:00Z\" visited=\"2026-03-09T00:00:00Z\"/>\n"
            + bookmark(u"/home/u/a.txt"_s, "2026-03-07T10:00:00Z", "text/plain"));   // a duplicate, newer
        const auto docs = RecentItems::parseXbel(x);
        QCOMPARE(docs.size(), 2);   // web bookmark skipped, duplicate merged
        QCOMPARE(docs[0].url.toLocalFile(), u"/home/u/a.txt"_s);
        QCOMPARE(docs[0].used, QDateTime(QDate(2026, 3, 7), QTime(10, 0), QTimeZone::UTC));
        QCOMPARE(docs[0].name, u"a.txt"_s);
        QCOMPARE(docs[1].name, u"Holiday"_s);   // <title> wins over the file name
        QCOMPARE(docs[1].mimeType, u"image/png"_s);
        QVERIFY(RecentItems::parseXbel("not xml").isEmpty());
    }

    void appHistory()
    {
        RecentItems r(m_dir.filePath(u"state/recent-apps.json"_s), m_dir.filePath(u"none.xbel"_s), nullptr);
        QSignalSpy changed(&r, &RecentItems::changed);
        QVERIFY(r.applications(10).isEmpty());
        r.noteApp(u"org.shelf.textedit"_s);
        r.noteApp(u"org.shelf.calculator"_s);
        r.noteApp(u"org.shelf.textedit"_s);   // relaunch moves it to the top, no duplicate
        QCOMPARE(changed.count(), 3);
        QCOMPARE(r.applications(10), (QStringList{u"org.shelf.textedit"_s, u"org.shelf.calculator"_s}));
        QCOMPARE(r.applications(1), QStringList{u"org.shelf.textedit"_s});
        QVERIFY(r.applications(0).isEmpty());   // Settings: None
        // persisted (another instance = a shell restart)
        RecentItems again(r.historyFile(), m_dir.filePath(u"none.xbel"_s), nullptr);
        QCOMPARE(again.applications(10).size(), 2);
        for (int i = 0; i < 80; ++i)
            again.noteApp(u"app%1"_s.arg(i));
        QCOMPARE(again.applications(100).size(), 50);
    }

    void documentsAndClearMenu()
    {
        const QString a = touch(u"report.odt"_s), b = touch(u"photo.jpg"_s);
        const QString xb = m_dir.filePath(u"recently-used.xbel"_s);
        {
            QFile f(xb);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(xbel(bookmark(a, "2026-03-01T10:00:00Z", "application/vnd.oasis.opendocument.text")
                         + bookmark(b, "2026-03-02T10:00:00Z", "image/jpeg")
                         + bookmark(m_dir.filePath(u"gone.txt"_s), "2026-03-03T10:00:00Z", "text/plain")   // deleted file
                         + bookmark(m_dir.path(), "2026-03-04T10:00:00Z", "inode/directory")));            // folder
        }
        RecentItems r(m_dir.filePath(u"recent2.json"_s), xb, nullptr);
        QVariantList docs = r.documents(10);
        QCOMPARE(docs.size(), 2);
        QCOMPARE(docs[0].toMap().value(u"name"_s).toString(), u"photo.jpg"_s);
        QCOMPARE(docs[0].toMap().value(u"icon"_s).toString(), u"photo"_s);
        QCOMPARE(docs[0].toMap().value(u"url"_s).toString(), QUrl::fromLocalFile(b).toString());
        QCOMPARE(docs[1].toMap().value(u"icon"_s).toString(), u"doc"_s);
        QCOMPARE(r.documents(1).size(), 1);
        QVERIFY(r.documents(0).isEmpty());

        // Clear Menu: apps forgotten, documents used so far hidden; the shared xbel is never rewritten
        r.noteApp(u"org.shelf.textedit"_s);
        QFile f(xb);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray before = f.readAll();
        f.close();
        r.clear();
        QVERIFY(r.applications(10).isEmpty());
        QVERIFY(r.documents(10).isEmpty());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before);
        f.close();
        // a document used after the clear shows again
        const QByteArray later = QDateTime::currentDateTimeUtc().addSecs(60).toString(Qt::ISODate).toLatin1();
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(xbel(bookmark(a, later.constData(), "text/plain")));
        f.close();
        QCOMPARE(r.documents(10).size(), 1);
        // the clock was 7 h behind when the menu was cleared: what is older than that moment stays gone
        r.clear();
        const auto write = [&](qint64 secs) {
            const QByteArray at = QDateTime::currentDateTimeUtc().addSecs(secs).toString(Qt::ISODate).toLatin1();
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(xbel(bookmark(a, at.constData(), "text/plain")));
            f.close();
        };
        r.clockJumped(7 * 3600 * 1000);
        write(6 * 3600);
        QVERIFY(r.documents(10).isEmpty());
        write(8 * 3600);
        QCOMPARE(r.documents(10).size(), 1);
    }

    void symbols()
    {
        QCOMPARE(RecentItems::symbolFor(u"audio/flac"_s), u"music.note"_s);
        QCOMPARE(RecentItems::symbolFor(u"video/mp4"_s), u"film"_s);
        QCOMPARE(RecentItems::symbolFor(u"application/pdf"_s), u"doc"_s);
    }
};

QTEST_GUILESS_MAIN(TestRecentItems)
#include "tst_recentitems.moc"
