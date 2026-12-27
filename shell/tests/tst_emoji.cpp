// The Emoji & Symbols viewer's names (backend/emojistore) and rows (EmojiRows): what is found, and where the arrows lead.
#include "emojipicker.h"
#include "emojistore.h"
#include "emojiwindows.h"

#include <QFont>
#include <QFontInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QTextLayout>

using namespace Qt::StringLiterals;

QVariantMap EmojiWindows::front() { return {}; }
bool EmojiWindows::isActive(const QString &) { return false; }
void EmojiWindows::refocus() {}

class TestEmoji : public QObject
{
    Q_OBJECT
    EmojiStore m_store;
    QStringList found(const QString &q) const
    {
        QStringList out;
        for (const int i : m_store.search(q)) out << m_store.entries().at(i).text;
        return out;
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(m_store.load(QStringLiteral(EMOJI_FILE))); }

    void data()
    {
        QCOMPARE(m_store.sections().first().title, u"Smileys & People"_s);
        QCOMPARE(m_store.entries().first().text, u"😀"_s);
        QVERIFY(m_store.entries().size() > 2500);
        for (const auto &e : m_store.entries()) {
            QVERIFY2(!e.text.isEmpty() && !e.name.isEmpty(), qPrintable(e.text));
            QVERIFY2(e.tones.isEmpty() || e.tones.size() == 5 || e.tones.size() == 25, qPrintable(e.name));   // the popover's two shapes
        }
        const auto &two = m_store.entries().at(m_store.find(u"👭"_s));
        QCOMPARE(two.tones.at(0), u"👭🏻"_s);
        QCOMPARE(two.tones.at(6), u"👭🏼"_s);     // the same tone twice is the diagonal
        QCOMPARE(two.tones.at(24), u"👭🏿"_s);
    }

    void search()
    {
        QCOMPARE(found(u"thumbs up"_s).first(), u"👍"_s);
        QCOMPARE(found(u"thu up"_s).first(), u"👍"_s);
        QCOMPARE(found(u"GERMANY"_s).first(), u"🇩🇪"_s);
        QVERIFY(found(u"lol"_s).contains(u"😂"_s));        // a keyword only
        QVERIFY(found(u"cat"_s).first(3).contains(u"🐈"_s));
        QCOMPARE(found(u"command key"_s).first(), u"⌘"_s);
        QCOMPARE(found(u"👍🏽"_s), QStringList{u"👍"_s});    // pasted
        QVERIFY(found(u"zzxq"_s).isEmpty());
        QVERIFY(found(u"  "_s).isEmpty());
        QCOMPARE(m_store.find(u"👨‍👩‍👧‍👦"_s) >= 0, true);
    }

    void olderFont()
    {
        EmojiStore old;
        QVERIFY(old.load(QStringLiteral(EMOJI_FILE), 15.0));
        QVERIFY(old.find(u"👍"_s) >= 0);
        QVERIFY(m_store.find(u"🫩"_s) >= 0 && old.find(u"🫩"_s) < 0);   // Emoji 16
        QVERIFY(old.find(u"→"_s) >= 0);
        QVERIFY(EmojiStore::probes(QStringLiteral(EMOJI_FILE)).size() > 10);
    }

    void arrows()
    {
        EmojiRows rows;   // 8, 3 | 2
        rows.set({{u"One"_s, 0, 0}, {{}, 0, 8}, {{}, 8, 3}, {u"Two"_s, 11, 0}, {{}, 11, 2}}, [](int i) { return QVariantMap{{u"text"_s, i}}; });
        QCOMPARE(rows.count(), 13);
        QCOMPARE(rows.rowOf(0), 1);
        QCOMPARE(rows.step(1, 0, 1), 9);
        QCOMPARE(rows.step(7, 0, 1), 10);     // a shorter row: its last
        QCOMPARE(rows.step(9, 0, 1), 12);     // over the title
        QCOMPARE(rows.step(12, 0, 1), 12);
        QCOMPARE(rows.step(0, 0, -1), 0);
        QCOMPARE(rows.step(11, 0, -1), 8);
        QCOMPARE(rows.step(7, 1, 0), 8);
        QCOMPARE(rows.step(0, -1, 0), 0);
        QCOMPARE(rows.data(rows.index(2), EmojiRows::CellsRole).toList().size(), 3);
    }

    // recently used, and the tone that was chosen last
    void remembered()
    {
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").contains(u"emoji-test"_s));
        for (int run = 0; run < 2; ++run) {
            EmojiPicker p;
            p.setFile(QStringLiteral(EMOJI_FILE));
            p.prepare();
            p.setQuery(u"thumbs up"_s);
            QCOMPARE(p.rows()->data(p.rows()->index(0), EmojiRows::CellsRole).toList().first().toMap().value(u"text"_s).toString(), run ? u"👍🏽"_s : u"👍"_s);
            p.setQuery({});
            QCOMPARE(p.categories().size(), run ? 10 : 9);
            if (!run) {
                p.setQuery(u"thumbs up"_s);
                QVERIFY(QMetaObject::invokeMethod(&p, "remember", Q_ARG(int, 0), Q_ARG(QString, u"👍🏽"_s)));
            }
        }
    }
};

QTEST_MAIN(TestEmoji)
#include "tst_emoji.moc"
