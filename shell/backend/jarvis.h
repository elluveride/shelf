#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QVariantMap>

class QDBusPendingCallWatcher;
class QDBusServiceWatcher;

// The shell's side of Jarvis (IDEA.md 7.3): a client of the shelf-agent daemon (org.shelf.Agent1, see
// agent/shelf_agent/service.py). Spotlight's Ask row / Tab and the menu bar button open the answer card; this
// class holds the current exchange, streams Delta signals into `answer`, and surfaces ToolRequest as `request`
// for the confirmation sheet. It never approves anything itself: only confirm(true) from the sheet's Allow does.
class Jarvis : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool cardOpen READ cardOpen WRITE setCardOpen NOTIFY cardOpenChanged)
    // idle | thinking (asked, nothing streamed yet) | streaming | confirm (sheet up) | done | error
    Q_PROPERTY(QString phase READ phase NOTIFY changed)
    Q_PROPERTY(QString question READ question NOTIFY changed)
    Q_PROPERTY(QString answer READ answer NOTIFY changed)
    Q_PROPERTY(QString errorText READ errorText NOTIFY changed)
    Q_PROPERTY(bool offline READ offline NOTIFY changed)            // the error is "daemon not running"
    Q_PROPERTY(QVariantList notices READ notices NOTIFY noticesChanged)   // [{kind, text, undoId}]
    // {requestId, tool, command, title, cwd, preview, path, afterExternalContent}; empty = no sheet
    Q_PROPERTY(QVariantMap request READ request NOTIFY requestChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY daemonRunningChanged)

public:
    explicit Jarvis(QObject *parent = nullptr);

    bool cardOpen() const { return m_cardOpen; }
    void setCardOpen(bool open);
    QString phase() const { return m_phase; }
    QString question() const { return m_question; }
    QString answer() const { return m_answer; }
    QString errorText() const { return m_error; }
    bool offline() const { return m_offline; }
    QVariantList notices() const { return m_notices; }
    QVariantMap request() const { return m_request; }
    bool busy() const { return m_phase == u"thinking" || m_phase == u"streaming" || m_phase == u"confirm"; }
    bool daemonRunning() const { return m_daemonRunning; }

    // Menu bar button / Spotlight hand-off: show the card; a finished exchange starts fresh.
    Q_INVOKABLE void openCard();
    Q_INVOKABLE void ask(const QString &text);
    Q_INVOKABLE void confirm(bool approved);   // the sheet's Allow / Don't Allow
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void undo(const QString &undoId);
    Q_INVOKABLE void reset();                  // new conversation

Q_SIGNALS:
    void cardOpenChanged();
    void changed();
    void noticesChanged();
    void requestChanged();
    void daemonRunningChanged();

private Q_SLOTS:
    void onDelta(const QString &cid, const QString &text);
    void onToolRequest(const QString &cid, const QString &rid, const QString &tool, const QString &command, const QString &detail);
    void onNotice(const QString &cid, const QString &kind, const QString &text, const QString &undoId);
    void onDone(const QString &cid, const QString &info);
    void onError(const QString &cid, const QString &message);

private:
    bool mine(const QString &cid);
    void setPhase(const QString &p);
    void fail(const QString &message, bool offline);
    void call(const QString &method, const QVariantList &args, std::function<void(QDBusPendingCallWatcher *)> done = {});

    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_cardOpen = false;
    bool m_daemonRunning = false;
    bool m_awaitingConversation = false;
    QString m_conversation;
    QString m_phase = QStringLiteral("idle");
    QString m_question, m_answer, m_error;
    bool m_offline = false;
    QVariantList m_notices;
    QVariantMap m_request;
};
