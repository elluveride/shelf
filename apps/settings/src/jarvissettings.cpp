#include "jarvissettings.h"

#include <QDate>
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
