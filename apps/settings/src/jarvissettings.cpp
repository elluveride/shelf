#include "jarvissettings.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDate>
#include <QJsonArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>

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
    const QJsonValue speak = o.value(u"voice"_s).toObject().value(u"speakAnswers"_s);
    m_speakAnswers = !(speak.isBool() && !speak.toBool());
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
    checkKey();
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
                db.close();
            }
        }
    }
    Q_EMIT usageChanged();
}
