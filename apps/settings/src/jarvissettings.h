#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QString>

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
    Q_INVOKABLE void refresh();                        // key presence + usage

    static QString configPath();
    static QString ledgerPath();

Q_SIGNALS:
    void changed();
    void keyChanged();
    void usageChanged();

private:
    void load();
    void save();
    void checkKey();
    void readUsage();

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
};
