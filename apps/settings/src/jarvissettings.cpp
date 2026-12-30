#include "jarvissettings.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QCoreApplication>
#include <QDateTime>
#include <QDate>
#include <QJsonArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QTimer>
#include <QVersionNumber>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
// Must match agent/shelf_agent/keyring.py ATTRS
const QStringList kKeyAttrs{u"application"_s, u"shelf-agent"_s, u"type"_s, u"anthropic-api-key"_s};

QString secretTool() { return QStandardPaths::findExecutable(u"secret-tool"_s); }

// POSIX-shell-like split ('single', "double", backslash), the same as the daemon's shlex for a one-line command
QStringList splitShell(const QString &s)
{
    QStringList out;
    QString cur;
    bool any = false;
    QChar quote;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (!quote.isNull()) {
            if (c == quote)
                quote = QChar();
            else if (c == u'\\' && quote == u'"' && i + 1 < s.size())
                cur += s[++i];
            else
                cur += c;
        } else if (c == u'\'' || c == u'"') {
            quote = c;
            any = true;
        } else if (c == u'\\' && i + 1 < s.size()) {
            cur += s[++i];
            any = true;
        } else if (c.isSpace()) {
            if (any || !cur.isEmpty())
                out << cur;
            cur.clear();
            any = false;
        } else {
            cur += c;
        }
    }
    if (any || !cur.isEmpty())
        out << cur;
    return out;
}
}

JarvisSettings::JarvisSettings(QObject *parent)
    : QObject(parent)
{
    m_stepTimer = new QTimer(this);
    m_stepTimer->setInterval(1000);
    connect(m_stepTimer, &QTimer::timeout, this, &JarvisSettings::pollStep);
    load();
    refresh();
}

QString JarvisSettings::configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/agent.json"_s;
}

QString JarvisSettings::ledgerPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/agent/usage.sqlite3"_s;
}

QString JarvisSettings::defaultPersonality() const
{
    // One source: the daemon's own default, installed next to it
    const QString f = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"shelf/agent/default-personality.txt"_s);
    QFile file(f);
    if (!f.isEmpty() && file.open(QIODevice::ReadOnly))
        return QString::fromUtf8(file.readAll()).trimmed();
    return {};
}

void JarvisSettings::load()
{
    QFile f(configPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonValue en = o.value(u"enabled"_s);
    m_enabled = en.isBool() ? en.toBool() : !(en.isString() && en.toString().toLower() == u"false");
    if (o.contains(u"monthlyCapUsd"_s))
        m_cap = std::max(0.0, o.value(u"monthlyCapUsd"_s).toVariant().toDouble());
    m_personality = o.value(u"personality"_s).toString();
    if (m_personality.trimmed() == defaultPersonality())
        m_personality.clear();
    const QJsonValue mem = o.value(u"memory"_s);
    m_memoryEnabled = !(mem.isBool() && !mem.toBool());
    m_historyDays = std::max(0, o.value(u"historyDays"_s).toInt(0));
    m_screenAwareness = o.value(u"screenAwareness"_s).toBool(false);
    const QJsonValue speak = o.value(u"voice"_s).toObject().value(u"speakAnswers"_s);
    m_speakAnswers = !(speak.isBool() && !speak.toBool());
    const QString mode = o.value(u"authMode"_s).toString();
    m_authMode = (mode == u"claude" || mode == u"apiKey" || mode == u"local") ? mode : u"auto"_s;
    m_localModel = o.value(u"localModel"_s).toString().trimmed();
    m_claudeModel = o.value(u"claudeModel"_s).toString().trimmed();
    if (m_claudeModel == u"default")
        m_claudeModel.clear();
    m_apiModel = o.value(u"model"_s).toString().trimmed();
}

QJsonObject JarvisSettings::readConfig() const
{
    QFile f(configPath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void JarvisSettings::writeConfig(const QJsonObject &in)
{
    QJsonObject o = in;
    o.remove(u"apiKey"_s);
    QDir().mkpath(QFileInfo(configPath()).path());
    QSaveFile out(configPath());
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
        out.commit();
    }
}

void JarvisSettings::save()
{
    // keep keys this pane doesn't know (webSearch, future options); never write a key field
    QJsonObject o;
    {
        QFile f(configPath());
        if (f.open(QIODevice::ReadOnly))
            o = QJsonDocument::fromJson(f.readAll()).object();
    }
    o.remove(u"apiKey"_s);
    o[u"enabled"_s] = m_enabled;
    o[u"monthlyCapUsd"_s] = m_cap;
    if (m_personality.trimmed().isEmpty())
        o.remove(u"personality"_s);
    else
        o[u"personality"_s] = m_personality;
    QDir().mkpath(QFileInfo(configPath()).path());
    QSaveFile out(configPath());
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
        out.commit();
    }
}

void JarvisSettings::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    save();
    Q_EMIT changed();
}

void JarvisSettings::setMonthlyCapUsd(double cap)
{
    cap = std::clamp(cap, 0.0, 10000.0);
    if (qFuzzyCompare(cap + 1, m_cap + 1))
        return;
    m_cap = cap;
    save();
    Q_EMIT changed();
}

void JarvisSettings::setPersonality(const QString &text)
{
    const QString t = text.trimmed() == defaultPersonality() ? QString() : text;
    if (t == m_personality)
        return;
    m_personality = t;
    save();
    Q_EMIT changed();
}

bool JarvisSettings::secretServiceAvailable() const { return !secretTool().isEmpty(); }

void JarvisSettings::refresh()
{
    if (usingLocal()) {
        checkLocal();       // nothing is asked of Claude, not even whether he is signed in
    } else {
        checkClaude();
        checkKey();
    }
    readUsage();
    readMemories();
    readMcp();
    queryDaemon();
}

QString JarvisSettings::memoryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/shelf/agent/memory.sqlite3"_s;
}

void JarvisSettings::readMemories()
{
    m_memories.clear();
    if (QFileInfo::exists(memoryPath())) {   // never create it: no file = Jarvis hasn't remembered anything
        const QString conn = u"jarvis-memory"_s;
        {
            QSqlDatabase db = QSqlDatabase::contains(conn) ? QSqlDatabase::database(conn)
                                                           : QSqlDatabase::addDatabase(u"QSQLITE"_s, conn);
            db.setDatabaseName(memoryPath());
            if (db.open()) {
                QSqlQuery q(db);
                if (q.exec(u"SELECT id, text, created FROM memories ORDER BY id DESC"_s))
                    while (q.next())
                        m_memories.append(QVariantMap{{u"id"_s, q.value(0).toLongLong()}, {u"text"_s, q.value(1).toString()},
                                                      {u"created"_s, q.value(2).toDouble()}});
                db.close();
            }
        }
    }
    Q_EMIT memoriesChanged();
}

void JarvisSettings::deleteMemory(qint64 id)
{
    if (!QFileInfo::exists(memoryPath()))
        return;
    {
        QSqlDatabase db = QSqlDatabase::contains(u"jarvis-memory"_s) ? QSqlDatabase::database(u"jarvis-memory"_s)
                                                                    : QSqlDatabase::addDatabase(u"QSQLITE"_s, u"jarvis-memory"_s);
        db.setDatabaseName(memoryPath());
        if (db.open()) {
            QSqlQuery q(db);
            q.prepare(u"DELETE FROM memories WHERE id = ?"_s);
            q.addBindValue(id);
            q.exec();
            db.close();
        }
    }
    readMemories();   // the daemon re-reads the table on every request, so the next prompt no longer has it
}

void JarvisSettings::clearMemories()
{
    if (!QFileInfo::exists(memoryPath()))
        return;
    {
        QSqlDatabase db = QSqlDatabase::contains(u"jarvis-memory"_s) ? QSqlDatabase::database(u"jarvis-memory"_s)
                                                                    : QSqlDatabase::addDatabase(u"QSQLITE"_s, u"jarvis-memory"_s);
        db.setDatabaseName(memoryPath());
        if (db.open()) {
            QSqlQuery q(db);
            q.exec(u"DELETE FROM memories"_s);
            db.close();
        }
    }
    readMemories();
}

void JarvisSettings::setMemoryEnabled(bool on)
{
    if (on == m_memoryEnabled)
        return;
    m_memoryEnabled = on;
    QJsonObject o = readConfig();
    o[u"memory"_s] = on;
    writeConfig(o);
    Q_EMIT changed();
}

void JarvisSettings::setHistoryDays(int days)
{
    days = std::max(0, days);
    if (days == m_historyDays)
        return;
    m_historyDays = days;
    QJsonObject o = readConfig();
    o[u"historyDays"_s] = days;
    writeConfig(o);
    Q_EMIT changed();
}

void JarvisSettings::setSpeakAnswers(bool on)
{
    if (on == m_speakAnswers)
        return;
    m_speakAnswers = on;
    QJsonObject o = readConfig();
    QJsonObject v = o.value(u"voice"_s).toObject();
    v[u"speakAnswers"_s] = on;
    o[u"voice"_s] = v;
    writeConfig(o);
    Q_EMIT changed();
}

void JarvisSettings::setScreenAwareness(bool on)
{
    if (on == m_screenAwareness)
        return;
    m_screenAwareness = on;
    QJsonObject o = readConfig();
    if (on)
        o[u"screenAwareness"_s] = true;
    else
        o.remove(u"screenAwareness"_s);
    writeConfig(o);
    // Apps describe their windows (AT-SPI) only while this session-wide switch is on. The daemon turns it on at login;
    // here it follows at once, and goes off again unless a screen reader needs it.
    auto status = [this](const QString &method, const QVariantList &args) {
        auto msg = QDBusMessage::createMethodCall(u"org.a11y.Bus"_s, u"/org/a11y/bus"_s, u"org.freedesktop.DBus.Properties"_s, method);
        msg.setArguments(args);
        return new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 3000), this);
    };
    auto *w = status(u"Get"_s, {u"org.a11y.Status"_s, u"ScreenReaderEnabled"_s});
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, status, on] {
        QDBusPendingReply<QDBusVariant> r = *w;
        w->deleteLater();
        // an error is the usual answer without a screen reader: at-spi2-core then has no such property
        if (on != m_screenAwareness || (!on && !r.isError() && r.value().variant().toBool()))
            return;
        auto *set = status(u"Set"_s, {u"org.a11y.Status"_s, u"IsEnabled"_s, QVariant::fromValue(QDBusVariant(on))});
        connect(set, &QDBusPendingCallWatcher::finished, set, &QObject::deleteLater);
    });
    Q_EMIT changed();
}

void JarvisSettings::readMcp()
{
    m_mcp.clear();
    const QJsonObject servers = readConfig().value(u"mcpServers"_s).toObject();
    for (auto it = servers.begin(); it != servers.end(); ++it) {
        const QJsonObject c = it.value().toObject();
        QStringList cmd{c.value(u"command"_s).toString()};
        for (const auto &a : c.value(u"args"_s).toArray())
            cmd << a.toString();
        const QString url = c.value(u"url"_s).toString();
        QVariantMap m{{u"name"_s, it.key()}, {u"transport"_s, url.isEmpty() ? u"stdio"_s : u"http"_s},
                      {u"target"_s, url.isEmpty() ? cmd.join(u' ').trimmed() : url},
                      {u"readOnly"_s, c.value(u"readOnly"_s).toBool(false)},
                      {u"enabled"_s, c.value(u"enabled"_s).toBool(true)},
                      {u"state"_s, c.value(u"enabled"_s).toBool(true) ? u"unknown"_s : u"off"_s},
                      {u"error"_s, QString()}, {u"tools"_s, QStringList()}};
        for (const auto &v : std::as_const(m_mcpStatus)) {
            const auto st = v.toMap();
            if (st.value(u"name"_s).toString() == it.key() && m.value(u"enabled"_s).toBool()) {
                m[u"state"_s] = st.value(u"state"_s);
                m[u"error"_s] = st.value(u"error"_s);
                m[u"tools"_s] = st.value(u"tools"_s);
            }
        }
        m_mcp.append(m);
    }
    Q_EMIT mcpChanged();
}

void JarvisSettings::editMcp(const QString &name, const std::function<void(QJsonObject &)> &fn)
{
    QJsonObject o = readConfig();
    QJsonObject servers = o.value(u"mcpServers"_s).toObject();
    if (!servers.contains(name))
        return;
    QJsonObject c = servers.value(name).toObject();
    fn(c);
    servers[name] = c;
    o[u"mcpServers"_s] = servers;
    writeConfig(o);
    readMcp();
}

void JarvisSettings::setMcpReadOnly(const QString &name, bool readOnly)
{
    editMcp(name, [readOnly](QJsonObject &c) { c[u"readOnly"_s] = readOnly; });
}

void JarvisSettings::setMcpEnabled(const QString &name, bool enabled)
{
    editMcp(name, [enabled](QJsonObject &c) { c[u"enabled"_s] = enabled; });
}

void JarvisSettings::removeMcpServer(const QString &name)
{
    QJsonObject o = readConfig();
    QJsonObject servers = o.value(u"mcpServers"_s).toObject();
    servers.remove(name);
    o[u"mcpServers"_s] = servers;
    writeConfig(o);
    readMcp();
}

QString JarvisSettings::addMcpServer(const QString &rawName, const QString &commandOrUrl, bool readOnly)
{
    const QString name = rawName.trimmed();
    const QString target = commandOrUrl.trimmed();
    if (name.isEmpty() || target.isEmpty())
        return tr("Give the server a name and a command or URL.");
    QJsonObject o = readConfig();
    QJsonObject servers = o.value(u"mcpServers"_s).toObject();
    if (servers.contains(name))
        return tr("There's already a server called “%1”.").arg(name);
    QJsonObject c;
    if (target.startsWith(u"http://"_s) || target.startsWith(u"https://"_s)) {
        c[u"url"_s] = target;
    } else {
        const QStringList parts = splitShell(target);
        if (parts.isEmpty())
            return tr("That command is empty.");
        c[u"command"_s] = parts.first();
        c[u"args"_s] = QJsonArray::fromStringList(parts.mid(1));
    }
    c[u"readOnly"_s] = readOnly;   // the user's call; new servers default to asking before every tool call
    servers[name] = c;
    o[u"mcpServers"_s] = servers;
    writeConfig(o);
    readMcp();
    return {};
}

void JarvisSettings::queryDaemon()
{
    // Status only, never auto-start the daemon from Settings (no D-Bus activation): a stopped daemon shows as such
    auto ask = [this](const QString &method, std::function<void(const QString &)> done) {
        auto msg = QDBusMessage::createMethodCall(u"org.shelf.Agent1"_s, u"/org/shelf/Agent1"_s, u"org.shelf.Agent1"_s, method);
        msg.setAutoStartService(false);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 5000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, done] {
            QDBusPendingReply<QString> r = *w;
            w->deleteLater();
            const bool running = !r.isError();
            if (running != m_daemonRunning) {
                m_daemonRunning = running;
                Q_EMIT voiceChanged();
            }
            if (running)
                done(r.value());
        });
    };
    ask(u"GetVoiceStatus"_s, [this](const QString &json) {
        m_voice = QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap();
        Q_EMIT voiceChanged();
    });
    ask(u"GetMcpStatus"_s, [this](const QString &json) {
        m_mcpStatus = QJsonDocument::fromJson(json.toUtf8()).array().toVariantList();
        readMcp();
    });
}

void JarvisSettings::checkKey()
{
    const QString tool = secretTool();
    if (tool.isEmpty()) {
        m_keyMessage = tr("secret-tool (libsecret) isn't installed, so the key can't be stored.");
        Q_EMIT keyChanged();
        return;
    }
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        // stdout holds the key: read it only to learn it's non-empty, then drop it
        const bool found = status == QProcess::NormalExit && code == 0 && !p->readAllStandardOutput().trimmed().isEmpty();
        p->deleteLater();
        if (found != m_hasKey || m_keyMessage.isEmpty()) {
            m_hasKey = found;
            m_keyMessage = found ? tr("Your key is stored in the system keychain (KWallet). Jarvis never writes it to a file.")
                                 : tr("Jarvis uses Claude Opus 5.5 with your own Anthropic API key. Anthropic requires an "
                                      "adult account holder, so ask a parent to create the key and set a spend limit.");
            Q_EMIT keyChanged();
            Q_EMIT accountChanged();   // usingClaude follows the key in auto mode
        }
    });
    p->start(tool, QStringList{u"lookup"_s} + kKeyAttrs);
}

void JarvisSettings::saveApiKey(const QString &key)
{
    const QString k = key.trimmed();
    const QString tool = secretTool();
    if (k.isEmpty() || tool.isEmpty() || m_keyBusy)
        return;
    m_keyBusy = true;
    Q_EMIT keyChanged();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        const QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
        p->deleteLater();
        m_keyBusy = false;
        if (status != QProcess::NormalExit || code != 0) {
            m_keyMessage = tr("The keychain didn't accept the key%1.").arg(err.isEmpty() ? QString() : u": "_s + err);
            Q_EMIT keyChanged();
            return;
        }
        m_keyMessage.clear();
        checkKey();
    });
    p->start(tool, QStringList{u"store"_s, u"--label"_s, u"Jarvis (Anthropic API key)"_s} + kKeyAttrs);
    p->write(k.toUtf8());   // via stdin, never argv (argv is visible in /proc)
    p->closeWriteChannel();
}

void JarvisSettings::removeApiKey()
{
    const QString tool = secretTool();
    if (tool.isEmpty())
        return;
    auto *p = new QProcess(this);
    p->setStandardInputFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p] {
        p->deleteLater();
        m_keyMessage.clear();
        checkKey();
    });
    p->start(tool, QStringList{u"clear"_s} + kKeyAttrs);
}

void JarvisSettings::readUsage()
{
    m_month = QLocale().standaloneMonthName(QDate::currentDate().month());
    m_planRequests = 0;
    m_spent = 0;
    m_requests = 0;
    m_tokens = 0;
    if (QFileInfo::exists(ledgerPath())) {
        const QString conn = u"jarvis-ledger"_s;
        {
            QSqlDatabase db = QSqlDatabase::contains(conn) ? QSqlDatabase::database(conn)
                                                           : QSqlDatabase::addDatabase(u"QSQLITE"_s, conn);
            db.setDatabaseName(ledgerPath());
            db.setConnectOptions(u"QSQLITE_OPEN_READONLY"_s);
            if (db.open()) {
                QSqlQuery q(db);
                q.prepare(u"SELECT COUNT(*), COALESCE(SUM(cost_usd),0), COALESCE(SUM(input_tokens+output_tokens+cache_write_tokens+cache_read_tokens),0) "
                          "FROM usage WHERE month = ?"_s);
                q.addBindValue(QDate::currentDate().toString(u"yyyy-MM"_s));
                if (q.exec() && q.next()) {
                    m_requests = q.value(0).toInt();
                    m_spent = q.value(1).toDouble();
                    m_tokens = q.value(2).toLongLong();
                }
                // Claude account turns (billing 'plan', $0): the column exists once the daemon has run in that mode
                QSqlQuery pq(db);
                pq.prepare(u"SELECT COUNT(*) FROM usage WHERE month = ? AND billing = 'plan'"_s);
                pq.addBindValue(QDate::currentDate().toString(u"yyyy-MM"_s));
                m_planRequests = (pq.exec() && pq.next()) ? pq.value(0).toInt() : 0;
                db.close();
            }
        }
    }
    Q_EMIT usageChanged();
}

// ---------------------------------------------------------------- Claude account (official Claude Code CLI)
namespace {
// Must match agent/shelf_agent/claude_cli.py
const QString kInstallCommand = u"curl -fsSL https://claude.ai/install.sh | bash"_s;   // code.claude.com/docs/en/setup

const QVersionNumber kMinVersion(2, 1, 257);   // MIN_VERSION

bool isExecutable(const QString &p)
{
    const QFileInfo fi(p);
    return fi.isFile() && fi.isExecutable();
}

QProcessEnvironment claudeEnv()
{
    // the CLI prefers an API key in the environment over the subscription login; Jarvis' sign-in is the plan
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QStringList scrub{u"ANTHROPIC_API_KEY"_s, u"ANTHROPIC_AUTH_TOKEN"_s, u"SHELF_AGENT_FAKE_KEY"_s, u"CLAUDECODE"_s};
    for (const auto &k : scrub)
        env.remove(k);
    return env;
}
}

QString JarvisSettings::installCommand() { return kInstallCommand; }
QString JarvisSettings::aurPackage() { return u"claude-code"_s; }

QString JarvisSettings::claudeExecutable() const
{
    // an explicit path (agent.json claudePath or $SHELF_AGENT_CLAUDE) is the only place looked at, like the daemon
    QString configured = readConfig().value(u"claudePath"_s).toString().trimmed();
    if (configured.isEmpty())
        configured = qEnvironmentVariable("SHELF_AGENT_CLAUDE");
    if (!configured.isEmpty()) {
        if (configured.startsWith(u"~/"_s))
            configured = QDir::homePath() + configured.mid(1);
        return isExecutable(configured) ? configured : QString();
    }
    const QString w = QStandardPaths::findExecutable(u"claude"_s);
    if (!w.isEmpty())
        return w;
    const QStringList fallbacks{QDir::homePath() + u"/.local/bin/claude"_s, QDir::homePath() + u"/.claude/local/claude"_s,
                                u"/usr/bin/claude"_s, u"/usr/local/bin/claude"_s};
    for (const QString &p : fallbacks)
        if (isExecutable(p))
            return p;
    return {};
}

void JarvisSettings::setAuthMode(const QString &mode)
{
    const QString m = (mode == u"claude" || mode == u"apiKey" || mode == u"local") ? mode : u"auto"_s;
    if (m == m_authMode)
        return;
    const bool wasLocal = usingLocal();
    m_authMode = m;
    QJsonObject o = readConfig();
    if (m == u"auto")
        o.remove(u"authMode"_s);
    else
        o[u"authMode"_s] = m;
    writeConfig(o);
    Q_EMIT accountChanged();
    if (usingLocal()) {
        checkLocal();
    } else if (wasLocal) {
        checkClaude();
        checkKey();
    }
}

QVariantList JarvisSettings::modelOptions() const
{
    // Claude account: the CLI's aliases (always the latest of each family); Default = whatever the plan picks, the
    // CLI then runs without --model. API key: full model ids, priced in the daemon's pricing.py.
    const bool plan = usingClaude();
    QVariantList out;
    const auto add = [&out](const QString &value, const QString &text) {
        out << QVariantMap{{u"value"_s, value}, {u"text"_s, text}};
    };
    if (usingLocal()) {
        for (const auto &v : m_localModels) {
            const auto m = v.toMap();
            const QString size = QLocale().formattedDataSize(m.value(u"bytes"_s).toLongLong(), 1, QLocale::DataSizeSIFormat);
            add(m.value(u"name"_s).toString(), tr("%1 (%2)").arg(m.value(u"name"_s).toString(), size));
        }
    } else if (plan) {
        add({}, tr("Default (your plan's choice)"));
        add(u"opus"_s, tr("Opus"));
        add(u"sonnet"_s, tr("Sonnet"));
        add(u"haiku"_s, tr("Haiku"));
        add(u"fable"_s, tr("Fable"));
    } else {
        add({}, tr("Claude Opus 5.5 (default)"));
        add(u"claude-fable-5-2"_s, tr("Claude Fable 5.2"));
        add(u"claude-sonnet-5-5"_s, tr("Claude Sonnet 5.5"));
        add(u"claude-haiku-5-5"_s, tr("Claude Haiku 5.5"));
    }
    const QString current = model();
    const bool listed = std::any_of(out.cbegin(), out.cend(), [&](const QVariant &v) {
        return v.toMap().value(u"value"_s).toString() == current;
    });
    if (!listed && !(usingLocal() && current.isEmpty()))   // a hand-edited agent.json value stays selectable
        add(current, current);
    return out;
}

void JarvisSettings::setModel(const QString &value)
{
    const QString m = value.trimmed() == u"default" ? QString() : value.trimmed();
    const bool plan = usingClaude();
    QString &slot = usingLocal() ? m_localModel : plan ? m_claudeModel : m_apiModel;
    if (m == slot)
        return;
    slot = m;
    const QString key = usingLocal() ? u"localModel"_s : plan ? u"claudeModel"_s : u"model"_s;
    QJsonObject o = readConfig();
    if (m.isEmpty())
        o.remove(key);
    else
        o[key] = m;
    writeConfig(o);
    Q_EMIT accountChanged();
    if (usingLocal())
        checkLocal();       // what this one can do
}

bool JarvisSettings::outdated(const QString &version)
{
    const QVersionNumber v = QVersionNumber::fromString(version);
    return !v.isNull() && v < kMinVersion;
}

void JarvisSettings::setClaude(const QString &state, const QString &message, const QString &email, const QString &plan)
{
    m_claudeBusy = false;
    if (state != m_claudeState && m_claudeState != u"checking")
        m_stepNote.clear();
    m_claudeState = state;
    m_claudeMessage = message.isEmpty() ? m_stepNote : message;
    m_claudeEmail = email;
    m_claudePlan = plan;
    if (state == u"notInstalled")
        m_claudeVersion.clear();
    // Terminal may still be open ("Press Return to close"), but the step itself is done
    const bool done = (m_step == u"signIn" && state == u"signedIn")
                      || ((m_step == u"install" || m_step == u"update") && (state == u"signedOut" || state == u"signedIn"));
    if (done)
        endStep();
    Q_EMIT accountChanged();
}

void JarvisSettings::readClaude(const QString &exe, const QStringList &args,
                                std::function<void(bool, int, const QByteArray &, const QString &)> done)
{
    auto *p = new QProcess(this);
    p->setProcessEnvironment(claudeEnv());
    p->setStandardInputFile(QProcess::nullDevice());
    auto *guard = new QTimer(p);
    guard->setSingleShot(true);
    connect(guard, &QTimer::timeout, p, &QProcess::kill);
    guard->start(10000);
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)   // the others end in finished()
            return;
        p->deleteLater();
        done(true, 127, {}, p->errorString());
    });
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        done(status == QProcess::NormalExit, code, p->readAllStandardOutput(), QString::fromUtf8(p->readAllStandardError()).trimmed());
    });
    p->start(exe, args);
}

void JarvisSettings::checkClaude()
{
    if (m_claudeBusy)
        return;
    const QString exe = claudeExecutable();
    if (exe.isEmpty()) {
        setClaude(u"notInstalled"_s);
        return;
    }
    m_claudeBusy = true;
    readClaude(exe, {u"--version"_s}, [this, exe](bool finished, int code, const QByteArray &out, const QString &) {
        if (!finished || code != 0) {
            setClaude(u"error"_s, finished ? tr("Claude Code is installed, but it won't start. Install it again.")
                                           : tr("Claude Code isn't answering. Check again, or install it again."));
            return;
        }
        m_claudeVersion = QString::fromUtf8(out).trimmed().section(u' ', 0, 0);   // "2.1.351 (Claude Code)"
        if (outdated(m_claudeVersion)) {
            setClaude(u"outdated"_s);
            return;
        }
        // `claude auth status`: JSON {loggedIn, authMethod, email, subscriptionType, ...}; exit 0 signed in, 1 not.
        // Display fields only; the command never prints tokens.
        readClaude(exe, {u"auth"_s, u"status"_s}, [this](bool finished, int code, const QByteArray &out, const QString &err) {
            if (!finished || (code != 0 && code != 1)) {
                setClaude(u"error"_s, err.isEmpty() ? tr("Claude Code isn't answering. Check again, or install it again.")
                                                    : err.section(u'\n', -1).left(200));
                return;
            }
            const QJsonObject o = QJsonDocument::fromJson(out).object();
            const bool signedIn = code == 0 && o.value(u"loggedIn"_s).toBool(true) && o.value(u"authMethod"_s).toString() != u"none";
            QString plan = signedIn ? o.value(u"subscriptionType"_s).toString() : QString();
            if (!plan.isEmpty())
                plan[0] = plan[0].toUpper();
            setClaude(signedIn ? u"signedIn"_s : u"signedOut"_s, {}, signedIn ? o.value(u"email"_s).toString() : QString(), plan);
        });
    });
}

// Install, update and sign-in happen in Terminal, where he sees what runs and answers any question himself. The script
// leaves its exit code in a file, also when the window is closed; pollStep() looks for that.
void JarvisSettings::runStep(const QString &step, const QString &script, const QStringList &args)
{
    if (!m_step.isEmpty())
        return;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    m_stepResult = dir + u"/shelf-jarvis-step-%1-%2"_s.arg(QCoreApplication::applicationPid()).arg(QDateTime::currentMSecsSinceEpoch());
    const QString wrapped = u"result=$1; shift; code=closed; trap '[ \"$code\" = closed ] && echo closed > \"$result\"' EXIT; trap 'exit 1' HUP TERM; trap : INT; "
                            "set -o pipefail; "_s + script + u"; code=$?; echo \"$code\" > \"$result\"; echo; "
                            "read -r -p \"Press Return to close this window. \" _"_s;
    QProcess term;
    term.setProcessEnvironment(claudeEnv());
    term.setProgram(u"shelf-terminal"_s);
    term.setArguments(QStringList{u"-e"_s, u"bash"_s, u"-c"_s, wrapped, u"jarvis-setup"_s, m_stepResult} + args);
    m_stepNote.clear();
    if (!term.startDetached()) {
        m_stepNote = m_claudeMessage = tr("Terminal didn't open. Copy the command below into any terminal app.");
        if (step.startsWith(u"ollama")) {
            m_localNote = tr("Terminal didn't open. Run this in any terminal app: %1").arg(args.value(0));
            m_stepNote.clear();
            m_claudeMessage.clear();
            Q_EMIT localChanged();
        }
        Q_EMIT accountChanged();
        return;
    }
    m_step = step;
    m_stepPolls = 0;
    m_claudeMessage.clear();
    m_stepTimer->start();
    Q_EMIT accountChanged();
}

void JarvisSettings::endStep(const QString &message)
{
    m_stepTimer->stop();
    QFile::remove(m_stepResult);
    m_step.clear();
    m_stepNote = message;
    m_claudeMessage = message;
}

void JarvisSettings::pollStep()
{
    if (m_claudeBusy)
        return;   // its answer may be from before the step ended
    QFile f(m_stepResult);
    if (f.open(QIODevice::ReadOnly)) {
        const QString code = QString::fromUtf8(f.readAll()).trimmed();
        if (code.isEmpty())
            return;   // being written
        const QString step = m_step;
        if (step.startsWith(u"ollama")) {
            endStep();
            const bool done = code == u"0";
            m_localNote = done ? QString()
                : step == u"ollamaInstall" ? tr("The installation didn't finish. Try again; Terminal shows what went wrong.")
                : step == u"ollamaStart"   ? tr("Ollama didn't start. Try again; Terminal shows what went wrong.")
                                           : tr("The model wasn't downloaded. Check its name and your internet connection, then try again.");
            m_localTries = done && step != u"ollamaPull" ? 8 : 0;
            Q_EMIT accountChanged();
            Q_EMIT localChanged();
            checkLocal();
            return;
        }
        endStep(step == u"signIn" ? tr("You're not signed in yet: the sign-in was closed or cancelled. Choose Sign In… to try again.")
                : code == u"0" && step == u"update" ? tr("Claude Code is still too old. If you installed it from the AUR, update it there.")
                : code == u"0"      ? tr("The installer finished, but Claude Code isn't there. Try again.")
                : step == u"update" ? tr("The update didn't finish. Check your internet connection, then try again.")
                                    : tr("The installation didn't finish. Check your internet connection, then try again."));
        checkClaude();   // whatever the exit code: what the CLI says now counts, and drops the message if it worked
        return;
    }
    if (++m_stepPolls > 900) {   // 15 minutes: the Terminal is forgotten, let him start over
        endStep();
        Q_EMIT accountChanged();
        return;
    }
    if (m_step == u"signIn" && m_stepPolls % 3 == 0)
        checkClaude();   // the browser may be done before Terminal is
}

void JarvisSettings::installClaude()
{
    runStep(u"install"_s, u"echo \"$1\"; echo; eval \"$1\""_s, {installCommand()});
}

void JarvisSettings::updateClaude()
{
    const QString exe = claudeExecutable();
    if (!exe.isEmpty())
        runStep(u"update"_s, u"\"$1\" update"_s, {exe});
}

void JarvisSettings::signIn()
{
    const QString exe = claudeExecutable();
    if (exe.isEmpty()) {
        checkClaude();
        return;
    }
    // The user signs in in the browser himself; Terminal only runs the CLI's own login command.
    runStep(u"signIn"_s, u"\"$1\" auth login"_s, {exe});
    if (!m_step.isEmpty() && !usingClaude())
        setAuthMode(u"claude"_s);
}

void JarvisSettings::openJarvis()
{
    auto msg = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"ShowJarvis"_s);
    msg.setArguments({QString()});
    QDBusConnection::sessionBus().send(msg);
}

void JarvisSettings::signOut()
{
    const QString exe = claudeExecutable();
    if (exe.isEmpty())
        return;
    auto *p = new QProcess(this);
    p->setProcessEnvironment(claudeEnv());
    p->setStandardInputFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p] {
        p->deleteLater();
        checkClaude();
    });
    p->start(exe, {u"auth"_s, u"logout"_s});
}

// ---------------------------------------------------------------- a model on this computer (Ollama)
QString JarvisSettings::ollamaInstallCommand()
{
    // -Syu: Arch doesn't support installing a package without the waiting updates. The service then runs as a user of its own.
    return u"sudo pacman -Syu --needed ollama && sudo systemctl enable --now ollama"_s;
}

void JarvisSettings::askDaemon(const QString &method, const QVariantList &args, int timeout, std::function<void(const QString &)> done)
{
    auto msg = QDBusMessage::createMethodCall(u"org.shelf.Agent1"_s, u"/org/shelf/Agent1"_s, u"org.shelf.Agent1"_s, method);
    msg.setArguments(args);
    msg.setAutoStartService(false);
    if (!QDBusConnection::sessionBus().isConnected()) {     // such a call never ends
        QTimer::singleShot(0, this, [done] { done({}); });
        return;
    }
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, timeout), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        QDBusPendingReply<QString> r = *w;
        w->deleteLater();
        done(r.isError() ? QString() : r.value());
    });
}

void JarvisSettings::setLocal(const QString &state, const QString &message)
{
    m_localState = state;
    m_localMessage = message;
    Q_EMIT localChanged();
    Q_EMIT accountChanged();    // the list of models
}

void JarvisSettings::checkLocal()
{
    askDaemon(u"GetLocalStatus"_s, {}, 30000, [this](const QString &json) { takeLocalStatus(json); });
}

void JarvisSettings::takeLocalStatus(const QString &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    if (o.isEmpty()) {
        m_localModels.clear();
        m_localChosen.clear();
        setLocal(u"noAgent"_s);
        return;
    }
    const QString state = o.value(u"state"_s).toString();
    if (m_localTries > 0 && (state == u"notRunning" || state == u"notInstalled")) {
        --m_localTries;
        QTimer::singleShot(1000, this, &JarvisSettings::checkLocal);
        return;
    }
    m_localTries = 0;
    if (state != m_localState && m_localState != u"checking")
        m_localNote.clear();
    m_localModels = o.value(u"models"_s).toArray().toVariantList();
    m_localChosen = o.value(u"chosen"_s).toObject().toVariantMap();
    setLocal(state, o.value(u"message"_s).toString());
    if (usingLocal() && m_localModel.isEmpty() && !m_localModels.isEmpty()) {   // the first one that can do more than talk
        const auto able = std::find_if(m_localModels.cbegin(), m_localModels.cend(), [](const QVariant &v) { return v.toMap().value(u"tools"_s).toBool(); });
        setModel((able == m_localModels.cend() ? m_localModels.constFirst() : *able).toMap().value(u"name"_s).toString());
    }
}

void JarvisSettings::installOllama()
{
    m_localNote.clear();
    runStep(u"ollamaInstall"_s, u"echo \"$1\"; echo; eval \"$1\""_s, {ollamaInstallCommand()});
}

void JarvisSettings::startOllama()
{
    m_localNote.clear();
    runStep(u"ollamaStart"_s, u"echo \"$1\"; echo; eval \"$1\""_s, {u"sudo systemctl enable --now ollama"_s});
}

QString JarvisSettings::getModel(const QString &raw)
{
    static const QRegularExpression ok(u"^[A-Za-z0-9][A-Za-z0-9._/-]*(:[A-Za-z0-9._-]+)?$"_s);
    const QString name = raw.trimmed();
    if (!ok.match(name).hasMatch())
        return tr("Type the name as Ollama's website shows it, for example %1.").arg(firstLocalModel());
    const QString tag = name.section(u':', 1).toLower();
    if (tag == u"cloud" || tag.endsWith(u"-cloud"))
        return tr("This one runs on Ollama's servers, not on this computer.");
    m_localNote.clear();
    runStep(u"ollamaPull"_s, u"echo \"$1\"; echo; eval \"$1\""_s, {u"ollama pull "_s + name});
    return {};
}

void JarvisSettings::giveRoom()
{
    if (m_localBusy || m_localModel.isEmpty())
        return;
    m_localBusy = true;
    Q_EMIT localChanged();
    askDaemon(u"GiveLocalRoom"_s, {m_localModel}, 70000, [this](const QString &json) {
        const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
        const QString made = o.value(u"model"_s).toString();
        m_localBusy = false;
        m_localNote = made.isEmpty() ? o.value(u"error"_s).toString(tr("Jarvis isn't running, so nothing was changed.")) : QString();
        Q_EMIT localChanged();
        if (!made.isEmpty() && usingLocal())
            setModel(made);
    });
}
