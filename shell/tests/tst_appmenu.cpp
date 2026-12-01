// Unit tests for the DBusMenu client's pure parts: label mnemonics, shortcut glyphs, layout -> QML map.
#include "appmenu.h"

#include <QTest>

class TestAppMenu : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void cleanLabel()
    {
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("_File")), QStringLiteral("File"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("Save _As…")), QStringLiteral("Save As…"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("snake__case")), QStringLiteral("snake_case"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("&Edit")), QStringLiteral("Edit"));
        QCOMPARE(AppMenu::cleanLabel(QStringLiteral("Tom && Jerry")), QStringLiteral("Tom & Jerry"));
    }

    void shortcuts()
    {
        auto sc = [](QList<QStringList> chords) {
            QVariantList v;
            for (const QStringList &c : chords) v << QVariant(c);
            return AppMenu::shortcutText(v);
        };
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("s")}}), QStringLiteral("⌘S"));
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("Shift"), QStringLiteral("S")}}), QStringLiteral("⇧⌘S"));
        QCOMPARE(sc({{QStringLiteral("Alt"), QStringLiteral("Control"), QStringLiteral("Escape")}}), QStringLiteral("⌥⌘⎋"));
        QCOMPARE(sc({{QStringLiteral("Control"), QStringLiteral("comma")}}), QStringLiteral("⌘,"));
        QCOMPARE(sc({{QStringLiteral("F11")}}), QStringLiteral("F11"));
        QCOMPARE(sc({}), QString());
    }

    void tidySeparators()
    {
        const QVariantMap sep{{QStringLiteral("separator"), true}};
        const QVariantMap a{{QStringLiteral("text"), QStringLiteral("A")}}, b{{QStringLiteral("text"), QStringLiteral("B")}};
        const QVariantList out = AppMenu::tidySeparators({sep, a, sep, sep, b, sep});
        QCOMPARE(out.size(), 3);
        QCOMPARE(out[0].toMap().value(QStringLiteral("text")).toString(), QStringLiteral("A"));
        QVERIFY(out[1].toMap().value(QStringLiteral("separator")).toBool());
        QCOMPARE(out[2].toMap().value(QStringLiteral("text")).toString(), QStringLiteral("B"));
    }

    void toMap()
    {
        DBusMenuLayoutItem sep{7, {{QStringLiteral("type"), QStringLiteral("separator")}}, {}};
        QCOMPARE(AppMenu::toMap(sep).value(QStringLiteral("separator")).toBool(), true);

        DBusMenuLayoutItem item{3, {{QStringLiteral("label"), QStringLiteral("_Word Wrap")},
                                    {QStringLiteral("enabled"), false},
                                    {QStringLiteral("toggle-type"), QStringLiteral("checkmark")},
                                    {QStringLiteral("toggle-state"), 1}}, {}};
        const QVariantMap m = AppMenu::toMap(item);
        QCOMPARE(m.value(QStringLiteral("text")).toString(), QStringLiteral("Word Wrap"));
        QCOMPARE(m.value(QStringLiteral("disabled")).toBool(), true);
        QCOMPARE(m.value(QStringLiteral("checked")).toBool(), true);
        QCOMPARE(m.value(QStringLiteral("submenu")).toBool(), false);
        QCOMPARE(m.value(QStringLiteral("id")).toInt(), 3);

        DBusMenuLayoutItem sub{4, {{QStringLiteral("label"), QStringLiteral("Recent")},
                                   {QStringLiteral("children-display"), QStringLiteral("submenu")}}, {}};
        QCOMPARE(AppMenu::toMap(sub).value(QStringLiteral("submenu")).toBool(), true);
    }
};

QTEST_GUILESS_MAIN(TestAppMenu)
#include "tst_appmenu.moc"
