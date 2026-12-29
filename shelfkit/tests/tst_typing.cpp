// shelfkit/typing in QML fields: accents of a held key, Emacs keys, spelling, the switches; and the rules for quotes and capitals.
#include "accents.h"
#include "choicepopover.h"
#include "quicktyping.h"
#include "smarttext.h"
#include "spellmarks.h"
#include "textinputsettings.h"
#include "typing.h"

#include <QClipboard>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

static const char kQml[] = R"(
import QtQuick
Window {
    visible: true; width: 500; height: 300
    property alias field: field
    property alias secret: secret
    property alias number: number
    property alias edit: edit
    property alias shown: shown
    property string log
    Shortcut { sequence: "Escape"; onActivated: log += "escape " }
    TextInput { id: field; x: 10; y: 60; width: 300; height: 20; focus: true; onTextEdited: log += "edited "; Keys.onDownPressed: log += "down "; Keys.onUpPressed: log += "up " }
    TextInput { id: secret; x: 10; y: 90; width: 300; height: 20; echoMode: TextInput.Password }
    TextInput { id: number; x: 10; y: 120; width: 300; height: 20; validator: IntValidator {} }
    TextEdit { id: edit; x: 10; y: 150; width: 300; height: 60; wrapMode: TextEdit.Wrap }
    TextEdit { id: shown; x: 10; y: 230; width: 300; height: 60; readOnly: true; text: "wrogn here" }
}
)";
constexpr Qt::KeyboardModifiers kCtrl = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;   // physical Ctrl, see keyd/apps.conf

class TestTyping : public QObject
{
    Q_OBJECT
    QQmlEngine m_engine;
    QScopedPointer<QQuickWindow> m_win;
    QQuickItem *item(const char *n) { return m_win->property(n).value<QQuickItem *>(); }
    QString text(const char *n) { return item(n)->property("text").toString(); }
    int caret(const char *n) { return item(n)->property("cursorPosition").toInt(); }
    void focus(const char *n, const QString &t, int at = -1)
    {
        item(n)->forceActiveFocus();
        item(n)->setProperty("text", t);
        item(n)->setProperty("cursorPosition", at < 0 ? int(t.size()) : at);
    }
    void repeat(Qt::Key k, const QString &t)
    {
        QKeyEvent up(QEvent::KeyRelease, k, {}, t, true), down(QEvent::KeyPress, k, {}, t, true);
        QCoreApplication::sendEvent(m_win.data(), &up);
        QCoreApplication::sendEvent(m_win.data(), &down);
    }
    void hold(Qt::Key k, const QString &t, Qt::KeyboardModifiers mods = {})
    {
        QKeyEvent down(QEvent::KeyPress, k, mods, t);
        QCoreApplication::sendEvent(m_win.data(), &down);
        for (int i = 0; i < 4; ++i) repeat(k, t);
        QKeyEvent up(QEvent::KeyRelease, k, mods, t);
        QCoreApplication::sendEvent(m_win.data(), &up);
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(m_win.data(), k, m); }
    static ChoicePopover *popover() { return Typing::instance()->popover(); }
    QPoint pointOf(const char *n, int at)
    {
        QInputMethodQueryEvent q(Qt::ImCursorRectangle);
        const int was = caret(n);
        item(n)->setProperty("cursorPosition", at);
        QCoreApplication::sendEvent(item(n), &q);
        const QRectF r = q.value(Qt::ImCursorRectangle).toRectF();
        item(n)->setProperty("cursorPosition", was);
        return item(n)->mapToScene(r.center() + QPointF(1, 0)).toPoint();
    }
    void rightClick(const char *n, int at) { QTest::mouseClick(m_win.data(), Qt::RightButton, {}, pointOf(n, at)); }
    static QStringList choices()
    {
        QStringList out;
        for (int i = 0; popover() && i < popover()->count(); ++i) out << popover()->text(i);
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").contains(u"typing-test"_s));   // never the developer's own settings
        installQuickTyping();
    }
    void init()
    {
        for (int i = 0; i < 4; ++i) TextInputSettings::instance()->set(TextInputSettings::Option(i), true);
        QQmlComponent c(&m_engine);
        c.setData(kQml, QUrl());
        m_win.reset(qobject_cast<QQuickWindow *>(c.create()));
        QVERIFY2(m_win, qPrintable(c.errorString()));
        QVERIFY(QTest::qWaitForWindowActive(m_win.data()));
    }

    void accentTable()
    {
        QCOMPARE(accentsFor(u'e').first(4), (QStringList{u"è"_s, u"é"_s, u"ê"_s, u"ë"_s}));
        QCOMPARE(accentsFor(u'E').at(1), u"É"_s);
        QVERIFY(accentsFor(u'S').contains(u"ẞ"_s));
        for (const QChar c : u"bfjmpqvx1 "_s) QVERIFY(accentsFor(c).isEmpty());
        for (const QChar c : u"acdeghiklnorstuwyzACDEGHIKLNORSTUWYZ"_s) {
            const QStringList a = accentsFor(c);
            QVERIFY(!a.isEmpty() && QSet<QString>(a.begin(), a.end()).size() == a.size() && !a.contains(QString(c)));
        }
    }

    void holdAndPick()
    {
        focus("field", u"caf"_s);
        hold(Qt::Key_E, u"e"_s);
        QCOMPARE(text("field"), u"cafe"_s);   // typed once, repeats swallowed
        QVERIFY(popover() && popover()->isVisible());
        QCOMPARE(popover()->text(1), u"é"_s);
        m_win->setProperty("log", QString());
        key(Qt::Key_2);
        QVERIFY(!popover());
        QCOMPARE(text("field"), u"café"_s);
        QCOMPARE(caret("field"), 4);
        QCOMPARE(m_win->property("log").toString(), u"edited "_s);   // as if typed: Finder and Spotlight hear of it
        QMetaObject::invokeMethod(item("field"), "undo");   // Qt takes the letter and its accent back in one step here
        QCOMPARE(text("field"), u"caf"_s);
    }

    void arrowsReturnEscape()
    {
        focus("field", {});
        hold(Qt::Key_O, u"o"_s);
        key(Qt::Key_Right);
        key(Qt::Key_Right);
        key(Qt::Key_Left);
        key(Qt::Key_Right);
        QCOMPARE(popover()->current(), 1);
        key(Qt::Key_Return);
        QCOMPARE(text("field"), u"ó"_s);
        hold(Qt::Key_O, u"o"_s);
        QVERIFY(popover());
        key(Qt::Key_Escape);   // closes the popover only
        QVERIFY(!popover());
        QCOMPARE(text("field"), u"óo"_s);
        QVERIFY(!m_win->property("log").toString().contains(u"escape"));
        key(Qt::Key_Escape);
        QVERIFY(m_win->property("log").toString().contains(u"escape"));
        hold(Qt::Key_O, u"O"_s, Qt::ShiftModifier);
        QCOMPARE(popover()->text(1), u"Ó"_s);
        key(Qt::Key_X);        // typing goes on
        QVERIFY(!popover());
        QCOMPARE(text("field"), u"óoOx"_s);
    }

    void clickPicks()
    {
        focus("field", {});
        hold(Qt::Key_A, u"a"_s);
        QPointer<ChoicePopover> p = popover();
        QTest::mouseClick(p, Qt::LeftButton, {}, p->cell(3).center().toPoint());
        QTRY_COMPARE(text("field"), u"ä"_s);
        QVERIFY(!popover());
        hold(Qt::Key_A, u"a"_s);
        QTest::mouseClick(m_win.data(), Qt::LeftButton, {}, QPoint(450, 20));   // elsewhere: closes
        QVERIFY(!popover());
        QCOMPARE(text("field"), u"äa"_s);
    }

    void repeatsWhereItShould()
    {
        focus("field", {});
        hold(Qt::Key_X, u"x"_s);
        QCOMPARE(text("field"), u"xxxxx"_s);          // no accents
        QVERIFY(!popover());
        focus("secret", {});
        hold(Qt::Key_E, u"e"_s);
        QCOMPARE(text("secret"), u"eeeee"_s);         // never in a password
        QVERIFY(!popover());
        focus("number", {});
        hold(Qt::Key_E, u"e"_s);
        QVERIFY(!popover());                          // the field didn't take the letter
        TextInputSettings::instance()->set(TextInputSettings::Accents, false);
        focus("field", {});
        hold(Qt::Key_E, u"e"_s);
        QCOMPARE(text("field"), u"eeeee"_s);
        QVERIFY(!popover());
    }

    void withoutKeyRepeat()   // Settings > Keyboard > Key repeat: Off
    {
        focus("field", {});
        QKeyEvent down(QEvent::KeyPress, Qt::Key_E, {}, u"e"_s), up(QEvent::KeyRelease, Qt::Key_E, {}, u"e"_s);
        QCoreApplication::sendEvent(m_win.data(), &down);
        QTRY_VERIFY(popover());
        QCoreApplication::sendEvent(m_win.data(), &up);
        QVERIFY(popover());
        item("secret")->forceActiveFocus();
        QVERIFY(!popover());
    }

    void emacsKeys()
    {
        focus("field", u"one two"_s, 3);
        key(Qt::Key_A, kCtrl);
        QCOMPARE(caret("field"), 0);
        key(Qt::Key_F, kCtrl);
        QCOMPARE(caret("field"), 1);
        key(Qt::Key_E, kCtrl);
        QCOMPARE(caret("field"), 7);
        key(Qt::Key_B, kCtrl);
        QCOMPARE(caret("field"), 6);
        key(Qt::Key_H, kCtrl);
        QCOMPARE(text("field"), u"one to"_s);
        key(Qt::Key_D, kCtrl);
        QCOMPARE(text("field"), u"one t"_s);
        focus("field", u"one two"_s, 3);
        key(Qt::Key_K, kCtrl);
        QCOMPARE(text("field"), u"one"_s);
        key(Qt::Key_A, kCtrl);
        key(Qt::Key_Y, kCtrl);
        QCOMPARE(text("field"), u" twoone"_s);
        QCOMPARE(caret("field"), 4);
        focus("field", u"teh"_s, 2);
        key(Qt::Key_T, kCtrl);
        QCOMPARE(text("field"), u"the"_s);
        QCOMPARE(caret("field"), 3);
        key(Qt::Key_T, kCtrl);   // at the end: the last two
        QCOMPARE(text("field"), u"teh"_s);
        key(Qt::Key_A, kCtrl | Qt::ShiftModifier);
        QCOMPARE(item("field")->property("selectedText").toString(), u"teh"_s);
        m_win->setProperty("log", QString());
        key(Qt::Key_N, kCtrl);
        key(Qt::Key_P, kCtrl);
        QCOMPARE(m_win->property("log").toString(), u"down up "_s);   // Spotlight's list
        focus("field", u"one two"_s, 3);
        key(Qt::Key_A, Qt::ControlModifier);                         // what Cmd+A arrives as
        QCOMPARE(item("field")->property("selectedText").toString(), u"one two"_s);
    }

    void killLines()
    {
        focus("edit", u"first line\nsecond"_s, 5);
        key(Qt::Key_K, kCtrl);
        QCOMPARE(text("edit"), u"first\nsecond"_s);
        key(Qt::Key_K, kCtrl);   // the line end, then the next line: one text to yank
        key(Qt::Key_K, kCtrl);
        QCOMPARE(text("edit"), u"first"_s);
        key(Qt::Key_Y, kCtrl);
        QCOMPARE(text("edit"), u"first line\nsecond"_s);
        focus("secret", u"hunter2"_s, 0);
        key(Qt::Key_K, kCtrl);
        QCOMPARE(text("secret"), QString());
        focus("field", {});
        key(Qt::Key_Y, kCtrl);
        QVERIFY(!text("field").contains(u"hunter"_s));
    }

    void doubleClick()   // Qt's own. The third click needs real time stamps: tools/dev/typing-e2e.py
    {
        focus("edit", u"hello world\nand more"_s);
        const QRectF r = [&] { QRectF out; QMetaObject::invokeMethod(item("edit"), "positionToRectangle", Q_RETURN_ARG(QRectF, out), Q_ARG(int, 8)); return out; }();
        const QPoint at = item("edit")->mapToScene(r.center()).toPoint();
        QTest::mouseDClick(m_win.data(), Qt::LeftButton, {}, at);
        QCOMPARE(item("edit")->property("selectedText").toString(), u"world"_s);
    }

    void spelling()
    {
        focus("edit", u"the quikc fox, see www.quikc.org or a_quikc NATO"_s, 0);
        SpellMarks *m = SpellMarks::of(item("edit"));
        QVERIFY(m);
        QTRY_COMPARE(m->underlines().size(), 3);   // quikc, see, or: the last two aren't in the test's dictionary
        const SpellMarks::Word w = m->wordAt(6);
        QCOMPARE(w.text, u"quikc"_s);
        QVERIFY(Speller::instance()->suggestions(w.text).contains(u"quick"_s));
        // the menu: a right click, the keyboard picks
        QRectF r;
        QMetaObject::invokeMethod(item("edit"), "positionToRectangle", Q_RETURN_ARG(QRectF, r), Q_ARG(int, 6));
        QTest::mouseClick(m_win.data(), Qt::RightButton, {}, item("edit")->mapToScene(r.center()).toPoint());
        QVERIFY(popover());
        QCOMPARE(popover()->text(0), u"quick"_s);
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        QVERIFY(text("edit").startsWith(u"the quick fox"));
        QMetaObject::invokeMethod(item("edit"), "undo");
        QVERIFY(text("edit").startsWith(u"the quikc fox"));
        QTRY_COMPARE(m->underlines().size(), 3);
        m->ignore(u"see"_s);
        QCOMPARE(m->underlines().size(), 2);
        Speller::instance()->learn(u"quikc"_s);
        QTRY_COMPARE(m->underlines().size(), 1);
        QFile f(Speller::wordsFile());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), "quikc\n");
        // the word being typed isn't judged before it is finished
        focus("edit", u"the "_s);
        for (const char c : {'w', 'r', 'o', 'g', 'n'}) QTest::keyClick(m_win.data(), c);
        QTest::qWait(600);
        QCOMPARE(m->underlines().size(), 0);
        key(Qt::Key_Space);
        QTRY_COMPARE(m->underlines().size(), 1);
        TextInputSettings::instance()->set(TextInputSettings::Spelling, false);
        QCOMPARE(m->underlines().size(), 0);
        item("shown")->forceActiveFocus();
        QVERIFY(!SpellMarks::of(item("shown")));   // only read
    }

    void menuOfAField()
    {
        const auto chosen = [this](const char *n) { return item(n)->property("selectedText").toString(); };
        QGuiApplication::clipboard()->clear();
        focus("field", u"warm up easy"_s);
        rightClick("field", 6);                                        // the word there
        QCOMPARE(chosen("field"), u"up"_s);
        QCOMPARE(choices(), (QStringList{u"Cut"_s, u"Copy"_s, u"Write with Jarvis…"_s}));
        QCOMPARE(popover()->title(), u"Edit"_s);
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        QCOMPARE(text("field"), u"warm  easy"_s);
        const QPoint inside = pointOf("field", 2);
        QMetaObject::invokeMethod(item("field"), "select", Q_ARG(int, 0), Q_ARG(int, 8));
        QTest::mouseClick(m_win.data(), Qt::RightButton, {}, inside);                                      // inside the selection: it stays
        QCOMPARE(chosen("field"), u"warm  ea"_s);
        QVERIFY(choices().contains(u"Paste"_s));
        key(Qt::Key_Escape);
        QVERIFY(!popover());
        QCOMPARE(text("field"), u"warm  easy"_s);
        focus("field", {});
        rightClick("field", 0);
        QCOMPARE(choices(), QStringList{u"Paste"_s});                  // nothing to write about
        QTest::mouseClick(popover(), Qt::LeftButton, {}, popover()->cell(0).center().toPoint());
        QTRY_COMPARE(text("field"), u"up"_s);
        focus("edit", u"two words"_s);
        TextInputSettings::instance()->set(TextInputSettings::Spelling, false);
        rightClick("edit", 5);
        QCOMPARE(chosen("edit"), u"words"_s);
        QVERIFY(choices().contains(u"Write with Jarvis…"_s));
        key(Qt::Key_Escape);
        // a password: no menu at all, hidden or shown for a moment by a field that says so
        focus("secret", u"hunter2 again"_s);
        rightClick("secret", 3);
        QVERIFY(!popover());
        focus("field", u"hunter2 again"_s);
        item("field")->setProperty("inputMethodHints", int(Qt::ImhSensitiveData));
        rightClick("field", 3);
        QVERIFY(!popover());
        item("field")->setProperty("inputMethodHints", 0);
    }

    void switchFromOutside()   // System Settings is another process
    {
        QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/textinput.conf"_s, QSettings::IniFormat).setValue(u"TextInput/accents"_s, false);
        QTRY_VERIFY(!TextInputSettings::instance()->on(TextInputSettings::Accents));
        TextBehavior b;
        QVERIFY(!b.accents());
        b.setAccents(true);
        QVERIFY(TextInputSettings::instance()->on(TextInputSettings::Accents));
        QCOMPARE(b.spellingLanguage(), u"English (United States)"_s);
    }

    void quotes_data()
    {
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        QTest::newRow("open") << u"say \""_s << u"say “"_s;
        QTest::newRow("start") << u"\""_s << u"“"_s;
        QTest::newRow("close") << u"“yes\""_s << u"“yes”"_s;
        QTest::newRow("broken off") << u"“but—\""_s << u"“but—”"_s;
        QTest::newRow("bracket") << u"(\""_s << u"(“"_s;
        QTest::newRow("apostrophe") << u"don'"_s << u"don’"_s;
        QTest::newRow("single") << u"“'"_s << u"“‘"_s;
        QTest::newRow("dash") << u"wait --"_s << u"wait —"_s;
        QTest::newRow("hyphen") << u"well-"_s << u"well-"_s;
        QTest::newRow("line") << u"---"_s << u"---"_s;
        QTest::newRow("after dash") << u"—-"_s << u"—-"_s;
    }
    void quotes()
    {
        QFETCH(QString, before);
        QFETCH(QString, after);
        if (const auto c = SmartText::punctuation(before)) before.replace(c->from, c->length, c->with);
        QCOMPARE(before, after);
    }

    void capitals_data()
    {
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        for (const auto &[a, b] : {std::pair("hello", "Hello"), {"Done. then", "Done. Then"}, {"so? yes", "so? Yes"}, {"He said “hi.” then", "He said “hi.” Then"},
                                   {"“hello", "“Hello"}, {"and i", "and I"}, {"and i’m", "and I’m"}, {"e.g. this", "e.g. this"}, {"see Dr. smith", "see Dr. smith"},
                                   {"at 5 p.m. today", "at 5 p.m. today"}, {"one two", "one two"}, {"iPhone", "iPhone"}, {"example.com", "example.com"}, {"x2", "x2"},
                                   {"état", "État"}, {"J. smith", "J. smith"}})
            QTest::newRow(a) << QString::fromUtf8(a) << QString::fromUtf8(b);
    }
    void capitals()
    {
        QFETCH(QString, before);
        QFETCH(QString, after);
        if (const auto c = SmartText::capital(before)) before.replace(c->from, c->length, c->with);
        QCOMPARE(before, after);
    }

    void access()   // what a screen reader is told
    {
        focus("field", {});
        hold(Qt::Key_E, u"e"_s);
        QAccessibleInterface *a = popover()->accessibleRoot();
        QCOMPARE(a->text(QAccessible::Name), u"Accents"_s);
        QCOMPARE(a->childCount(), 9);
        QCOMPARE(a->child(1)->text(QAccessible::Name), u"é"_s);
        Typing::instance()->closePopover();
        QTest::qWait(10);
    }
};

QTEST_MAIN(TestTyping)
#include "tst_typing.moc"
