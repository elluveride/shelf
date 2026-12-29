#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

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
    Q_PROPERTY(bool needsSetup READ needsSetup NOTIFY changed)      // the error points at Settings > Jarvis (sign in, key)
    Q_PROPERTY(QVariantList notices READ notices NOTIFY noticesChanged)   // [{kind, text, undoId}]
    Q_PROPERTY(QVariantList cards READ cards NOTIFY cardsChanged)   // [{id, kind, data}] of this question (tools.py, "card")
    // Screen awareness (System Settings > Jarvis > Screen, off by default): the app whose front window goes along with
    // the next question ("" = none does). What really went is a notice of kind "screen", from the daemon (screen.py).
    Q_PROPERTY(QString sharingApp READ sharingApp NOTIFY sharingAppChanged)
    Q_PROPERTY(QString frontAppName MEMBER m_frontAppName NOTIFY frontAppNameChanged)   // Main.qml: the menu bar's name for it
    // {requestId, tool, command, title, cwd, preview, path, afterExternalContent}; empty = no sheet
    Q_PROPERTY(QVariantMap request READ request NOTIFY requestChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString conversation READ conversation NOTIFY changed)   // id of the exchange on the card, "" = none yet
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY daemonRunningChanged)
    // Push-to-talk (Opt+Space, IDEA.md 7.2): idle | listening | transcribing | heard (transcript shown, answer
    // coming) | unavailable (voiceText says what to install) | error
    Q_PROPERTY(QString voiceState READ voiceState NOTIFY voiceChanged)
    Q_PROPERTY(QString voiceText READ voiceText NOTIFY voiceChanged)
    Q_PROPERTY(bool voiceToggle READ voiceToggle NOTIFY voiceChanged)   // tapped: listening until the next tap
    // Write with Jarvis: the selected text, the chosen action and the streamed result
    Q_PROPERTY(bool writeOpen READ writeOpen WRITE setWriteOpen NOTIFY writeChanged)
    Q_PROPERTY(QString writeSource READ writeSource NOTIFY writeChanged)
    Q_PROPERTY(QString writeMode READ writeMode NOTIFY writeChanged)
    Q_PROPERTY(QString writeResult READ writeResult NOTIFY writeChanged)
    Q_PROPERTY(QString writePhase READ writePhase NOTIFY writeChanged)   // idle | streaming | done | error
    Q_PROPERTY(QString writeError READ writeError NOTIFY writeChanged)
    // The text came from the menu of a field that can take the result: "" no | "waiting" (no result yet) | "ready" (its text is unchanged)
    Q_PROPERTY(QString writeReplace READ writeReplace NOTIFY writeChanged)
    Q_PROPERTY(QString writeNote READ writeNote NOTIFY writeChanged)   // why it can't be replaced any more

public:
    explicit Jarvis(QObject *parent = nullptr);

    bool cardOpen() const { return m_cardOpen; }
    void setCardOpen(bool open);
    QString phase() const { return m_phase; }
    QString question() const { return m_question; }
    QString answer() const { return m_answer; }
    QString errorText() const { return m_error; }
    bool offline() const { return m_offline; }
    bool needsSetup() const { return m_phase == u"error" && m_error.contains(u"Settings > Jarvis"); }
    QString sharingApp() const { return m_sharingApp; }
    static bool screenAwareness();   // agent.json, read every time like the daemon does
    QVariantList notices() const { return m_notices; }
    QVariantList cards() const { return m_cards; }
    QVariantMap request() const { return m_request; }
    bool busy() const { return m_phase == u"thinking" || m_phase == u"streaming" || m_phase == u"confirm"; }
    bool daemonRunning() const { return m_daemonRunning; }
    QString conversation() const { return m_conversation; }

    // Menu bar button / Spotlight hand-off: show the card; a finished exchange starts fresh.
    Q_INVOKABLE void openCard();
    Q_INVOKABLE void ask(const QString &text);
    Q_INVOKABLE void confirm(bool approved);   // the sheet's Allow / Don't Allow
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void undo(const QString &undoId);
    Q_INVOKABLE void useCard(const QString &cardId, const QString &action);   // a click on a card; the daemon answers with Card
    Q_INVOKABLE void reset();                  // new conversation
    Q_INVOKABLE void openInApp();              // the Jarvis app, on this conversation
    Q_INVOKABLE void openSettings();           // System Settings > Jarvis (sign in with Claude / API key)

    QString voiceState() const { return m_voiceState; }
    QString voiceText() const { return m_voiceText; }
    bool voiceToggle() const { return m_voiceToggle; }
    Q_INVOKABLE void voicePress();             // Opt+Space down
    Q_INVOKABLE void voiceRelease();           // Opt+Space up: held = send now, tap = keep listening
    Q_INVOKABLE void stopListening(bool submit);
    Q_INVOKABLE void dismissVoice();

    bool writeOpen() const { return m_writeOpen; }
    void setWriteOpen(bool open);
    QString writeSource() const { return m_writeSource; }
    QString writeMode() const { return m_writeMode; }
    QString writeResult() const { return m_writeResult; }
    QString writePhase() const { return m_writePhase; }
    QString writeError() const { return m_writeError; }
    // "" = read the selection (Wayland primary selection, then the clipboard; the Edit menu path copies first)
    // `service` and `id`: the field it is from (shelfkit/typing/textbridge.h)
    Q_INVOKABLE void openWrite(const QString &text, const QString &service = {}, const QString &id = {});
    QString writeReplace() const { return m_writeReplace; }
    QString writeNote() const { return m_writeNote; }
    Q_INVOKABLE void replaceWithWriteResult();   // only ever from a click
    Q_INVOKABLE void rewrite(const QString &mode);
    Q_INVOKABLE void copyWriteResult();

Q_SIGNALS:
    void cardOpenChanged();
    void sharingAppChanged();
    void frontAppNameChanged();
    void changed();
    void noticesChanged();
    void cardsChanged();
    void requestChanged();
    void daemonRunningChanged();
    void voiceChanged();
    void writeChanged();
    void voiceAsked();   // a spoken question was heard: show the answer card

private Q_SLOTS:
    void onDelta(const QString &cid, const QString &text);
    void onToolRequest(const QString &cid, const QString &rid, const QString &tool, const QString &command, const QString &detail);
    void onNotice(const QString &cid, const QString &kind, const QString &text, const QString &undoId);
    void onCard(const QString &cid, const QString &item);
    void onDone(const QString &cid, const QString &info);
    void onError(const QString &cid, const QString &message);
    void onVoiceState(const QString &state, const QString &text);
    void onTranscript(const QString &cid, const QString &text);

private:
    bool mine(const QString &cid);
    void clearCards();
    void setPhase(const QString &p);
    void fail(const QString &message, bool offline);
    void call(const QString &method, const QVariantList &args, std::function<void(QDBusPendingCallWatcher *)> done = {});
    void setVoice(const QString &state, const QString &text);
    void startListening();
    void send(const QString &method, const QVariantList &args);
    void updateSharing();
    // Hands `then` the front window as JSON and its picture (PNG), or empty ones when nothing is to be shared
    void withFrontWindow(std::function<void(const QString &info, const QByteArray &picture)> then);
    void askField(const QString &method, const QVariantList &args, std::function<void(int)> answered);
    void fieldLost(int why);
    void checkField();
    bool writeEvent(const QString &cid) const { return !m_writeConversation.isEmpty() && cid == m_writeConversation; }

    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_cardOpen = false;
    bool m_daemonRunning = false;
    bool m_awaitingConversation = false;
    QString m_conversation;
    QString m_sharingApp, m_frontAppName;
    int m_askSerial = 0;     // a question given up while its window was being captured is never sent
    QString m_phase = QStringLiteral("idle");
    QString m_question, m_answer, m_error;
    bool m_offline = false;
    QVariantList m_notices, m_cards;
    QVariantMap m_request;
    QString m_voiceState = QStringLiteral("idle"), m_voiceText;
    bool m_voiceToggle = false;
    qint64 m_voicePressedAt = 0;
    class QTimer *m_voiceHide = nullptr;
    bool m_writeOpen = false;
    QString m_writeSource, m_writeMode, m_writeResult, m_writePhase = QStringLiteral("idle"), m_writeError, m_writeConversation;
    QString m_writeService, m_writeField, m_writeReplace, m_writeNote;
};
