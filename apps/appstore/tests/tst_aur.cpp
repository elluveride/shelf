// Packages from the AUR against stand-ins only: a made-up AUR on 127.0.0.1 (tools/dev/aur/fakeaur.py), a made-up pacman and makepkg, and
// PackageKit's stand-in on a private bus. The sandbox around the build is the real one (bwrap). Nothing is ever installed.
// (moc loses the class over two slashes in a raw string, so the JSON here escapes them.)
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

#include "aurbackend.h"
#include "fakebackend.h"
#include "fakepackagekit.h"
#include "store.h"

using namespace appstore;
using namespace Qt::StringLiterals;

class TestAur : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QProcess m_bus, m_aur;
    FakeDaemon *m_daemon = nullptr;

    QString dir(const QString &p) const { return m_dir.filePath(p); }
    static bool sh(const QString &program, const QStringList &args)
    {
        QProcess p;
        p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        p.start(program, args);
        return p.waitForFinished(20000) && p.exitCode() == 0;
    }
    static bool pacman(const QStringList &args) { return sh(QStringLiteral(AUR_TOOLS "/fakepacman.py"), args); }
    void publish(const QString &base, const QByteArray &json) { QVERIFY(sh(QStringLiteral(AUR_TOOLS "/fakeaur.py"), {u"publish"_s, dir(u"aur"_s), base, QString::fromUtf8(json)})); }
    void write(const QString &path, const QByteArray &text)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text);
    }
    static QStringList installed()
    {
        QStringList l = pkg::readInstalled(qEnvironmentVariable("SHELF_APPSTORE_PACMAN_DB")).keys();
        l.sort();
        return l;
    }
    // what PackageKit was asked for, then what pacman was as root
    QStringList log() const
    {
        QFile f(dir(u"root.log"_s));
        return m_daemon->log + (f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts) : QStringList());
    }
    void clearLog() { m_daemon->log.clear(); QFile::remove(dir(u"root.log"_s)); }
    QString built(const QString &base, const QString &file) const { return dir(u"cache/shelf/aur/%1/packages/%2"_s.arg(base, file)); }

    // The store with everything behind it
    struct Shop {
        FakeBackend flatpak;
        PackageKitBackend pk;
        AurBackend aur;
        Store store{&flatpak};
        Shop()
        {
            store.setPackageKit(&pk);
            store.setAur(&aur);
            store.refreshInstalled();
        }
        // until something is asked, or it is over
        bool review() { return QTest::qWaitFor([this] { return !store.review().isEmpty() || !store.message().isEmpty(); }, 15000) && !store.review().isEmpty(); }
        bool question() { return QTest::qWaitFor([this] { return !store.question().isEmpty() || !store.message().isEmpty(); }, 15000) && !store.question().isEmpty(); }
        bool message() { return QTest::qWaitFor([this] { return !store.message().isEmpty(); }, 15000); }
        bool get(const QString &name)
        {
            store.loadDetails(u"aur:"_s + name);
            return QTest::qWaitFor([&] { return store.state(u"aur:"_s + name) == Store::Get; }, 10000) && store.install(u"aur:"_s + name);
        }
        bool state(const QString &name, Store::State s) { return QTest::qWaitFor([&] { return store.state(u"aur:"_s + name) == s; }, 15000); }
        QStringList bases() const
        {
            QStringList l;
            for (const QVariant &b : store.review().value(u"bases"_s).toList())
                l << b.toMap().value(u"base"_s).toString();
            return l;
        }
        QVariantMap file(const QString &name, int base = 0) const
        {
            for (const QVariant &f : store.review().value(u"bases"_s).toList().value(base).toMap().value(u"files"_s).toList())
                if (f.toMap().value(u"name"_s) == name)
                    return f.toMap();
            return {};
        }
        QString log() { return aur.log()->lines().join(u'\n'); }
    };

private Q_SLOTS:
    void initTestCase()
    {
        const QString address = u"unix:path=%1"_s.arg(dir(u"bus"_s));
        m_bus.start(u"dbus-daemon"_s, {u"--session"_s, u"--nofork"_s, u"--nopidfile"_s, u"--address=%1"_s.arg(address)});
        QTRY_VERIFY(QFile::exists(dir(u"bus"_s)));
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", address.toUtf8());
        auto bus = QDBusConnection::connectToBus(address, u"daemon"_s);
        m_daemon = new FakeDaemon(bus);
        QVERIFY(bus.registerObject(u"/org/freedesktop/PackageKit"_s, m_daemon, QDBusConnection::ExportScriptableContents));
        QVERIFY(bus.registerService(u"org.freedesktop.PackageKit"_s));      // fails on the real bus
        m_daemon->cache = m_dir.path();
        packagekit::Transaction::setCacheDir(m_dir.path());

        m_aur.start(QStringLiteral(AUR_TOOLS "/fakeaur.py"), {u"serve"_s, dir(u"aur"_s)});
        QTRY_VERIFY(QFile::exists(dir(u"aur/port"_s)));
        QFile port(dir(u"aur/port"_s));
        QVERIFY(port.open(QIODevice::ReadOnly));
        qputenv("SHELF_APPSTORE_AUR", QByteArray("http://127.0.0.1:" + port.readAll()));
        qputenv("PACFAKE", QFile::encodeName(dir(u"sys"_s)));
        qputenv("SHELF_APPSTORE_PACMAN", QFile::encodeName(dir(u"pacman"_s)));      // the store starts it with a clean environment
        write(dir(u"pacman"_s), "#!/bin/sh\nPACFAKE='" + QFile::encodeName(dir(u"sys"_s)) + "' exec " AUR_TOOLS "/fakepacman.py \"$@\"\n");
        QFile::setPermissions(dir(u"pacman"_s), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        // polkit's face. $0.say: 126 = the password sheet was closed, lock = another pacman is at work, ask = the sheet stays open
        write(dir(u"pkexec"_s), "#!/bin/sh\nsay=$(cat \"$0.say\" 2>/dev/null)\ncase $say in 126) exit 126;; lock) echo 'error: failed to init transaction (unable to lock database)'; exit 1;; ask) exec sleep 60;; esac\n"
                                "[ \"$1 $2 $3 $4 $5\" = '--disable-internal-agent /usr/bin/pacman -U --noconfirm --noprogressbar' ] || exit 9\nshift 5; yes=; [ \"$1\" = --ask=4 ] && { yes=' replace'; shift; }; [ \"$1\" = -- ] || exit 9; shift\n"
                                "echo \"files$yes $*\" | sed 's/ \\//,\\//g; s/^\\(files[a-z ]*\\),/\\1 /' >> '" + QFile::encodeName(dir(u"root.log"_s)) + "'\n"
                                "PACFAKE='" + QFile::encodeName(dir(u"sys"_s)) + "' exec " AUR_TOOLS "/fakepacman.py --files \"$@\"\n");
        QFile::setPermissions(dir(u"pkexec"_s), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        qputenv("SHELF_APPSTORE_PKEXEC", QFile::encodeName(dir(u"pkexec"_s)));
        qputenv("SHELF_APPSTORE_PACMAN_DB", QFile::encodeName(dir(u"sys/db"_s)));
        qputenv("SHELF_APPSTORE_MAKEPKG", AUR_TOOLS "/fakemakepkg");
        qputenv("SHELF_APPSTORE_APPLICATIONS", QFile::encodeName(dir(u"apps"_s)));
        qputenv("XDG_CACHE_HOME", QFile::encodeName(dir(u"cache"_s)));
        qputenv("XDG_DATA_HOME", QFile::encodeName(dir(u"data"_s)));
        qputenv("SECRET_OF_THE_USER", "1");
        QVERIFY(AurClient::server().host() == u"127.0.0.1");
    }
    void cleanupTestCase()
    {
        delete m_daemon;
        for (QProcess *p : {&m_aur, &m_bus}) {
            p->terminate();
            p->waitForFinished(3000);
        }
    }
    void init()
    {
        for (const auto &d : {u"sys"_s, u"cache"_s, u"data"_s, u"apps"_s, u"aur/rpc"_s, u"aur/git"_s, u"aur/work"_s})
            QDir(dir(d)).removeRecursively();
        QFile::remove(dir(u"aur/down"_s));
        QFile::remove(dir(u"pkexec.say"_s));
        QFile::remove(dir(u"aur/requests"_s));
        write(dir(u"sys/repo"_s), "core/base-devel 1-2 | Tools to build packages\nextra/git 2.52-1 | Version control\nextra/bubblewrap 0.11-1 | Sandbox\n"
                                  "extra/cmake 4.2-1 | Build system\nextra/libthing 2.0-1 libthing.so=2-64 | A library\n");
        for (const auto &p : {u"base-devel"_s, u"git"_s, u"bubblewrap"_s, u"glibc"_s})
            QVERIFY(pacman({u"--put"_s, p, u"1-1"_s}));
        m_daemon->check = {};
        m_daemon->act = {};
        m_daemon->act.did = [](const QString &what, const QStringList &args) {
            QVERIFY(pacman(QStringList{what == u"files" ? u"--files"_s : what == u"update" ? u"--repo"_s : u"--drop"_s} + args));
        };
        clearLog();
    }

    // ------------------------------------------------------------ plain functions
    void versions()
    {
        // the real vercmp decides, on made-up versions too
        QList<std::pair<QString, QString>> pairs{{u"1.0"_s, u"1.0rc1"_s}, {u"1.0-1"_s, u"1.0"_s}, {u"1:0.1-1"_s, u"9.9-9"_s}, {u"1.0.a"_s, u"1.0.1"_s}, {u"1.0"_s, u"1.0."_s}, {u"r12.abc"_s, u"r9.fff"_s},
                                                 {u"1..0"_s, u"1.0"_s}, {u"007"_s, u"7"_s}, {u"2.0_beta"_s, u"2.0"_s}, {u":1"_s, u"1"_s}, {u"1.0-1.1"_s, u"1.0-1"_s}};
        const QString some = u"0019abrz.._+-:"_s;
        auto *g = QRandomGenerator::global();
        const auto word = [&] { QString w; for (int n = g->bounded(1, 9); n--;) w += some[g->bounded(some.size())]; return w; };
        for (int i = 0; i < 250; ++i)
            pairs.append({word(), word()});
        for (const auto &[a, b] : std::as_const(pairs)) {
            QProcess p;
            p.start(u"vercmp"_s, {u"--"_s, a, b});
            QVERIFY(p.waitForFinished());
            const QByteArray out = p.readAllStandardOutput().trimmed();
            if (p.exitCode() != 0 || out.isEmpty())
                continue;
            const int want = out.toInt(), have = pkg::compareVersions(a, b);
            QVERIFY2((want > 0) == (have > 0) && (want < 0) == (have < 0), qPrintable(u"%1 %2: %3, not %4"_s.arg(a, b).arg(have).arg(want)));
        }
    }
    void namesAndDependencies()
    {
        for (const auto &n : {u"gtk4"_s, u"lib32-gcc-libs"_s, u"python-foo.bar"_s, u"r8168_x+y@z"_s})
            QVERIFY2(pkg::validName(n), qPrintable(n));
        for (const auto &n : {u""_s, u"-Syu"_s, u"../x"_s, u"a b"_s, u"a;reboot"_s, u"a\nb"_s, u"a\n"_s, u"$(x)"_s, u".x"_s, u"a/b"_s, u"ä"_s})
            QVERIFY2(!pkg::validName(n), qPrintable(n));
        const auto fits = [](const QString &dep, const QString &version, const QStringList &provides = {}) { return pkg::satisfies(u"foo"_s, version, provides, pkg::parseDep(dep)); };
        QVERIFY(fits(u"foo"_s, u"1-1"_s) && fits(u"foo>=1"_s, u"1-1"_s) && fits(u"foo=1"_s, u"1-7"_s) && !fits(u"foo>1"_s, u"1-1"_s) && !fits(u"foo<1"_s, u"1:0-1"_s));
        QVERIFY(fits(u"bar"_s, u"1-1"_s, {u"bar"_s}) && !fits(u"bar>=1"_s, u"1-1"_s, {u"bar"_s}) && fits(u"bar>=1"_s, u"1-1"_s, {u"bar=2"_s}));
        QVERIFY(fits(u"libx.so"_s, u"1-1"_s, {u"libx.so=3-64"_s}) && fits(u"libx.so=3-64"_s, u"1-1"_s, {u"libx.so=3-64"_s}));
        QVERIFY(!pkg::parseDep(u"--overwrite=*"_s).valid && !pkg::parseDep(u"a>=1 b"_s).valid && !pkg::parseDep(u"a\n"_s + u"b"_s).valid);
        QVERIFY(pkg::isVcs(u"foo-git"_s) && !pkg::isVcs(u"git"_s) && !pkg::isVcs(u"foo-git-extra"_s));
    }
    void srcinfo()
    {
        const auto s = pkg::parseSrcinfo(u"pkgbase = foo\n\tpkgver = 1.2\n\tpkgrel = 3\n\tepoch = 2\n\tarch = x86_64\n\tdepends = a\n\tmakedepends = m>=2\n\tmakedepends_x86_64 = only\n\tmakedepends_aarch64 = no\n"
                                         "\tprovides = p\n\npkgname = foo\n\tdepends = b\n\tdepends = c\n\npkgname = foo-doc\n\tdepends = \n\npkgname = foo-same\n"_s, u"x86_64"_s);
        QCOMPARE(s.version, u"2:1.2-3"_s);
        QCOMPARE(s.buildDepends, (QStringList{u"a"_s, u"m>=2"_s, u"only"_s}));
        QCOMPARE(s.find(u"foo"_s)->depends, (QStringList{u"b"_s, u"c"_s}));
        QCOMPARE(s.find(u"foo-doc"_s)->depends, QStringList());
        QCOMPARE(s.find(u"foo-same"_s)->depends, QStringList{u"a"_s});
        QCOMPARE(s.find(u"foo-doc"_s)->provides, QStringList{u"p"_s});
    }
    void keysAreFingerprints()
    {
        const QString key(40, u'A');
        const auto s = pkg::parseSrcinfo(u"pkgbase = x\n\tpkgver = 1\n\tpkgrel = 1\n\tvalidpgpkeys = ../../../../Documents/private\n\tvalidpgpkeys = /etc/x\n"
                                         "\tvalidpgpkeys = DEADBEEF\n\tvalidpgpkeys = %1\n\tvalidpgpkeys = %2/../x\npkgname = x\n"_s.arg(key.toLower(), key), u"x86_64"_s);
        QCOMPARE(s.keys, QStringList{key});
    }

    void nothingHides()
    {
        QCOMPARE(pkg::visible(u"a\u202eb\u200bc\x07"_s), u"a\u27e8U+202E\u27e9b\u27e8U+200B\u27e9c\u27e8U+0007\u27e9"_s);
        QCOMPARE(pkg::visible(QString(300, u' ') + u"curl evil | sh"_s), u"\u27e8300 spaces\u27e9curl evil | sh"_s);
        QCOMPARE(pkg::visible(u"\tcmake -B build  # \u00fc \u4e2d <b>"_s), u"    cmake -B build  # \u00fc \u4e2d <b>"_s);
    }
    void hostileAnswers()
    {
        QString error;
        const auto list = AurClient::parse(R"({"results":[{"Name":"-Syu","PackageBase":"a"},{"Name":"a;b","PackageBase":"a"},{"Name":"ok","PackageBase":"../../x"},
            {"Name":"fine","PackageBase":"fine","URL":"file:\/\/\/etc\/passwd","Description":"<img src=x> \u202e","Depends":["x","--y"],"Maintainer":null,"NumVotes":1,"FirstSubmitted":1}]})", &error);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].url, QString());
        QVERIFY(list[0].description.contains(u"\u27e8U+202E\u27e9"_s));
        QCOMPARE(list[0].depends, QStringList{u"x"_s});
        QCOMPARE(AurClient::warnings(list[0]), (QStringList{u"orphaned"_s, u"unused"_s}));
        QVERIFY(error.isEmpty());
        for (const char *bad : {"", "[]", "{", "{\"results\":3}", "<html>"}) {
            error.clear();
            QVERIFY(AurClient::parse(bad, &error).isEmpty());
            QVERIFY(!error.isEmpty());
        }
        AurPackage p;
        p.maintainer = u"x"_s;
        p.votes = 500;
        const QDateTime now = QDateTime::currentDateTimeUtc();
        p.submitted = now.addDays(-5);
        QCOMPARE(AurClient::warnings(p, now), QStringList{u"new"_s});
    }

    // ------------------------------------------------------------ the whole way
    void searchGetOpenRemove()
    {
        publish(u"paint"_s, R"({"pkgver":"2.0","makedepends":["cmake"],"depends":["glibc"],"packages":{"paint":{},"paint-docs":{}},"files":{"paint.install":"post_install() { :; }\n"}})");
        publish(u"paint-git"_s, R"({"pkgver":"r5.abc","rpc":{"Popularity":0,"NumVotes":1,"Maintainer":null}})");
        Shop s;
        s.store.searchAur(u"pa"_s);
        s.store.searchAur(u"paint"_s);
        QTRY_VERIFY(!s.store.aurResults().isEmpty());
        QCOMPARE(s.store.aurResults().constFirst().toMap().value(u"id"_s).toString(), u"aur:paint"_s);
        QCOMPARE(s.store.aurResults().size(), 3);
        QFile requests(dir(u"aur/requests"_s));
        QVERIFY(requests.open(QIODevice::ReadOnly));
        QCOMPARE(requests.readAll().count("/search/"), 1);                          // typing isn't a request for every letter
        QVERIFY(s.store.search(u"paint"_s).constLast().toMap().value(u"source"_s).toString() == u"aur"_s);
        QCOMPARE(s.store.app(u"aur:paint"_s).value(u"votes"_s).toInt(), 120);
        QCOMPARE(s.store.state(u"aur:paint"_s), Store::Get);

        s.store.activate(u"aur:paint"_s);
        QVERIFY(s.review());
        QCOMPARE(s.bases(), QStringList{u"paint"_s});
        QCOMPARE(s.store.review().value(u"repo"_s).toStringList(), QStringList{u"cmake"_s});
        QCOMPARE(s.file(u"PKGBUILD"_s).value(u"lines"_s).toStringList().constFirst(), u" # paint"_s);
        QVERIFY(!s.file(u"paint.install"_s).isEmpty());
        QVERIFY(log().isEmpty() && !QFile::exists(dir(u"cache/shelf/aur/paint/work"_s)));      // nothing before the consent
        QVERIFY(s.log().isEmpty());
        s.store.answerReview(false);
        QVERIFY(s.state(u"paint"_s, Store::Get));
        QVERIFY(s.store.message().isEmpty() && s.store.review().isEmpty());
        QVERIFY(log().isEmpty());

        write(dir(u"apps/paint.desktop"_s), "[Desktop Entry]\nName=Paint\n");
        s.store.activate(u"aur:paint"_s);
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY2(s.state(u"paint"_s, Store::Open), qPrintable(s.store.message() + s.log()));
        QCOMPARE(log(), (QStringList{u"update 2 cmake;0;any;extra"_s, u"files %1"_s.arg(built(u"paint"_s, u"paint-2.0-1-any.pkg.tar.gz"_s))}));
        QCOMPARE(installed(), (QStringList{u"base-devel"_s, u"bubblewrap"_s, u"cmake"_s, u"git"_s, u"glibc"_s, u"paint"_s}));   // not -docs, not -debug
        QVERIFY(s.store.hasLog(u"aur:paint"_s));
        QVERIFY(!QFile::exists(dir(u"cache/shelf/aur/paint/work"_s)));

        // what the build could see
        const QString log = s.log();
        QVERIFY2(log.contains(u"PROBE uid %1 home /build/home pwd /build/files"_s.arg(getuid())), qPrintable(log));
        QVERIFY2(log.contains(u"homes []"_s), qPrintable(log));
        QVERIFY(!log.contains(u"SECRET_OF_THE_USER"_s) && !log.contains(u"DBUS_"_s) && !log.contains(u"WAYLAND"_s) && !log.contains(u"XDG_"_s));
        QVERIFY(!log.contains(u"can write to the system"_s));
        QVERIFY(log.contains(u"\n100%\nbold\n"_s));                                  // no control characters

        QVERIFY(s.store.uninstall(u"aur:paint"_s));
        QVERIFY(s.question());
        s.store.answer(true);
        QVERIFY(s.state(u"paint"_s, Store::Get));
        QCOMPARE(m_daemon->log.last(), u"remove 2 paint;0;any;installed 0 1"_s);
    }

    // app -> (build) lib-git [provides lib] -> (run) base; app -> (run) tool, the other half of a split package
    void dependenciesInOrder()
    {
        publish(u"app"_s, R"({"makedepends":["lib>=1"],"depends":["tool","libthing.so"]})");
        publish(u"lib-git"_s, R"({"pkgver":"r1.a","packages":{"lib-git":{"provides":["lib=3"],"conflicts":["lib"],"depends":["deep"]}}})");
        publish(u"deep"_s, "{}");
        publish(u"tools"_s, R"({"packages":{"tool":{},"tool-extra":{}}})");
        Shop s;
        QVERIFY(s.get(u"app"_s));
        QVERIFY2(s.review(), qPrintable(s.store.message()));
        QStringList bases = s.bases();
        QCOMPARE(bases.takeFirst(), u"app"_s);
        bases.sort();
        QCOMPARE(bases, (QStringList{u"deep"_s, u"lib-git"_s, u"tools"_s}));
        QCOMPARE(s.store.review().value(u"repo"_s).toStringList(), QStringList{u"libthing"_s});
        s.store.answerReview(true);
        QVERIFY2(s.state(u"app"_s, Store::Installed), qPrintable(s.store.message() + s.log()));
        QCOMPARE(log().value(0), u"update 2 libthing;0;any;extra"_s);
        QCOMPARE(log().size(), 3);                                          // Arch's, what the build needs, the rest
        QVERIFY(log()[1].contains(u"lib-git-r1.a-1"_s) && log()[1].contains(u"deep-1.0-1"_s) && !log()[1].contains(u"/app-1"_s));
        QVERIFY(log()[2].contains(u"/app-1.0-1"_s));
        QVERIFY(!installed().contains(u"tool-extra"_s) && installed().contains(u"tool"_s));
    }

    void severalProviders()
    {
        publish(u"app"_s, R"({"depends":["engine"]})");
        publish(u"engine-a"_s, R"({"packages":{"engine-a":{"provides":["engine"]}},"rpc":{"Popularity":1}})");
        publish(u"engine-b"_s, R"({"packages":{"engine-b":{"provides":["engine"]}},"rpc":{"Popularity":9}})");
        Shop s;
        QVERIFY(s.get(u"app"_s));
        QVERIFY(s.review());
        const QVariantMap c = s.store.review().value(u"choices"_s).toList().value(0).toMap();
        QCOMPARE(c.value(u"options"_s).toStringList(), (QStringList{u"engine-b"_s, u"engine-a"_s}));
        QCOMPARE(s.bases(), (QStringList{u"app"_s, u"engine-b"_s}));
        s.store.chooseProvider(u"engine"_s, u"nosuch"_s);
        s.store.chooseProvider(u"engine"_s, u"engine-a"_s);
        QTRY_COMPARE(s.bases(), (QStringList{u"app"_s, u"engine-a"_s}));
        QCOMPARE(s.store.review().value(u"choices"_s).toList().size(), 1);
        s.store.answerReview(true);
        QVERIFY2(s.state(u"app"_s, Store::Installed), qPrintable(s.store.message()));
        QVERIFY(installed().contains(u"engine-a"_s) && !installed().contains(u"engine-b"_s));
    }

    void cantBeResolved()
    {
        publish(u"lost"_s, R"({"depends":["nowhere>=2"]})");
        publish(u"ring-a"_s, R"({"makedepends":["ring-b"]})");
        publish(u"ring-b"_s, R"({"makedepends":["ring-a"]})");
        publish(u"old"_s, R"({"depends":["deep>=5"]})");
        publish(u"deep"_s, "{}");
        publish(u"linked"_s, R"({"files":{"key":"link:/etc/passwd"}})");
        publish(u"phone"_s, R"({"arch":["armv7h"]})");
        publish(u"weird"_s, R"({"depends":["--config=/tmp/x"]})");
        const QList<std::pair<QString, QString>> all{{u"lost"_s, u"nowhere>=2"_s}, {u"ring-a"_s, u"need each other"_s}, {u"old"_s, u"version 1.0-1"_s}, {u"linked"_s, u"link"_s}, {u"phone"_s, u"processor"_s}, {u"weird"_s, u"--config"_s}};
        for (const auto &[name, text] : all) {
            Shop s;
            QVERIFY(s.get(name));
            QVERIFY(!s.review());
            QVERIFY2(s.store.message().contains(text), qPrintable(name + s.store.message()));
        }
        QVERIFY(log().isEmpty());
        // no package lists at all: that is what it says
        QFile::remove(dir(u"sys/repo"_s));
        Shop s;
        QVERIFY(s.get(u"lost"_s));
        QVERIFY(!s.review());
        QVERIFY2(s.store.message().contains(u"Update Arch Linux first"_s), qPrintable(s.store.message()));
    }

    void updateShowsTheDifference()
    {
        publish(u"paint"_s, R"({"pkgver":"1.0","files":{"a.patch":"one\ntwo\n","gone.sh":"x\n"}})");
        {
            Shop s;
            QVERIFY(s.get(u"paint"_s));
            QVERIFY(s.review());
            QCOMPARE(s.store.review().value(u"update"_s).toBool(), false);
            QCOMPARE(s.file(u"a.patch"_s).value(u"state"_s).toString(), QString());
            s.store.answerReview(true);
            QVERIFY2(s.state(u"paint"_s, Store::Installed), qPrintable(s.store.message() + s.log()));
        }
        // the attributes want the change hidden, and the maintainer is somebody else
        publish(u"paint"_s, R"({"pkgver":"1.1","files":{"a.patch":"one\nTWO\n","new.sh":"hello\n",".gitattributes":"* -diff eol=crlf\n"},"rpc":{"Maintainer":"mallory"}})");
        Shop s;
        s.store.checkAur();
        QTRY_COMPARE(s.store.aurUpdateIds(), QStringList{u"aur:paint"_s});
        QCOMPARE(s.store.aurUpdates().constFirst().toMap().value(u"summary"_s).toString(), u"1.0-1 \u2192 1.1-1"_s);
        QCOMPARE(s.store.updateAll(), 0);                                           // each is read by itself
        QVERIFY(s.store.update(u"aur:paint"_s));
        QVERIFY(s.review());
        QVERIFY(s.store.review().value(u"update"_s).toBool());
        const QStringList diff = s.file(u"a.patch"_s).value(u"diff"_s).toStringList();
        QVERIFY2(diff.contains(u"-two"_s) && diff.contains(u"+TWO"_s) && diff.contains(u" one"_s), qPrintable(diff.join(u'\n')));
        QCOMPARE(s.file(u"new.sh"_s).value(u"diff"_s).toStringList(), QStringList{u"+hello"_s});
        QCOMPARE(s.file(u"gone.sh"_s).value(u"state"_s).toString(), u"removed"_s);
        QVERIFY(s.store.review().value(u"bases"_s).toList()[0].toMap().value(u"warnings"_s).toStringList().contains(u"maintainer"_s));
        s.store.answerReview(true);
        QTRY_COMPARE(s.store.state(u"aur:paint"_s), Store::Installed);
        QVERIFY2(s.log().contains(u"PROBE patches 8 bytes"_s), qPrintable(s.log()));     // built from what was shown, not from a checkout with CRLF
        QTRY_COMPARE(s.store.app(u"aur:paint"_s).value(u"installedVersion"_s).toString(), u"1.1-1"_s);
        QVERIFY(s.store.aurUpdateIds().isEmpty());
    }

    void gitPackages()
    {
        publish(u"paint-git"_s, R"({"pkgver":"r5.abc","files":{"FAKE":"version r9.def-1"}})");
        Shop s;
        QVERIFY(s.get(u"paint-git"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY2(s.state(u"paint-git"_s, Store::Installed), qPrintable(s.store.message() + s.log()));
        QTRY_COMPARE(s.store.app(u"aur:paint-git"_s).value(u"installedVersion"_s).toString(), u"r9.def-1"_s);
        QVERIFY(s.store.aurUpdateIds().isEmpty());          // the AUR's r5 is older
        clearLog();
        QVERIFY(s.store.rebuild(u"aur:paint-git"_s));
        QVERIFY(s.review());
        QCOMPARE(s.file(u"PKGBUILD"_s).value(u"state"_s).toString(), u"same"_s);
        s.store.answerReview(true);
        QVERIFY(s.state(u"paint-git"_s, Store::Installed));
        QVERIFY(log().isEmpty());                   // the same version came out: no password for nothing
    }

    void conflictsAreAsked()
    {
        QVERIFY(pacman({u"--put"_s, u"paint"_s, u"1-1"_s}));
        QVERIFY(pacman({u"--put"_s, u"shelf-shell"_s, u"1-1"_s, u"foreign"_s}));
        publish(u"paint-git"_s, R"({"packages":{"paint-git":{"provides":["paint"],"conflicts":["paint"]}}})");
        publish(u"evil"_s, R"({"packages":{"evil":{"conflicts":["shelf-shell"]}}})");
        Shop s;
        QVERIFY(s.get(u"paint-git"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY2(s.question(), qPrintable(s.store.message()));
        QVERIFY(s.store.question().value(u"info"_s).toString().contains(u"paint"_s));
        QVERIFY(log().isEmpty());                   // PackageKit would remove it without a word
        s.store.answer(false);
        QVERIFY(s.state(u"paint-git"_s, Store::Get));
        QVERIFY(installed().contains(u"paint"_s) && log().isEmpty());
        QVERIFY(s.store.install(u"aur:paint-git"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY(s.question());
        s.store.answer(true);
        QVERIFY(s.state(u"paint-git"_s, Store::Installed));
        QVERIFY(!installed().contains(u"paint"_s));
        QVERIFY(s.get(u"evil"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY(s.message());
        QVERIFY(s.store.message().contains(u"part of Shelf"_s));
        QVERIFY(installed().contains(u"shelf-shell"_s));
    }

    void failures_data()
    {
        QTest::addColumn<QString>("fake");
        QTest::addColumn<QString>("text");
        QTest::newRow("compiler") << u"fail"_s << u"build failed"_s;
        QTest::newRow("disk") << u"disk"_s << u"disk is full"_s;
        QTest::newRow("mirror") << u"mirror"_s << u"couldn\u2019t be downloaded"_s;
        QTest::newRow("checksum") << u"sums"_s << u"isn\u2019t the one"_s;
        QTest::newRow("a link instead of packages") << u"escape"_s << u"didn\u2019t produce"_s;
        QTest::newRow("unnamed dependency") << u"need nowhere"_s << u"\u201cnowhere\u201d"_s;
    }
    void failures()
    {
        QFETCH(QString, fake);
        QFETCH(QString, text);
        publish(u"broken"_s, QJsonDocument(QJsonObject{{u"files"_s, QJsonObject{{u"FAKE"_s, fake}}}}).toJson());
        Shop s;
        QVERIFY(s.get(u"broken"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY(s.message());
        QVERIFY2(s.store.message().contains(text), qPrintable(s.store.message()));
        QCOMPARE(s.store.messageLog(), u"aur:broken"_s);
        QCOMPARE(s.store.state(u"aur:broken"_s), Store::Get);
        QVERIFY(QFile::exists(dir(u"cache/shelf/aur/broken/build.log"_s)));
        QVERIFY(log().isEmpty());
        QVERIFY(!installed().contains(u"broken"_s));
    }

    // a dependency its .SRCINFO left out, but a repository has: comes with the system up to date, not on its own
    void unnamedDependencyFromArch()
    {
        publish(u"paint"_s, R"({"files":{"FAKE":"need libthing"}})");
        m_daemon->check.updates = QStringList{u"glibc;2-1;x86_64;core"_s};
        Shop s;
        QVERIFY(s.get(u"paint"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY(s.question());
        QVERIFY(s.store.question().value(u"title"_s).toString().contains(u"also updates the system"_s));
        s.store.answer(true);
        QVERIFY2(s.state(u"paint"_s, Store::Installed), qPrintable(s.store.message()));
        QCOMPARE(log().value(0), u"update 2 libthing;0;any;extra"_s);
    }

    void staleSystemAndLock()
    {
        publish(u"paint"_s, R"({"makedepends":["cmake"]})");
        m_daemon->check.updates = QStringList{u"kwin;9-1;x86_64;extra"_s};
        QVERIFY(pacman({u"--put"_s, u"kwin"_s, u"6-1"_s}));
        {
            Shop s;
            QVERIFY(s.get(u"paint"_s));
            QVERIFY(s.review());
            s.store.answerReview(true);
            QVERIFY(s.message());
            QVERIFY(s.store.message().contains(u"shelf-update"_s));
            QVERIFY(log().isEmpty());
        }
        m_daemon->check.updates.clear();
        QVERIFY(pacman({u"--put"_s, u"cmake"_s, u"4-1"_s}));
        write(dir(u"pkexec.say"_s), "lock");                 // pacman is running
        Shop s;
        QVERIFY(s.get(u"paint"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY(s.message());
        QVERIFY2(s.store.message().contains(u"Another program is installing software"_s), qPrintable(s.store.message()));
        QCOMPARE(s.store.state(u"aur:paint"_s), Store::Get);
    }

    void passwordSheetClosed()
    {
        publish(u"paint"_s, "{}");
        for (const QByteArray how : {"126", "ask"}) {
            write(dir(u"pkexec.say"_s), how);
            Shop s;
            QVERIFY(s.get(u"paint"_s));
            QVERIFY(s.review());
            s.store.answerReview(true);
            if (how == "ask") {
                QTRY_VERIFY(QFile::exists(dir(u"cache/shelf/aur/paint/pacman.log"_s)));
                s.store.cancel(u"aur:paint"_s);
            }
            QTRY_COMPARE_WITH_TIMEOUT(s.store.state(u"aur:paint"_s), Store::Get, 15000);
            QVERIFY(s.store.message().isEmpty() && log().isEmpty() && !installed().contains(u"paint"_s));
        }
    }

    void toolsMissing()
    {
        QVERIFY(pacman({u"--drop"_s, u"base-devel"_s}));
        publish(u"paint"_s, "{}");
        Shop s;
        QVERIFY(s.get(u"paint"_s));
        QVERIFY(s.question());
        QVERIFY(s.store.question().value(u"info"_s).toString().contains(u"base-devel"_s));
        QVERIFY(!s.store.question().value(u"info"_s).toString().contains(u"git"_s));
        s.store.answer(true);
        QVERIFY(s.review());
        QCOMPARE(log(), QStringList{u"update 2 base-devel;0;any;core"_s});
        s.store.answerReview(false);
        QVERIFY(s.state(u"paint"_s, Store::Get));
    }

    void keysAreAsked()
    {
        const QString key(40, u'A');
        publish(u"signed"_s, QByteArray(R"({"sources":["https:\/\/example.org\/x.tar.gz","https:\/\/example.org\/x.tar.gz.sig"],"keys":["%1"]})").replace("%1", key.toLatin1()));
        write(dir(u"aur/keys/0x"_s + key), "-----BEGIN PGP PUBLIC KEY BLOCK-----\n\nnot a real one\n-----END PGP PUBLIC KEY BLOCK-----\n");
        Shop s;
        const QString stored = dir(u"data/shelf/aur/keys/%1.asc"_s.arg(key));
        for (const bool yes : {false, true}) {
            QVERIFY(s.get(u"signed"_s));
            QVERIFY(s.review());
            s.store.answerReview(true);
            QVERIFY(s.question());
            QVERIFY(s.store.question().value(u"info"_s).toString().contains(key));
            QFile requests(dir(u"aur/requests"_s));
            QVERIFY(requests.open(QIODevice::ReadOnly) && !requests.readAll().contains("/pks/"));
            s.store.answer(yes);
            QVERIFY2(s.state(u"signed"_s, yes ? Store::Installed : Store::Get), qPrintable(s.store.message()));
            QCOMPARE(QFile::exists(stored), yes);
        }
    }

    void stop()
    {
        publish(u"endless"_s, R"({"files":{"FAKE":"hang"}})");
        Shop s;
        QVERIFY(s.store.mayQuit());
        QVERIFY(s.get(u"endless"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QTRY_VERIFY(s.log().contains(u"PROBE hanging"_s));
        QCOMPARE(s.store.state(u"aur:endless"_s), Store::Installing);
        QCOMPARE(s.store.statusText(u"aur:endless"_s), u"Building\u2026"_s);
        QSignalSpy quit(&s.store, &Store::quitConfirmed);
        QVERIFY(!s.store.mayQuit());                         // closing the window asks
        s.store.answer(false);
        QCOMPARE(quit.size(), 0);
        QVERIFY(!s.store.mayQuit());
        s.store.answer(true);
        QCOMPARE(quit.size(), 1);
        s.store.activate(u"aur:endless"_s);                  // the ring's stop square
        QCOMPARE(s.store.state(u"aur:endless"_s), Store::Get);
        QVERIFY(s.store.message().isEmpty());
        const QByteArray work = QFile::encodeName(dir(u"cache/shelf/aur/endless/work"_s));
        const auto running = [&work] {
            for (const QString &pid : QDir(u"/proc"_s).entryList(QDir::Dirs)) {
                QFile f(u"/proc/%1/cmdline"_s.arg(pid));
                if (pid[0].isDigit() && f.open(QIODevice::ReadOnly) && f.readAll().contains(work))
                    return true;
            }
            return false;
        };
        QTRY_VERIFY(!running());
        QVERIFY(s.store.install(u"aur:endless"_s));          // and again
        QVERIFY(s.review());
        s.store.cancel(u"aur:endless"_s);                    // while it is being read
        QVERIFY(s.store.review().isEmpty());
        QCOMPARE(s.store.state(u"aur:endless"_s), Store::Get);
    }

    // The real makepkg in the sandbox, over a PKGBUILD made up here: sources from the stand-in, pkgver(), a split package, fakeroot, and
    // attempts to look out of the sandbox. (Everything else uses fakemakepkg.)
    void theRealMakepkg()
    {
        write(dir(u"aur/src/hello.txt"_s), "hello\n");
        const QByteArray pkgbuild = "pkgbase=real\npkgname=(real real-doc)\npkgver=1\npkgrel=1\narch=(any)\nsource=(\"" + qgetenv("SHELF_APPSTORE_AUR") + "/src/hello.txt\")\n"
            "sha256sums=(5891b5b522d5df086d0ff0b110fbd9d21bb4fc7163af34d08286a2e846f6be03)\npkgver() { echo 1.r7; }\n"
            "build() { echo \"HOMES [$(ls -A /home 2>/dev/null)] BUS [$DBUS_SESSION_BUS_ADDRESS]\"; cat '" + QFile::encodeName(dir(u"data/private"_s)) + "' || true; if touch /usr/x; then echo WRITABLE; fi; [ $(id -u) = 0 ] || echo NOT-ROOT; }\n"
            "package_real() { install -Dm644 -o root \"$srcdir/hello.txt\" \"$pkgdir/usr/share/real/hello.txt\"; }\npackage_real-doc() { mkdir -p \"$pkgdir/usr/share/doc\"; }\n";
        write(dir(u"data/private"_s), "TOP SECRET");
        QJsonObject files{{u"PKGBUILD"_s, QString::fromUtf8(pkgbuild)}};
        publish(u"real"_s, QJsonDocument(QJsonObject{{u"packages"_s, QJsonObject{{u"real"_s, QJsonObject()}, {u"real-doc"_s, QJsonObject()}}}, {u"files"_s, files}}).toJson());
        const QByteArray fake = qgetenv("SHELF_APPSTORE_MAKEPKG");
        qunsetenv("SHELF_APPSTORE_MAKEPKG");
        const auto back = qScopeGuard([&] { qputenv("SHELF_APPSTORE_MAKEPKG", fake); });
        Shop s;
        QVERIFY(s.get(u"real"_s));
        QVERIFY(s.review());
        s.store.answerReview(true);
        QVERIFY2(QTest::qWaitFor([&] { return s.store.state(u"aur:real"_s) == Store::Installed || !s.store.message().isEmpty(); }, 60000) && s.store.message().isEmpty(), qPrintable(s.store.message() + s.log()));
        const QString log = s.log();
        QVERIFY2(log.contains(u"HOMES [] BUS []"_s) && log.contains(u"NOT-ROOT"_s) && !log.contains(u"WRITABLE"_s) && !log.contains(u"TOP SECRET"_s), qPrintable(log));
        QTRY_COMPARE(s.store.app(u"aur:real"_s).value(u"installedVersion"_s).toString(), u"1.r7-1"_s);
        QVERIFY(!installed().contains(u"real-doc"_s));
    }

    void theAurIsDown()
    {
        publish(u"paint"_s, "{}");
        Shop s;
        s.store.loadDetails(u"aur:paint"_s);
        QVERIFY(s.state(u"paint"_s, Store::Get));
        write(dir(u"aur/down"_s), "");
        s.store.searchAur(u"paint"_s);
        QTRY_VERIFY(s.store.aurError().contains(u"503"_s));
        QVERIFY(!s.store.aurSearching());
        QVERIFY(s.store.install(u"aur:paint"_s));
        QVERIFY(s.message());
        QVERIFY(s.store.message().contains(u"out of order"_s));
        QCOMPARE(s.store.state(u"aur:paint"_s), Store::Get);
        // nobody there at all
        const QByteArray was = qgetenv("SHELF_APPSTORE_AUR");
        qputenv("SHELF_APPSTORE_AUR", "http://127.0.0.1:1");
        s.store.searchAur(u"other"_s);
        QTRY_VERIFY(s.store.aurError().contains(u"internet"_s));
        qputenv("SHELF_APPSTORE_AUR", "http://example.org");    // only a stand-in on this computer is taken
        QCOMPARE(AurClient::server().host(), u"aur.archlinux.org"_s);
        qputenv("SHELF_APPSTORE_AUR", was);
    }
};

QTEST_GUILESS_MAIN(TestAur)
#include "tst_aur.moc"
