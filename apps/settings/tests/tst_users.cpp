// Settings > Users & Groups against tools/dev/netmock/mock-accounts.py on a private stand-in system bus, in a temp HOME
#include "netmock.h"
#include "secretinput.h"
#include "users.h"

#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <crypt.h>
#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using U = UsersBackend;

static const QString kAccounts = u"org.freedesktop.Accounts"_s;

class TestUsers : public QObject
{
    Q_OBJECT
    QTemporaryDir m_home;
    QProcess *m_mock = nullptr;
    const QString m_own = QString::fromLocal8Bit(getpwuid(getuid())->pw_name);

    static QVariantMap me(const U &u) { return u.users().value(0).toMap(); }
    static QVariantMap find(const U &u, const QString &login)
    {
        for (const QVariant &v : u.users())
            if (v.toMap()[u"login"_s] == login)
                return v.toMap();
        return {};
    }
    static QJsonArray calls(const char *member) { return netmock::calls(kAccounts, QString::fromLatin1(member)); }
    static void clearCalls() { netmock::control(kAccounts, u"ClearCalls"_s); }
    static void set(const char *key, const QString &value) { netmock::control(kAccounts, u"Set"_s, {QString::fromLatin1(key), value}); }
    static bool isHashOf(const QString &sent, const char *password)
    {
        const QByteArray hash = sent.toLatin1();
        return hash.startsWith("$y$") && hash == crypt(password, hash.constData());
    }
    // runs one change and waits for its end
    static bool done(U &u, const std::function<void()> &run, bool *partly = nullptr)
    {
        QSignalSpy spy(&u, &U::finished);
        run();
        if (spy.isEmpty() && !spy.wait(15000))
            return false;
        if (partly)
            *partly = spy.first().at(1).toBool();
        return spy.first().at(0).toBool();
    }
    // everything that was asked for that changes something
    static QStringList changes()
    {
        QStringList out;
        for (const QJsonValue &c : netmock::control(kAccounts, u"Calls"_s).toArray()) {
            const QString m = c[u"member"].toString();
            if (c[u"interface"].toString().startsWith(kAccounts) && (m.startsWith(u"Set"_s) || m.startsWith(u"Create"_s) || m.startsWith(u"Delete"_s)))
                out << m;
        }
        return out;
    }
    static void fill(SecretInput &s, const char *text)
    {
        s.clear();
        s.secret().insert(0, QString::fromUtf8(text));
    }

private Q_SLOTS:
    void initTestCase()
    {
        if (!netmock::onPrivateSystemBus())
            QFAIL("not on private-system-bus.sh's private bus: refusing to talk to the real AccountsService");
        qputenv("HOME", m_home.path().toLocal8Bit());
        qputenv("XDG_DATA_HOME", m_home.filePath(u"data"_s).toLocal8Bit());
        QCOMPARE(QDir::homePath(), m_home.path());
        QVERIFY(QDir(m_home.path()).mkpath(u"homes/sam"_s));
        m_mock = netmock::start(u"mock-accounts.py"_s, {u"--homes"_s, m_home.filePath(u"homes"_s)});
    }
    void init()
    {
        set("mode", QString());
        set("logged-in", QString::number(getuid()));
        clearCalls();
    }
    void cleanupTestCase() { netmock::stop(m_mock); }

    void names()
    {
        QVERIFY(U::nameProblem(u"Tanner"_s).isEmpty());
        QVERIFY(U::nameProblem(u"Zo\u00eb O\u2019Neill"_s).isEmpty());
        for (const QString &bad : {u""_s, u"  "_s, u"a:b"_s, u"a,b"_s, u"a\nb"_s, QString(300, u'x')})
            QVERIFY2(!U::nameProblem(bad).isEmpty(), qPrintable(bad));
    }
    void realName()
    {
        U u(nullptr);
        QCOMPARE(u.source(), u"passwd"_s);   // at once; the service may have to start first
        QTRY_VERIFY(u.canEdit());
        QVERIFY(u.canManage());
        QCOMPARE(me(u)[u"name"_s], me(u)[u"login"_s]);
        u.setRealName(u" Tanner "_s);
        QTRY_COMPARE(me(u)[u"name"_s].toString(), u"Tanner"_s);
        u.setRealName(u"root:x"_s);   // never sent
        u.setRealName(u"Refused"_s);
        QTRY_VERIFY(u.problem().contains(u"Not authorized"_s));
        QCOMPARE(me(u)[u"name"_s].toString(), u"Tanner"_s);
        QCOMPARE(calls("SetRealName").size(), 2);
    }
    void picture()
    {
        U u(nullptr);
        QTRY_VERIFY(u.canEdit());
        QVERIFY(me(u)[u"icon"_s].toString().isEmpty());
        QImage img(300, 200, QImage::Format_RGB32);
        img.fill(Qt::red);
        const QString file = m_home.filePath(u"red.png"_s);
        QVERIFY(img.save(file));
        u.setPicture(QUrl::fromLocalFile(m_home.filePath(u"missing.png"_s)));
        QVERIFY(!u.problem().isEmpty());
        u.setPicture(QUrl::fromLocalFile(file));
        QTRY_COMPARE(me(u)[u"icon"_s].toString(), QUrl::fromLocalFile(m_home.filePath(u".face.icon"_s)).toString());
        QVERIFY(u.problem().isEmpty());
        QCOMPARE(QImage(m_home.filePath(u".face"_s)).size(), QSize(512, 512));
        QVERIFY(QFileInfo(m_home.filePath(u".face.icon"_s)).size() < 1024 * 1024);   // AccountsService's limit
    }

    // ---- what is typed as a password
    void secret()
    {
        Secret a, b;
        QVERIFY(a.crypted().isEmpty());
        QVERIFY(a.insert(0, u"pss"));
        QVERIFY(a.insert(1, u"a"));
        QVERIFY(b.insert(0, u"pa\nss"));   // control characters stay out
        QVERIFY(a == b);
        QVERIFY(isHashOf(QString::fromLatin1(a.crypted()), "pass"));
        QVERIFY(a.crypted() != a.crypted());   // a salt of its own each time
        a.remove(0, 1);
        QVERIFY(!(a == b));
        a.clear();
        QCOMPARE(a.length(), 0);
        QVERIFY(a.insert(0, u"Z\u00fcrich \U0001F511 \u20ac"));
        QVERIFY(isHashOf(QString::fromLatin1(a.crypted()), "Z\u00fcrich \U0001F511 \u20ac"));
        QCOMPARE(Secret::previous(a, 9), 7);   // the key is two units
        QVERIFY(!a.insert(0, QString(Secret::Capacity, u'x')));   // too long: refused whole, never cut
        a.clear();
        QVERIFY(a.insert(0, QString(200, QChar(0x20ac))));   // 600 bytes: more than crypt() takes
        QVERIFY(a.crypted().isEmpty());
    }
    void typing()
    {
        SecretInput in;
        const auto key = [&](int k, Qt::KeyboardModifiers m = {}, const QString &text = {}) {
            QKeyEvent e(QEvent::KeyPress, k, m, text);
            QCoreApplication::sendEvent(&in, &e);
            return e.isAccepted();
        };
        const auto is = [&](const char *text) {
            Secret s;
            s.insert(0, QString::fromUtf8(text));
            return in.secret() == s;
        };
        for (const char c : {'a', 'b', 'd'})
            QVERIFY(key(Qt::Key_A, {}, QString(QLatin1Char(c))));
        key(Qt::Key_Left);
        key(Qt::Key_C, {}, u"c"_s);
        QVERIFY(is("abcd"));
        key(Qt::Key_Backspace);
        QVERIFY(is("abd"));
        QVERIFY(!key(Qt::Key_Tab, {}, u"\t"_s));
        QVERIFY(!key(Qt::Key_Escape, {}, u"\x1b"_s));
        // nothing to be had by copying, cutting or undoing
        QGuiApplication::clipboard()->setText(u"before"_s);
        key(Qt::Key_A, Qt::ControlModifier);
        QVERIFY(in.allSelected());
        key(Qt::Key_C, Qt::ControlModifier);
        key(Qt::Key_X, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), u"before"_s);
        key(Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(is("abd"));
        key(Qt::Key_V, Qt::ControlModifier);   // replaces what is selected
        QVERIFY(is("before"));
        QInputMethodEvent composed;
        composed.setCommitString(u"\u00e9"_s);
        QCoreApplication::sendEvent(&in, &composed);
        QCOMPARE(in.length(), 7);
        QCOMPARE(in.inputMethodQuery(Qt::ImSurroundingText).toString(), QString());
        in.clear();
        QCOMPARE(in.length(), 0);
    }

    // ---- adding
    void loginNames()
    {
        U u(nullptr);
        u.homeBase = m_home.filePath(u"homes"_s);
        QVERIFY(u.loginProblem(u"zoe-2"_s).isEmpty());
        // the last three: a user, a group, a folder that is already there
        for (const QString &bad : {u""_s, u"2zoe"_s, u"Zoe"_s, u"zo\u00eb"_s, u"-f"_s, u"a b"_s, u"a:b"_s, u"../x"_s, QString(40, u'a'),
                                   u"root"_s, u"wheel"_s, u"sam"_s})
            QVERIFY2(!u.loginProblem(bad).isEmpty(), qPrintable(bad));
        QCOMPARE(U::suggestedLogin(u"Zo\u00eb O\u2019Neill 2"_s), u"zoeoneill2"_s);
        QCOMPARE(U::suggestedLogin(u"42 Main"_s), u"main"_s);
    }
    void adding()
    {
        U u(nullptr);
        u.homeBase = m_home.filePath(u"homes"_s);
        SecretInput pw;
        fill(pw, "correct horse");
        QVERIFY(done(u, [&] {
            u.addUser(u" Zoe Day "_s, u"zoeday"_s, false, &pw);
            QCOMPARE(pw.length(), 0);
            QVERIFY(u.busy());
        }));
        QVERIFY(!u.busy());
        QCOMPARE(calls("CreateUser").at(0)[u"body"].toArray(), (QJsonArray{u"zoeday"_s, u"Zoe Day"_s, 0}));
        QVERIFY(isHashOf(calls("SetPassword").at(0)[u"body"][0].toString(), "correct horse"));
        QVERIFY(!QJsonDocument(netmock::control(kAccounts, u"Calls"_s).toArray()).toJson().contains("correct horse"));
        QTRY_VERIFY(!find(u, u"zoeday"_s).isEmpty());
        QTRY_COMPARE(find(u, u"zoeday"_s)[u"noPassword"_s], QVariant(false));
        QCOMPARE(find(u, u"zoeday"_s)[u"admin"_s], QVariant(false));
    }
    void addingRefused()
    {
        U u(nullptr);
        u.homeBase = m_home.filePath(u"homes"_s);
        SecretInput pw;
        fill(pw, "long enough");
        QVERIFY(!done(u, [&] { u.addUser(u"X"_s, u"root"_s, false, &pw); }));
        QVERIFY(!done(u, [&] { u.addUser(u"X"_s, u"xavier"_s, false, &pw); }));   // the password went with the first try
        QVERIFY(!done(u, [&] { u.addUser(u"X"_s, u"xavier"_s, false, nullptr); }));
        QCOMPARE(changes(), QStringList());
        // polkit's no
        set("mode", u"deny"_s);
        fill(pw, "long enough");
        QVERIFY(!done(u, [&] { u.addUser(u"X"_s, u"xavier"_s, true, &pw); }));
        QVERIFY2(u.problem().contains(u"Nothing was changed"_s), qPrintable(u.problem()));
        QCOMPARE(changes(), QStringList{u"CreateUser"_s});
        QCOMPARE(pw.length(), 0);
        // taken meanwhile
        set("mode", QString());
        fill(pw, "long enough");
        QVERIFY(!done(u, [&] { u.addUser(u"X"_s, u"zoeday"_s, true, &pw); }));
        QVERIFY(u.problem().contains(u"already an account"_s));
        // added, but the second step is refused: it says so, and nobody can use the account
        set("mode", u"half"_s);
        fill(pw, "long enough");
        bool partly = false;
        QVERIFY(!done(u, [&] { u.addUser(u"X"_s, u"xavier"_s, true, &pw); }, &partly));
        QVERIFY(partly);
        QVERIFY(u.problem().contains(u"no password yet"_s));
        QTRY_COMPARE(find(u, u"xavier"_s)[u"noPassword"_s], QVariant(true));
    }

    // ---- changing
    void passwords()
    {
        U u(nullptr);
        SecretInput pw;
        fill(pw, "new secret");
        QVERIFY(done(u, [&] {
            u.setPassword(u"sam"_s, &pw);
            QCOMPARE(pw.length(), 0);
        }));
        const QJsonValue sent = calls("SetPassword").at(0);
        QVERIFY(isHashOf(sent[u"body"][0].toString(), "new secret"));
        QCOMPARE(sent[u"body"][1].toString(), QString());   // no hint
        QVERIFY(sent[u"path"].toString().endsWith(QString::number(getuid() + 1)));
        // one's own can be changed too; a no is a no
        fill(pw, "mine");
        QVERIFY(done(u, [&] { u.setPassword(m_own, &pw); }));
        set("mode", u"deny"_s);
        fill(pw, "mine again");
        QVERIFY(!done(u, [&] { u.setPassword(m_own, &pw); }));
        QVERIFY(u.problem().contains(u"Nothing was changed"_s));
        clearCalls();
        QVERIFY(!done(u, [&] { u.setPassword(m_own, &pw); }));   // empty
        fill(pw, "whose");
        QVERIFY(!done(u, [&] { u.setPassword(u"nobody-there"_s, &pw); }));
        QCOMPARE(changes(), QStringList());
    }
    void types()
    {
        U u(nullptr);
        QVERIFY(done(u, [&] { u.setAdmin(u"sam"_s, true); }));
        QTRY_COMPARE(find(u, u"sam"_s)[u"admin"_s], QVariant(true));
        QVERIFY(done(u, [&] { u.setAdmin(u"sam"_s, false); }));
        QTRY_COMPARE(find(u, u"sam"_s)[u"admin"_s], QVariant(false));
        set("mode", u"deny"_s);
        QVERIFY(!done(u, [&] { u.setAdmin(u"sam"_s, true); }));
        QTRY_COMPARE(find(u, u"sam"_s)[u"admin"_s], QVariant(false));
    }

    // ---- the rules, one by one
    void refusals_data()
    {
        QTest::addColumn<int>("change");
        QTest::addColumn<uint>("uid");
        QTest::addColumn<bool>("samAdmin");
        QTest::addColumn<QString>("loggedIn");
        QTest::addColumn<QString>("says");   // "" = goes ahead
        const auto row = [](const char *name, U::Change c, uint uid, bool samAdmin, const QString &in, const QString &says) {
            QTest::newRow(name) << int(c) << uid << samAdmin << in << says;
        };
        row("delete somebody", U::Delete, 1001, false, u"1000"_s, u""_s);
        row("delete another administrator", U::Delete, 1001, true, u"1000"_s, u""_s);
        row("demote another administrator", U::Demote, 1001, true, u"1000"_s, u""_s);
        row("delete myself", U::Delete, 1000, true, u"1000"_s, u"own account"_s);
        row("demote myself", U::Demote, 1000, true, u"1000"_s, u"own account"_s);
        row("delete who is logged in", U::Delete, 1001, false, u"1000,1001"_s, u"logged in"_s);
        row("demote who is logged in", U::Demote, 1001, true, u"1000,1001"_s, u"logged in"_s);
        row("logind doesn't answer", U::Delete, 1001, false, u"?"_s, u"tell whether"_s);
        row("not there", U::Delete, 1005, false, u"1000"_s, u"no longer"_s);
        row("root", U::Delete, 0, false, u"1000"_s, u"no longer"_s);
    }
    void refusals()
    {
        QFETCH(int, change);
        QFETCH(uint, uid);
        QFETCH(bool, samAdmin);
        QFETCH(QString, loggedIn);
        QFETCH(QString, says);
        const QVariantList users{QVariantMap{{u"uid"_s, 1000}, {u"admin"_s, true}, {u"login"_s, u"me"_s}},
                                 QVariantMap{{u"uid"_s, 1001}, {u"admin"_s, samAdmin}, {u"login"_s, u"sam"_s}}};
        QSet<uint> in;
        for (const QString &i : loggedIn.split(u','))
            in.insert(i.toUInt());
        const QString no = U::refusal(U::Change(change), uid, 1000, users, loggedIn == u"?"_s ? nullptr : &in);
        QVERIFY2(says.isEmpty() ? no.isEmpty() : no.contains(says), qPrintable(no));
    }
    void lastAdministrator()
    {
        // a standard user at the controls, an administrator who can log in, one who can't
        const QSet<uint> in{1000};
        const auto user = [](uint uid, bool admin, bool noPassword = false) {
            return QVariantMap{{u"uid"_s, uid}, {u"admin"_s, admin}, {u"noPassword"_s, noPassword}};
        };
        const QVariantMap me = user(1000, false), admin = user(1001, true);
        QVERIFY(U::refusal(U::Delete, 1001, 1000, {me, admin}, &in).contains(u"only administrator"_s));
        QVERIFY(U::refusal(U::Demote, 1001, 1000, {me, admin, user(1002, true, true)}, &in).contains(u"only administrator"_s));
        QCOMPARE(U::refusal(U::Demote, 1001, 1000, {me, admin, user(1002, true)}, &in), QString());
    }
    void homes()
    {
        QTemporaryDir d;
        for (const char *dir : {"sam/deep/zoe", "me"})
            QVERIFY(QDir(d.path()).mkpath(QString::fromLatin1(dir)));
        QVERIFY(QFile::link(d.filePath(u"me"_s), d.filePath(u"link"_s)));
        const QSet<uint> in{1};
        const auto no = [&](const QString &home, const QString &other, uint uid = getuid()) {
            const QVariantMap admin{{u"uid"_s, 1}, {u"admin"_s, true}, {u"home"_s, other}}, user{{u"uid"_s, uid}, {u"home"_s, home}};
            return U::refusal(U::DeleteWithHome, uid, 1, {admin, user}, &in);
        };
        const QString sam = d.filePath(u"sam"_s);
        QCOMPARE(no(sam, d.filePath(u"me"_s)), QString());
        QVERIFY(no(sam, sam).contains(u"also used"_s));
        QVERIFY(no(sam, d.filePath(u"sam/deep/zoe"_s)).contains(u"also used"_s));
        QVERIFY(no(d.filePath(u"link"_s), u"/x"_s).contains(u"own"_s));
        QVERIFY(no(u"/"_s, u"/x"_s).contains(u"own"_s));
        QVERIFY(no(u"/usr"_s, u"/x"_s).contains(u"own"_s));               // root's
        QVERIFY(no(QDir::homePath(), u"/x"_s).contains(u"also used"_s));   // whoever sits here
        QVERIFY(no(d.filePath(u"gone"_s), u"/x"_s).contains(u"no home"_s));
        QVERIFY(no(sam, u"/x"_s, 4242).contains(u"own"_s));               // somebody else's folder
    }
    void homedAndServers()
    {
        const QSet<uint> in{1};
        for (const QString &kind : {u"homed"_s, u"remote"_s})
            QVERIFY(!U::refusal(U::Delete, 2, 1, {QVariantMap{{u"uid"_s, 2}, {kind, true}}}, &in).isEmpty());
    }

    // ---- deleting, through the service
    void nothingDangerousIsSent()
    {
        U u(nullptr);
        QTRY_VERIFY(u.canManage());
        QVERIFY(!me(u)[u"deleteRefusal"_s].toString().isEmpty());
        QVERIFY(!me(u)[u"demoteRefusal"_s].toString().isEmpty());
        QVERIFY(!done(u, [&] { u.deleteUser(m_own, false); }));
        QVERIFY(!done(u, [&] { u.deleteUser(m_own, true); }));
        QVERIFY(!done(u, [&] { u.setAdmin(m_own, false); }));
        // logged in since the list was made: looked up afresh
        QCOMPARE(find(u, u"sam"_s)[u"deleteRefusal"_s].toString(), QString());
        set("logged-in", u"%1,%2"_s.arg(getuid()).arg(getuid() + 1));
        QVERIFY(!done(u, [&] { u.deleteUser(u"sam"_s, false); }));
        QVERIFY(u.problem().contains(u"logged in"_s));
        u.answerMs = 500;
        set("logged-in", u"none answers"_s);
        QVERIFY(!done(u, [&] { u.deleteUser(u"sam"_s, false); }));
        QCOMPARE(changes(), QStringList());
    }
    void deleting()
    {
        U u(nullptr);
        QTRY_VERIFY(u.canManage());
        set("mode", u"deny"_s);
        QVERIFY(!done(u, [&] { u.deleteUser(u"sam"_s, false); }));
        QVERIFY(u.problem().contains(u"Nothing was changed"_s));
        set("mode", QString());
        QVERIFY(done(u, [&] { u.deleteUser(u"zoeday"_s, false); }));
        const QJsonArray sent = calls("DeleteUser");
        QCOMPARE(sent.at(0)[u"body"].toArray(), (QJsonArray{int(getuid() + 1), false}));
        QCOMPARE(sent.at(1)[u"body"].toArray(), (QJsonArray{int(getuid() + 2), false}));
        QTRY_VERIFY(find(u, u"zoeday"_s).isEmpty());
        // its folder belongs to the user running the test, not to "sam": only kept
        QVERIFY(!done(u, [&] { u.deleteUser(u"sam"_s, true); }));
        QVERIFY(u.problem().contains(u"only be kept"_s));
        QCOMPARE(calls("DeleteUser").size(), 2);
    }

    // ---- a service that hangs, or isn't there
    void hanging()
    {
        U u(nullptr);
        QTRY_VERIFY(u.canManage());
        u.answerMs = 500;
        u.authorizeMs = 1500;
        u.homeBase = m_home.filePath(u"homes"_s);
        set("mode", u"silent"_s);
        QVERIFY(!done(u, [&] { u.setAdmin(u"sam"_s, true); }));
        QVERIFY(u.problem().contains(u"doesn\u2019t answer"_s));
        SecretInput pw;
        fill(pw, "long enough");
        QVERIFY(!done(u, [&] { u.addUser(u"Y"_s, u"yolanda"_s, false, &pw); }));
        QCOMPARE(changes(), QStringList());
        set("mode", u"hang"_s);
        QVERIFY(!done(u, [&] { u.setAdmin(u"sam"_s, true); }));
        QVERIFY2(u.problem().contains(u"may still come through"_s), qPrintable(u.problem()));
        QVERIFY(!u.busy());
        // opening the pane doesn't wait
        set("mode", u"silent"_s);
        QElapsedTimer t;
        t.start();
        U again(nullptr);
        QVERIFY(t.elapsed() < 200);
        QCOMPARE(again.source(), u"passwd"_s);
    }
    void missing()   // last: the service goes away
    {
        U u(nullptr);
        QTRY_VERIFY(u.canManage());
        netmock::stop(std::exchange(m_mock, nullptr));
        QVERIFY(!done(u, [&] { u.deleteUser(u"sam"_s, false); }));
        QVERIFY(!u.problem().isEmpty());
        QTRY_VERIFY(!u.canManage());
    }
};

QTEST_MAIN(TestUsers)
#include "tst_users.moc"
