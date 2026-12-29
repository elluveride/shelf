#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class QDBusPendingCallWatcher;
class QDBusServiceWatcher;

// The Jarvis app's client of the shelf-agent daemon (org.shelf.Agent1, agent/shelf_agent/service.py): the
// conversation list (search, pins), one open conversation's transcript (from GetConversation, then kept live from
// the Delta / ToolRequest / Notice / Done / Error signals) and the composer (Ask, or AskWithFiles when Finder sent
// files). Like the shell's Jarvis it never approves anything itself: only confirm(id, true) from a sheet's Allow.
class Agent : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY daemonRunningChanged)
    Q_PROPERTY(QVariantList conversations READ conversations NOTIFY conversationsChanged)   // [{id,title,snippet,pinned,updated,tainted,kind,busy}]
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString currentId READ currentId NOTIFY currentChanged)
    Q_PROPERTY(QString title READ title NOTIFY currentChanged)
    Q_PROPERTY(bool pinned READ pinned NOTIFY currentChanged)
    Q_PROPERTY(bool tainted READ tainted NOTIFY currentChanged)   // outside content entered this conversation
    Q_PROPERTY(QVariantList transcript READ transcript NOTIFY transcriptChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY busyChanged)   // last "Reading …" line while busy
    Q_PROPERTY(QVariantMap calendar READ calendar NOTIFY calendarChanged)   // the sheet over the window: {} | {kind: "event", id, key, title, when, place, notes, repeats, alert, alerts} | {kind: "gone"}
    // | {kind: "file", token, file, new, changed, same, events, more, notes} | {kind: "added", token, new, changed} | {kind: "undone", removed, restored, kept, more}
    // | {kind: "error", message, undoing}
    Q_PROPERTY(QStringList attachments READ attachments NOTIFY attachmentsChanged)   // absolute paths for the next ask

public:
    explicit Agent(QObject *parent = nullptr);

    bool daemonRunning() const { return m_daemonRunning; }
    QVariantList conversations() const { return m_conversations; }
    QString query() const { return m_query; }
    void setQuery(const QString &q);
    QString currentId() const { return m_current; }
    QString title() const { return m_title; }
    bool pinned() const { return m_pinned; }
    bool tainted() const { return m_tainted; }
    QVariantList transcript() const { return m_transcript; }
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QStringList attachments() const { return m_attachments; }
    QVariantMap calendar() const { return m_calendar; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void newConversation();
    Q_INVOKABLE void send(const QString &text);
    Q_INVOKABLE void confirm(const QString &requestId, bool approved);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void undo(const QString &undoId);
    Q_INVOKABLE void setPinnedFor(const QString &id, bool pinned);
    Q_INVOKABLE void rename(const QString &id, const QString &title);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void attach(const QStringList &pathsOrUrls);
    // The shell's area selector (Space: a window); the picture joins the attachments. The window steps aside meanwhile.
    Q_INVOKABLE void attachScreenshot();
    // A click on a card: on | off, done:<id> | open:<id>, front:<window>, open:<path>
    Q_INVOKABLE void useCard(const QString &cardId, const QString &action);
    Q_INVOKABLE void removeAttachment(int index);
    Q_INVOKABLE void clearAttachments();
    Q_INVOKABLE bool isPicture(const QString &path) const;   // shown as a small picture; goes along as one (pictures.py)
    void comeForward();   // the shell brings the window to the front, out of the Dock too
    Q_INVOKABLE void openEvent(const QString &key);   // a row of the Calendar widget
    Q_INVOKABLE void setEventAlert(int minutes);      // of the one shown; -1 = none
    Q_INVOKABLE void deleteEvent(bool allDates);      // the one shown; the sheet has asked
    void openCalendarFiles(const QStringList &paths);   // .ics: shows what is in them
    Q_INVOKABLE void addCalendar();                   // what is shown, after the user's Add
    Q_INVOKABLE void undoCalendar();                  // what was just added
    Q_INVOKABLE void closeCalendar() { setCalendar({}); }
    Q_INVOKABLE void openSettings();   // System Settings > Jarvis (sign in / API key / model)

Q_SIGNALS:
    void takingScreenshot(bool now);   // Main.qml puts the window into the Dock meanwhile
    void daemonRunningChanged();
    void conversationsChanged();
    void queryChanged();
    void currentChanged();
    void transcriptChanged();
    void busyChanged();
    void attachmentsChanged();
    void calendarChanged();
    void finished(const QString &conversationId);   // a turn of the open conversation ended (tests, --grab)

private Q_SLOTS:
    void onDelta(const QString &cid, const QString &text);
    void onToolRequest(const QString &cid, const QString &rid, const QString &tool, const QString &command, const QString &detail);
    void onNotice(const QString &cid, const QString &kind, const QString &text, const QString &undoId);
    void onCard(const QString &cid, const QString &item);
    void onScreenshotDone(const QString &file);
    void onDone(const QString &cid, const QString &info);
    void onError(const QString &cid, const QString &message);
    void onConversationStarted(const QString &cid, const QString &origin);

private:
    bool mine(const QString &cid);
    void append(const QVariantMap &item);
    void setBusy(bool busy, const QString &status = {});
    void load(const QString &id);
    void setCalendar(const QVariantMap &sheet);
    void call(const QString &method, const QVariantList &args, std::function<void(QDBusPendingCallWatcher *)> done = {});

    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_daemonRunning = false;
    bool m_shooting = false;   // "+" > Take Screenshot: the next ScreenshotDone is ours
    bool m_awaiting = false;   // asked in a new conversation, its id not back yet
    QVariantList m_conversations, m_transcript;
    QString m_query, m_current, m_title, m_status;
    bool m_pinned = false, m_tainted = false, m_busy = false;
    QStringList m_attachments;
    QVariantMap m_calendar;
    bool m_adding = false;
};
