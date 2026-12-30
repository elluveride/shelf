// System Settings > Jarvis backend: memories are listed from and deleted in the daemon's SQLite file, retention and
// voice options land in agent.json, MCP servers are added / marked read-only / switched off / removed there.
// Temp XDG dirs, PATH without secret-tool and no session bus (CMake ENVIRONMENT): never the real keychain or config.
// Claude account states (not installed / signed out / signed in, auth mode) run against agent/tests/fake_claude.py;
// SHELF_AGENT_CLAUDE pins a nonexistent path otherwise, so a real `claude` on the machine is never asked.
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QDir>

#include "jarvissettings.h"

using namespace Qt::StringLiterals;

class TestJarvisSettings : public QObject
{
    Q_OBJECT
    QTemporaryDir m_config, m_data;

    QJsonObject config() const
    {
        QFile f(JarvisSettings::configPath());
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return QJsonDocument::fromJson(f.readAll()).object();
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_CONFIG_HOME", m_config.path().toLocal8Bit());
        qputenv("XDG_DATA_HOME", m_data.path().toLocal8Bit());
        qputenv("SHELF_AGENT_CLAUDE", "/nonexistent/claude");
        qputenv("FAKE_CLAUDE_HOME", (m_data.path() + u"/fake-claude"_s).toLocal8Bit());
        QVERIFY(JarvisSettings::configPath().startsWith(m_config.path()));
        QVERIFY(JarvisSettings::memoryPath().startsWith(m_data.path()));
        // the daemon's schema (agent/shelf_agent/memory.py), written the way the daemon does
        QDir().mkpath(m_data.path() + u"/shelf/agent"_s);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"seed"_s);
            db.setDatabaseName(JarvisSettings::memoryPath());
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec(u"CREATE TABLE memories (id INTEGER PRIMARY KEY AUTOINCREMENT, text TEXT NOT NULL, "
                           "created REAL NOT NULL, conversation TEXT NOT NULL DEFAULT '')"_s));
            QVERIFY(q.exec(u"INSERT INTO memories(text, created) VALUES ('My 5K PB is 19:40', 1765000000), "
                           "('I run on Tuesdays', 1765100000), ('Locker 12', 1765200000)"_s));
            db.close();
        }
        QSqlDatabase::removeDatabase(u"seed"_s);
        QFile f(JarvisSettings::configPath());
        QDir().mkpath(m_config.path() + u"/shelf"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"enabled": true, "webSearch": false, "mcpServers": {"strava": {"command": "strava-mcp", "args": ["--stdio"]}}})");
    }

    void memories()
    {
        JarvisSettings s;
        QCOMPARE(s.memories().size(), 3);
        QCOMPARE(s.memories().first().toMap().value(u"text"_s).toString(), u"Locker 12"_s);   // newest first
        const qint64 id = s.memories().at(1).toMap().value(u"id"_s).toLongLong();
        s.deleteMemory(id);
        QCOMPARE(s.memories().size(), 2);
        for (const auto &m : s.memories())
            QVERIFY(m.toMap().value(u"text"_s).toString() != u"I run on Tuesdays"_s);
        s.clearMemories();
        QCOMPARE(s.memories().size(), 0);
        JarvisSettings again;   // gone from the file, not just from the list
        QCOMPARE(again.memories().size(), 0);
        s.setMemoryEnabled(false);
        QCOMPARE(config().value(u"memory"_s).toBool(true), false);
        QCOMPARE(config().value(u"webSearch"_s).toBool(true), false);   // keys this pane doesn't own survive
    }

    void retentionAndVoice()
    {
        JarvisSettings s;
        s.setHistoryDays(90);
        QCOMPARE(config().value(u"historyDays"_s).toInt(), 90);
        s.setSpeakAnswers(false);
        QCOMPARE(config().value(u"voice"_s).toObject().value(u"speakAnswers"_s).toBool(true), false);
        QVERIFY(!s.daemonRunning());
    }

    void mcpServers()
    {
        JarvisSettings s;
        QCOMPARE(s.mcpServers().size(), 1);
        auto strava = s.mcpServers().first().toMap();
        QCOMPARE(strava.value(u"target"_s).toString(), u"strava-mcp --stdio"_s);
        QCOMPARE(strava.value(u"readOnly"_s).toBool(), false);   // consequential by default
        QVERIFY(!s.addMcpServer(u"strava"_s, u"x"_s, false).isEmpty());   // duplicate name refused
        QVERIFY(!s.addMcpServer(u""_s, u"x"_s, false).isEmpty());
        QCOMPARE(s.addMcpServer(u"github"_s, u"https://mcp.example/mcp"_s, false), QString());
        QCOMPARE(s.addMcpServer(u"notes"_s, u"notes-mcp --root '/home/u/My Notes'"_s, false), QString());
        const QJsonObject servers = config().value(u"mcpServers"_s).toObject();
        QCOMPARE(servers.value(u"github"_s).toObject().value(u"url"_s).toString(), u"https://mcp.example/mcp"_s);
        QCOMPARE(servers.value(u"notes"_s).toObject().value(u"args"_s).toArray().at(1).toString(), u"/home/u/My Notes"_s);
        QCOMPARE(servers.value(u"notes"_s).toObject().value(u"readOnly"_s).toBool(true), false);
        s.setMcpReadOnly(u"notes"_s, true);
        s.setMcpEnabled(u"github"_s, false);
        QCOMPARE(config().value(u"mcpServers"_s).toObject().value(u"notes"_s).toObject().value(u"readOnly"_s).toBool(), true);
        QCOMPARE(config().value(u"mcpServers"_s).toObject().value(u"github"_s).toObject().value(u"enabled"_s).toBool(true), false);
        s.removeMcpServer(u"strava"_s);
        QCOMPARE(s.mcpServers().size(), 2);
        QVERIFY(!config().value(u"mcpServers"_s).toObject().contains(u"strava"_s));
    }

    void claudeAccount()
    {
        // a launcher with an absolute interpreter: PATH is /nonexistent here, so `#!/usr/bin/env python3` can't work
        const QString launcher = m_data.path() + u"/claude"_s;
        {
            QFile f(launcher);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("#!/bin/sh\nexec " SHELF_TEST_PYTHON " " SHELF_FAKE_CLAUDE " \"$@\"\n");
            f.close();
            QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        }
        JarvisSettings s;
        QCOMPARE(s.claudeState(), u"notInstalled"_s);   // SHELF_AGENT_CLAUDE points nowhere
        QVERIFY(s.usingClaude());                         // auto + no API key = the Claude account
        QVERIFY(s.installCommand().contains(u"https://claude.ai/install.sh"_s));
        QCOMPARE(s.aurPackage(), u"claude-code"_s);

        QJsonObject o = config();
        o[u"claudePath"_s] = launcher;
        {
            QFile f(JarvisSettings::configPath());
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(o).toJson());
        }
        QCOMPARE(s.claudeExecutable(), launcher);
        s.checkClaude();
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedOut"_s, 10000);

        QDir().mkpath(m_data.path() + u"/fake-claude"_s);
        {
            QFile f(m_data.path() + u"/fake-claude/auth.json"_s);   // the fake's own "login", as `claude auth login` writes
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(R"({"email": "tanner@example.com", "subscriptionType": "max"})");
        }
        s.checkClaude();
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedIn"_s, 10000);
        QCOMPARE(s.claudeEmail(), u"tanner@example.com"_s);
        QCOMPARE(s.claudePlan(), u"Max"_s);

        s.setAuthMode(u"apiKey"_s);
        QCOMPARE(config().value(u"authMode"_s).toString(), u"apiKey"_s);
        QVERIFY(!s.usingClaude());
        s.setAuthMode(u"claude"_s);
        QVERIFY(s.usingClaude());
        s.setAuthMode(u"auto"_s);
        QVERIFY(!config().contains(u"authMode"_s));
        QCOMPARE(config().value(u"claudePath"_s).toString(), launcher);   // keys this pane doesn't own survive

        s.signOut();   // `claude auth logout`
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedOut"_s, 10000);
        QVERIFY(!QFile::exists(m_data.path() + u"/fake-claude/auth.json"_s));
        QVERIFY(s.claudeEmail().isEmpty());
    }

    // The setup path: install, update and sign in through a stand-in Terminal, and every way they can end
    void setup()
    {
        const QString bin = m_data.path() + u"/setup-bin"_s, claude = bin + u"/claude"_s, fail = m_data.path() + u"/fake-claude/fail"_s;
        QDir().mkpath(bin);
        QDir().mkpath(m_data.path() + u"/fake-claude"_s);
        const auto script = [](const QString &path, const QByteArray &body) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("#!/bin/bash\n" + body);
            f.close();
            QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        const QByteArray b = bin.toLocal8Bit();
        const QByteArray launcher = "exec " SHELF_TEST_PYTHON " " SHELF_FAKE_CLAUDE " \"$@\"\n";
        // Terminal: runs what comes after -e with stdin from the file "typed"; curl: never the network, an installer that
        // puts the fake CLI in place (or fails while "offline" exists)
        script(bin + u"/shelf-terminal"_s, "echo \"$@\" >> " + b + "/terminal.log\nshift\nPATH=" + b + ":/usr/bin exec \"$@\" < " + b + "/typed > "
                                               + b + "/terminal.out 2>&1\n");
        script(bin + u"/curl"_s, "[ -e " + b + "/offline ] && { echo 'curl: (6) Could not resolve host' >&2; exit 6; }\ncp "
                                     + b + "/claude.new " + b + "/claude; echo true\n");
        script(bin + u"/claude.new"_s, launcher);
        const auto put = [](const QString &path, const QByteArray &text) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(text);
        };
        put(bin + u"/typed"_s, "");
        QJsonObject o = config();
        o[u"claudePath"_s] = claude;
        put(JarvisSettings::configPath(), QJsonDocument(o).toJson());
        const QByteArray path = qgetenv("PATH");
        qputenv("XDG_RUNTIME_DIR", b);
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });

        JarvisSettings s;
        QCOMPARE(s.claudeState(), u"notInstalled"_s);
        s.installClaude();   // no Terminal at all
        QVERIFY(s.accountStep().isEmpty());
        QVERIFY(s.claudeMessage().contains(u"Terminal"_s));
        qputenv("PATH", b);

        put(bin + u"/offline"_s, "");
        s.installClaude();
        QCOMPARE(s.accountStep(), u"install"_s);
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QCOMPARE(s.claudeState(), u"notInstalled"_s);
        QVERIFY(s.claudeMessage().contains(u"internet connection"_s));

        QFile::remove(bin + u"/offline"_s);
        put(fail, "old");
        s.installClaude();
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"outdated"_s, 15000);
        QCOMPARE(s.claudeVersion(), u"2.1.90"_s);
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        s.updateClaude();    // the fake's `claude update` cures it
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedOut"_s, 15000);
        QVERIFY(!JarvisSettings::outdated(s.claudeVersion()));
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY2(s.claudeMessage().isEmpty(), qPrintable(s.claudeMessage()));

        s.signIn();          // nobody at the keyboard: cancelled
        QCOMPARE(s.accountStep(), u"signIn"_s);
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QCOMPARE(s.claudeState(), u"signedOut"_s);
        QVERIFY(s.claudeMessage().contains(u"cancelled"_s) && s.claudeMessage().contains(u"Sign In"_s));

        put(bin + u"/typed"_s, "\n");
        s.setAuthMode(u"apiKey"_s);
        s.signIn();          // signing in means using the plan
        QVERIFY(s.usingClaude());
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedIn"_s, 15000);
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY(s.claudeMessage().isEmpty());

        put(fail, "broken");
        s.checkClaude();
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"error"_s, 15000);
        QVERIFY(s.claudeMessage().contains(u"Install it again"_s));
        QFile::remove(fail);
        QVERIFY(QDir(bin).entryList({u"shelf-jarvis-step-*"_s}).isEmpty());   // no leftovers
        s.setAuthMode(u"auto"_s);
        s.signOut();
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedOut"_s, 15000);
    }

    // Closing the Terminal window counts as cancelled
    void closedTerminal()
    {
        const QString bin = m_data.path() + u"/setup-bin"_s;
        QFile t(bin + u"/shelf-terminal"_s);
        QVERIFY(t.open(QIODevice::WriteOnly | QIODevice::Truncate));
        t.write("#!/bin/bash\nshift\nPATH=/usr/bin\nsetsid \"$@\" < <(sleep 30) > /dev/null 2>&1 &\nsleep 1.5; kill -HUP -- -$!\n");
        t.close();
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", bin.toLocal8Bit());
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        JarvisSettings s;
        QTRY_COMPARE_WITH_TIMEOUT(s.claudeState(), u"signedOut"_s, 15000);
        s.signIn();
        QCOMPARE(s.accountStep(), u"signIn"_s);
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY(s.claudeMessage().contains(u"cancelled"_s));
    }

    void screenAwareness()
    {
        JarvisSettings s;
        QVERIFY(!s.screenAwareness());   // off until turned on
        s.setScreenAwareness(true);
        QCOMPARE(config().value(u"screenAwareness"_s), QJsonValue(true));
        QVERIFY(JarvisSettings().screenAwareness());
        s.setScreenAwareness(false);
        QVERIFY(!config().contains(u"screenAwareness"_s));
        QJsonObject o = config();
        o[u"screenAwareness"_s] = u"yes"_s;   // only a plain true counts, as in the daemon
        QFile f(JarvisSettings::configPath());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(o).toJson());
        f.close();
        QVERIFY(!JarvisSettings().screenAwareness());
        s.setScreenAwareness(true);
        s.setScreenAwareness(false);
    }

    // On this computer: the daemon's answer (GetLocalStatus) becomes words and a list; Claude isn't asked
    void localModel()
    {
        const QString bin = m_data.path() + u"/setup-bin"_s, called = m_data.path() + u"/claude-called"_s;
        const auto put = [](const QString &path, const QByteArray &text, bool run = false) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(text);
            f.close();
            if (run)
                QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        QJsonObject o = config();
        const QJsonValue claudeBefore = o.value(u"claudePath"_s);
        o[u"claudePath"_s] = QString(bin + u"/spy"_s);
        put(bin + u"/spy"_s, "#!/bin/bash\necho x >> " + called.toLocal8Bit() + "\n", true);
        o[u"authMode"_s] = u"local"_s;
        put(JarvisSettings::configPath(), QJsonDocument(o).toJson());

        JarvisSettings s;
        QVERIFY(s.usingLocal() && !s.usingClaude());
        QCOMPARE(s.runMode(), u"local"_s);
        QTRY_COMPARE(s.localState(), u"noAgent"_s);      // no bus here
        s.refresh();
        QTest::qWait(300);
        QVERIFY2(!QFile::exists(called), "the Claude CLI was started");

        for (const char *state : {"notInstalled", "notRunning", "noModels"}) {
            s.takeLocalStatus(QStringLiteral(R"({"state": "%1", "message": "", "models": [], "model": ""})").arg(QLatin1String(state)));
            QCOMPARE(s.localState(), QLatin1String(state));
            QVERIFY(s.modelOptions().isEmpty());
        }
        const QString ready = uR"({"state": "ready", "message": "", "cloud": 1, "model": "%1", "models": [
            {"name": "tiny:1b", "bytes": 800000000, "tools": false}, {"name": "qwen3:4b", "bytes": 2500000000, "tools": true}],
            "chosen": {"name": "%1", "tools": true, "pictures": false, "window": 4096, "leftOut": ["weather"], "canHaveRoom": true}})"_s;
        s.takeLocalStatus(ready.arg(u"qwen3:4b"_s));
        QCOMPARE(s.model(), u"qwen3:4b"_s);               // nothing was chosen yet: the first one that can use tools
        QCOMPARE(config().value(u"localModel"_s).toString(), u"qwen3:4b"_s);
        QCOMPARE(s.modelOptions().size(), 2);
        QVERIFY(s.modelOptions().at(1).toMap().value(u"text"_s).toString().contains(u"2.5"_s));
        QCOMPARE(s.localChosen().value(u"window"_s).toInt(), 4096);
        s.setModel(u"tiny:1b"_s);
        s.takeLocalStatus(ready.arg(u"tiny:1b"_s));
        QCOMPARE(s.model(), u"tiny:1b"_s);                // his choice stays
        s.setModel(u"gone:1b"_s);
        QCOMPARE(s.modelOptions().size(), 3);              // still shown, so that he sees what is missing

        // names: Terminal gets nothing but a model's name
        for (const QString &bad : {u""_s, u"x; rm -rf ~"_s, u"$(id)"_s, u"-h"_s, u"a b"_s, u"glm-5.4:cloud"_s, u"gpt-oss:120b-cloud"_s, u"a`b`"_s})
            QVERIFY2(!s.getModel(bad).isEmpty(), qPrintable(bad));
        QVERIFY(s.accountStep().isEmpty());

        const QByteArray path = qgetenv("PATH"), b = bin.toLocal8Bit();
        qputenv("PATH", b);
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        put(bin + u"/typed"_s, "\n");
        put(bin + u"/shelf-terminal"_s, "#!/bin/bash\nshift\nPATH=" + b + ":/usr/bin exec \"$@\" < " + b + "/typed > " + b + "/terminal.out 2>&1\n", true);
        put(bin + u"/ollama"_s, "#!/bin/bash\necho \"$@\" >> " + b + "/ollama.log\n[ \"$2\" != broken ]\n", true);
        put(bin + u"/sudo"_s, "#!/bin/bash\necho \"$@\" >> " + b + "/sudo.log\nexit 1\n", true);     // never the real one
        QVERIFY(s.getModel(u" qwen3:4b "_s).isEmpty());
        QCOMPARE(s.accountStep(), u"ollamaPull"_s);
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY(s.localNote().isEmpty());
        QVERIFY(s.getModel(u"broken"_s).isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY(s.localNote().contains(u"wasn't downloaded"_s));
        s.installOllama();
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY(s.localNote().contains(u"didn't finish"_s));
        s.startOllama();
        QTRY_COMPARE_WITH_TIMEOUT(s.accountStep(), QString(), 15000);
        QVERIFY(s.localNote().contains(u"didn't start"_s));
        const auto read = [](const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
        QCOMPARE(read(bin + u"/ollama.log"_s), u"pull qwen3:4b\npull broken\n"_s);
        QCOMPARE(read(bin + u"/sudo.log"_s), u"pacman -Syu --needed ollama\nsystemctl enable --now ollama\n"_s);
        QVERIFY(s.claudeMessage().isEmpty());

        QVERIFY2(!QFile::exists(called), "the Claude CLI was started");
        s.setAuthMode(u"claude"_s);      // now it may be
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(called), 10000);
        QCOMPARE(config().value(u"localModel"_s).toString(), u"gone:1b"_s);     // kept for the next time
        s.setAuthMode(u"auto"_s);
        o = config();
        o.remove(u"localModel"_s);
        o[u"claudePath"_s] = claudeBefore;
        put(JarvisSettings::configPath(), QJsonDocument(o).toJson());
    }

    // Model picker: per mode, its own agent.json key; "" (default) removes the key
    void modelChoice()
    {
        JarvisSettings s;
        s.setAuthMode(u"claude"_s);
        QCOMPARE(s.model(), QString());   // the plan's default: the daemon runs the CLI without --model
        QCOMPARE(s.modelOptions().first().toMap().value(u"value"_s).toString(), QString());
        s.setModel(u"sonnet"_s);
        QCOMPARE(config().value(u"claudeModel"_s).toString(), u"sonnet"_s);
        s.setAuthMode(u"apiKey"_s);
        QCOMPARE(s.model(), QString());   // Opus 5.5
        QVERIFY(s.modelOptions().first().toMap().value(u"text"_s).toString().contains(u"Opus 5.5"_s));
        s.setModel(u"claude-haiku-5-5"_s);
        QCOMPARE(config().value(u"model"_s).toString(), u"claude-haiku-5-5"_s);
        QCOMPARE(config().value(u"claudeModel"_s).toString(), u"sonnet"_s);   // the other mode's choice stays
        s.setModel(QString());
        QVERIFY(!config().contains(u"model"_s));
        JarvisSettings reread;   // persisted
        reread.setAuthMode(u"claude"_s);
        QCOMPARE(reread.model(), u"sonnet"_s);
        s.setAuthMode(u"auto"_s);
    }
};

QTEST_GUILESS_MAIN(TestJarvisSettings)
#include "tst_jarvissettings.moc"
