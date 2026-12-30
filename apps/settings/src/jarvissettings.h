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
//
// Claude account (agent.json authMode: auto | claude | apiKey): Jarvis can run on the owner's Claude subscription
// through the official Claude Code CLI (agent/shelf_agent/claude_cli.py). This pane only asks `claude auth status`
// whether it's signed in and opens Terminal on `claude auth login` for the browser sign-in; it never reads, copies or
// stores Claude credentials (the CLI owns them).
//
// On this computer (authMode local): a model in Ollama. Everything about it comes from the daemon (GetLocalStatus,
// agent/shelf_agent/ollama.py), the only one that talks to Ollama. In this mode neither the Claude CLI nor the keyring is asked.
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
    // Screen awareness (agent/shelf_agent/screen.py), off unless turned on here
    Q_PROPERTY(bool screenAwareness READ screenAwareness WRITE setScreenAwareness NOTIFY changed)
    Q_PROPERTY(bool speakAnswers READ speakAnswers WRITE setSpeakAnswers NOTIFY changed)
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY voiceChanged)
    // Claude account
    Q_PROPERTY(QString authMode READ authMode WRITE setAuthMode NOTIFY accountChanged)    // auto | claude | apiKey | local
    Q_PROPERTY(QString runMode READ runMode WRITE setAuthMode NOTIFY accountChanged)      // claude | apiKey | local: what "auto" means right now
    Q_PROPERTY(bool usingLocal READ usingLocal NOTIFY accountChanged)
    // checking | noAgent | notInstalled | notRunning | noModels | ready | error; localNote: how the last step ended
    Q_PROPERTY(QString localState READ localState NOTIFY localChanged)
    Q_PROPERTY(QString localMessage READ localMessage NOTIFY localChanged)
    Q_PROPERTY(QString localNote READ localNote NOTIFY localChanged)
    Q_PROPERTY(QVariantMap localChosen READ localChosen NOTIFY localChanged)   // {name, tools, pictures, window, known, limit, leftOut, canHaveRoom}, empty = not there
    Q_PROPERTY(bool localBusy READ localBusy NOTIFY localChanged)
    Q_PROPERTY(QString ollamaInstallCommand READ ollamaInstallCommand CONSTANT)
    Q_PROPERTY(QString firstLocalModel READ firstLocalModel CONSTANT)
    Q_PROPERTY(bool usingClaude READ usingClaude NOTIFY accountChanged)    // what Jarvis uses right now
    Q_PROPERTY(QString claudeState READ claudeState NOTIFY accountChanged) // checking | notInstalled | outdated | signedOut | signedIn | error
    Q_PROPERTY(QString claudeEmail READ claudeEmail NOTIFY accountChanged)
    Q_PROPERTY(QString claudePlan READ claudePlan NOTIFY accountChanged)   // "Max", "Pro", ... (may be empty)
    Q_PROPERTY(QString claudeMessage READ claudeMessage NOTIFY accountChanged)
    Q_PROPERTY(QString claudeVersion READ claudeVersion NOTIFY accountChanged)   // "2.1.351"
    // What Terminal is open on right now: "install" | "update" | "signIn" | "ollamaInstall" | "ollamaStart" | "ollamaPull" | "" (accountStep). When it ends without the
    // step being done, claudeMessage says so and what to do next.
    Q_PROPERTY(QString accountStep READ accountStep NOTIFY accountChanged)
    Q_PROPERTY(QString installCommand READ installCommand CONSTANT)
    Q_PROPERTY(QString aurPackage READ aurPackage CONSTANT)
    Q_PROPERTY(int planRequests READ planRequests NOTIFY usageChanged)    // this month's requests on the Claude plan
    // Model: for the mode in use, agent.json claudeModel (Claude account; "" = the plan's default) or model (API key;
    // "" = Opus 5.5). modelOptions: [{value, text}] for that mode.
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY accountChanged)
    Q_PROPERTY(QVariantList modelOptions READ modelOptions NOTIFY accountChanged)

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
    bool screenAwareness() const { return m_screenAwareness; }
    void setScreenAwareness(bool on);
    bool speakAnswers() const { return m_speakAnswers; }
    void setSpeakAnswers(bool on);
    bool daemonRunning() const { return m_daemonRunning; }

    QString authMode() const { return m_authMode; }
    QString model() const { return usingLocal() ? m_localModel : usingClaude() ? m_claudeModel : m_apiModel; }
    void setModel(const QString &model);
    QVariantList modelOptions() const;
    void setAuthMode(const QString &mode);
    bool usingLocal() const { return m_authMode == u"local"; }
    bool usingClaude() const { return m_authMode == u"claude" || (m_authMode == u"auto" && !m_hasKey); }
    QString runMode() const { return usingLocal() ? QStringLiteral("local") : usingClaude() ? QStringLiteral("claude") : QStringLiteral("apiKey"); }
    QString localState() const { return m_localState; }
    QString localMessage() const { return m_localMessage; }
    QString localNote() const { return m_localNote; }
    QVariantMap localChosen() const { return m_localChosen; }
    bool localBusy() const { return m_localBusy; }
    static QString ollamaInstallCommand();
    static QString firstLocalModel() { return QStringLiteral("qwen3:8b"); }   // tools, and thinking can be switched off (qwen3:4b's can't)
    Q_INVOKABLE void checkLocal();                          // asks the daemon
    Q_INVOKABLE void takeLocalStatus(const QString &json);  // its answer
    Q_INVOKABLE void installOllama();                       // Terminal: ollamaInstallCommand(); he types his password there
    Q_INVOKABLE void startOllama();                         // Terminal: systemctl enable --now ollama
    Q_INVOKABLE QString getModel(const QString &name);      // Terminal: `ollama pull`; returns what is wrong with the name
    Q_INVOKABLE void giveRoom();                            // the chosen model with a larger context window (GiveLocalRoom)
    QString claudeState() const { return m_claudeState; }
    QString claudeEmail() const { return m_claudeEmail; }
    QString claudePlan() const { return m_claudePlan; }
    QString claudeMessage() const { return m_claudeMessage; }
    QString claudeVersion() const { return m_claudeVersion; }
    QString accountStep() const { return m_step; }
    static bool outdated(const QString &version);
    static QString installCommand();
    static QString aurPackage();
    int planRequests() const { return m_planRequests; }
    Q_INVOKABLE void checkClaude();          // `claude auth status`
    Q_INVOKABLE void installClaude();        // Terminal: installCommand(), Anthropic's own installer
    Q_INVOKABLE void updateClaude();         // Terminal: `claude update`
    Q_INVOKABLE void openJarvis();           // the answer card (org.shelf.Shell.ShowJarvis)
    Q_INVOKABLE void signIn();               // Terminal: `claude auth login` (browser OAuth, done by the user)
    Q_INVOKABLE void signOut();              // `claude auth logout`
    QString claudeExecutable() const;        // agent.json claudePath, $SHELF_AGENT_CLAUDE, PATH, ~/.local/bin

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
    void accountChanged();
    void localChanged();

private:
    void setLocal(const QString &state, const QString &message = {});
    void askDaemon(const QString &method, const QVariantList &args, int timeout, std::function<void(const QString &json)> done);
    void load();
    void save();
    void checkKey();
    void readUsage();
    void readMemories();
    void readMcp();
    void queryDaemon();
    void runStep(const QString &step, const QString &script, const QStringList &args);
    void pollStep();
    void endStep(const QString &message = {});
    void readClaude(const QString &exe, const QStringList &args, std::function<void(bool finished, int code, const QByteArray &out, const QString &err)> done);
    void setClaude(const QString &state, const QString &message = {}, const QString &email = {}, const QString &plan = {});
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
    QString m_authMode = QStringLiteral("auto");
    QString m_claudeModel, m_apiModel;   // agent.json claudeModel / model
    QString m_claudeState = QStringLiteral("checking");
    QString m_claudeEmail;
    QString m_claudePlan;
    QString m_claudeMessage;
    QString m_claudeVersion;
    QString m_step, m_stepNote;     // m_stepNote: how the last step ended, kept until the state changes
    QString m_stepResult;           // file in which Terminal's script leaves the exit code
    bool m_screenAwareness = false;
    bool m_claudeBusy = false;
    int m_stepPolls = 0;
    QString m_localModel;           // agent.json localModel
    QString m_localState = QStringLiteral("checking");
    QString m_localMessage, m_localNote;
    QVariantList m_localModels;     // [{name, bytes, parameters, tools, pictures}]
    QVariantMap m_localChosen;
    bool m_localBusy = false;
    int m_localTries = 0;           // just installed or started: Ollama needs a moment before it answers
    int m_planRequests = 0;
    class QTimer *m_stepTimer = nullptr;
};
