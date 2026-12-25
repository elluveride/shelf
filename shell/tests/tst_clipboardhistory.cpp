#include "clipboardhistory.h"

#include <QMimeData>
#include <QTest>
#include <QUrl>

using namespace Qt::StringLiterals;

class TestClipboardHistory : public QObject
{
    Q_OBJECT
    static void copy(ClipboardHistory &h, const QString &text, const QDateTime &at = QDateTime::currentDateTime())
    {
        QMimeData m;
        m.setText(text);
        h.take(&m, at);
    }

private Q_SLOTS:
    void newestFirstWithoutRepeats()
    {
        ClipboardHistory h(false, nullptr);
        copy(h, u"one"_s);
        copy(h, u"two"_s);
        copy(h, u"one"_s);
        QCOMPARE(h.entries().size(), 2);
        QCOMPARE(h.entries().first().text, u"one"_s);
        copy(h, u"  \n"_s);
        QCOMPARE(h.entries().size(), 2);
        for (int i = 0; i < 200; ++i)
            copy(h, QString::number(i));
        QCOMPARE(h.entries().size(), 60);
    }
    void secretsAreNeverTaken()
    {
        ClipboardHistory h(false, nullptr);
        QMimeData m;
        m.setText(u"hunter2"_s);
        m.setData(u"x-kde-passwordManagerHint"_s, "secret");
        h.take(&m, QDateTime::currentDateTime());
        QVERIFY(h.entries().isEmpty());
    }
    void clockSetMeanwhile()
    {
        const qint64 h7 = 7 * 3600;
        for (const qint64 jump : {h7, -h7}) {
            ClipboardHistory h(false, nullptr);
            const QDateTime now = QDateTime::currentDateTime();
            copy(h, u"two hours ago"_s, now.addSecs(-2 * 3600));
            copy(h, u"nearly gone"_s, now.addSecs(-7 * 3600 - 3000));
            h.clockJumped(jump * 1000);
            h.expire(now.addSecs(jump));
            QCOMPARE(h.entries().size(), 2);   // nothing got older ...
            h.expire(now.addSecs(jump + 900));
            QCOMPARE(h.entries().size(), 1);   // ... or younger
        }
    }
    void expiresAndForgets()
    {
        ClipboardHistory h(false, nullptr);
        const QDateTime now = QDateTime::currentDateTime();
        copy(h, u"old"_s, now.addSecs(-9 * 3600));
        copy(h, u"new"_s, now);
        h.expire(now);
        QCOMPARE(h.entries().size(), 1);
        QCOMPARE(h.entries().first().text, u"new"_s);
        h.setEnabled(false);
        QVERIFY(h.entries().isEmpty());
        copy(h, u"while off"_s);
        QVERIFY(h.entries().isEmpty());
    }
    void kindsAndSearch()
    {
        ClipboardHistory h(false, nullptr);
        copy(h, u"https://archlinux.org/"_s);
        copy(h, u"Tempo run\n6 x 800"_s);
        QMimeData files;
        files.setUrls({QUrl(u"file:///tmp/a%20b.txt"_s), QUrl(u"file:///tmp/c.txt"_s)});
        h.take(&files, QDateTime::currentDateTime());
        QCOMPARE(h.entries().at(0).kind, u"files"_s);
        QCOMPARE(h.entries().at(2).kind, u"link"_s);
        QCOMPARE(h.search(u""_s, 2).size(), 2);
        const auto hit = h.search(u"TEMPO"_s, 10);
        QCOMPARE(hit.size(), 1);
        QCOMPARE(hit.first().toMap().value(u"name"_s).toString(), u"Tempo run 6 x 800"_s);
        // what goes back is the full copy, not the one-line label
        QScopedPointer<QMimeData> back(ClipboardHistory::toMime(h.entries().at(1)));
        QCOMPARE(back->text(), u"Tempo run\n6 x 800"_s);
        back.reset(ClipboardHistory::toMime(h.entries().at(0)));
        QCOMPARE(back->urls().size(), 2);
        QVERIFY(!h.use(9999));
    }
};

QTEST_MAIN(TestClipboardHistory)
#include "tst_clipboardhistory.moc"
