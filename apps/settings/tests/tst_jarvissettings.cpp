// System Settings > Jarvis backend: memories are listed from and deleted in the daemon's SQLite file, retention and
// voice options land in agent.json, MCP servers are added / marked read-only / switched off / removed there.
// Temp XDG dirs, PATH without secret-tool and no session bus (CMake ENVIRONMENT): never the real keychain or config.
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
};

QTEST_GUILESS_MAIN(TestJarvisSettings)
#include "tst_jarvissettings.moc"
