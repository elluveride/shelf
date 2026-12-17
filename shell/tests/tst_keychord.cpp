#include "keychord.h"

#include <QTest>
#include <linux/input-event-codes.h>

class TestKeyChord : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void fallbackMenuChords()
    {
        // every chord the fallback menus (shell/menubar/Menus.js) send
        QCOMPARE(KeyChord::parse(u"ctrl+c"_qs), (QList<int>{KEY_LEFTCTRL, KEY_C}));
        QCOMPARE(KeyChord::parse(u"ctrl+shift+z"_qs), (QList<int>{KEY_LEFTCTRL, KEY_LEFTSHIFT, KEY_Z}));
        QCOMPARE(KeyChord::parse(u"ctrl+comma"_qs), (QList<int>{KEY_LEFTCTRL, KEY_COMMA}));
        QCOMPARE(KeyChord::parse(u"alt+left"_qs), (QList<int>{KEY_LEFTALT, KEY_LEFT}));
        QCOMPARE(KeyChord::parse(u"meta+n"_qs), (QList<int>{KEY_LEFTMETA, KEY_N}));
        QCOMPARE(KeyChord::parse(u"Ctrl+A"_qs), (QList<int>{KEY_LEFTCTRL, KEY_A}));   // case-insensitive
        // evdev letters follow the keyboard rows, not the alphabet
        QCOMPARE(KeyChord::parse(u"q"_qs), QList<int>{KEY_Q});
        QCOMPARE(KeyChord::parse(u"ctrl+2"_qs), (QList<int>{KEY_LEFTCTRL, KEY_2}));
    }
    void unknownSendsNothing()
    {
        QVERIFY(KeyChord::parse(u"ctrl+hyper"_qs).isEmpty());
        QVERIFY(KeyChord::parse(u""_qs).isEmpty());
        QVERIFY(KeyChord::parse(u"ctrl+cc"_qs).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestKeyChord)
#include "tst_keychord.moc"
