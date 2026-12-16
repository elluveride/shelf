#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class QJsonObject;

// System Settings > Jarvis (IDEA.md 7.5). Settings live in ~/.config/shelf/agent.json (read by shelf-agent on every
// request); the API key goes ONLY to the Secret Service through libsecret's secret-tool, with the attributes the
// daemon looks up (agent/shelf_agent/keyring.py). The key never comes back into this process except as "a key
// exists". Usage is read straight from the daemon's ledger (SQLite, read-only), so it shows even when Jarvis is off.
class JarvisSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(double monthlyCapUsd READ monthlyCapUsd WRITE setMonthlyCapUsd NOTIFY changed)
    Q_PROPERTY(QString personality READ personality WRITE setPersonality NOTIFY changed)
    Q_PROPERTY(QString defaultPersonality READ defaultPersonality CONSTANT)
    Q_PROPERTY(bool hasKey READ hasKey NOTIFY keyChanged)
    Q_PROPERTY(bool keyBusy READ keyBusy NOTIFY keyChanged)
    Q_PROPERTY(QString keyMessage READ keyMessage NOTIFY keyChanged)
    Q_PROPERTY(bool secretServiceAvailable READ secretServiceAvailable CONSTANT)
    Q_PROPERTY(double spentUsd READ spentUsd NOTIFY usageChanged)
    Q_PROPERTY(int requests READ requests NOTIFY usageChanged)
    Q_PROPERTY(qint64 tokens READ tokens NOTIFY usageChanged)
    Q_PROPERTY(QString month READ month NOTIFY usageChanged)
    // Memory (IDEA.md 7.5): facts the user asked Jarvis to remember, straight from the daemon's SQLite file
    Q_PROPERTY(bool memoryEnabled READ memoryEnabled WRITE setMemoryEnabled NOTIFY changed)
    Q_PROPERTY(QVariantList memories READ memories NOTIFY memoriesChanged)   // [{id, text, created}] newest first
    Q_PROPERTY(int historyDays READ historyDays WRITE setHistoryDays NOTIFY changed)   // 0 = keep everything
    // MCP servers (agent.json mcpServers) with the daemon's live status: [{name, transport, target, readOnly,
    // enabled, state, error, tools}]
    Q_PROPERTY(QVariantList mcpServers READ mcpServers NOTIFY mcpChanged)
    Q_PROPERTY(QVariantMap voiceStatus READ voiceStatus NOTIFY voiceChanged)   // {available, stt, tts, hint, ttsHint, ...}
    Q_PROPERTY(bool speakAnswers READ speakAnswers WRITE setSpeakAnswers NOTIFY changed)
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY voiceChanged)

public:
    explicit JarvisSettings(QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    double monthlyCapUsd() const { return m_cap; }
    void setMonthlyCapUsd(double cap);
    QString personality() const { return m_personality; }
    void setPersonality(const QString &text);
    QString defaultPersonality() const;
    bool hasKey() const { return m_hasKey; }
    bool keyBusy() const { return m_keyBusy; }
    QString keyMessage() const { return m_keyMessage; }
    bool secretServiceAvailable() const;
    double spentUsd() const { return m_spent; }
    int requests() const { return m_requests; }
    qint64 tokens() const { return m_tokens; }
    QString month() const { return m_month; }

    Q_INVOKABLE void saveApiKey(const QString &key);   // trims; empty is ignored
    Q_INVOKABLE void removeApiKey();
    Q_INVOKABLE void refresh();                        // key presence + usage + memories + MCP/voice status

    bool memoryEnabled() const { return m_memoryEnabled; }
    void setMemoryEnabled(bool on);
    QVariantList memories() const { return m_memories; }
    Q_INVOKABLE void deleteMemory(qint64 id);
    Q_INVOKABLE void clearMemories();
    int historyDays() const { return m_historyDays; }
    void setHistoryDays(int days);
    QVariantList mcpServers() const { return m_mcp; }
    Q_INVOKABLE void setMcpReadOnly(const QString &name, bool readOnly);
    Q_INVOKABLE void setMcpEnabled(const QString &name, bool enabled);
    Q_INVOKABLE void removeMcpServer(const QString &name);
    // commandOrUrl: "http(s)://…" = streamable HTTP, anything else = a stdio command line
    Q_INVOKABLE QString addMcpServer(const QString &name, const QString &commandOrUrl, bool readOnly);
    QVariantMap voiceStatus() const { return m_voice; }
    bool speakAnswers() const { return m_speakAnswers; }
    void setSpeakAnswers(bool on);
    bool daemonRunning() const { return m_daemonRunning; }

    static QString memoryPath();

    static QString configPath();
    static QString ledgerPath();

Q_SIGNALS:
    void changed();
    void keyChanged();
    void usageChanged();
    void memoriesChanged();
    void mcpChanged();
    void voiceChanged();

private:
    void load();
    void save();
    void checkKey();
    void readUsage();
    void readMemories();
    void readMcp();
    void queryDaemon();
    QJsonObject readConfig() const;
    void writeConfig(const QJsonObject &o);
    void editMcp(const QString &name, const std::function<void(QJsonObject &)> &fn);

    bool m_enabled = true;
    double m_cap = 20.0;
    QString m_personality;
    bool m_hasKey = false;
    bool m_keyBusy = false;
    QString m_keyMessage;
    double m_spent = 0;
    int m_requests = 0;
    qint64 m_tokens = 0;
    QString m_month;
    bool m_memoryEnabled = true;
    QVariantList m_memories;
    int m_historyDays = 0;
    QVariantList m_mcp;
    QVariantList m_mcpStatus;
    QVariantMap m_voice;
    bool m_speakAnswers = true;
    bool m_daemonRunning = false;
};
