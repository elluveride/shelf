#include "agent.h"
#include "picture.h"

#include <QProcess>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {
const QString kService = u"org.shelf.Agent1"_s;
const QString kPath = u"/org/shelf/Agent1"_s;
const QString kInterface = u"org.shelf.Agent1"_s;

QVariantList parseList(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).array().toVariantList();
}
}

Agent::Agent(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kInterface, u"Delta"_s, this, SLOT(onDelta(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"ToolRequest"_s, this,
                SLOT(onToolRequest(QString, QString, QString, QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Notice"_s, this, SLOT(onNotice(QString, QString, QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Done"_s, this, SLOT(onDone(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Card"_s, this, SLOT(onCard(QString, QString)));
    bus.connect(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"ScreenshotDone"_s, this, SLOT(onScreenshotDone(QString)));
    bus.connect(kService, kPath, kInterface, u"Error"_s, this, SLOT(onError(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"ConversationStarted"_s, this, SLOT(onConversationStarted(QString, QString)));
    m_watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        const bool running = !owner.isEmpty();
        if (running == m_daemonRunning)
            return;
        m_daemonRunning = running;
        Q_EMIT daemonRunningChanged();
        if (running)
            refresh();
        else if (m_busy) {
            append({{u"type"_s, u"error"_s}, {u"text"_s, tr("Jarvis stopped unexpectedly. It restarts on its own; ask again in a moment.")}});
            setBusy(false);
        }
    });
    // the shell went away under its selector: the window must come back
    auto *shell = new QDBusServiceWatcher(u"org.shelf.Shell"_s, bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(shell, &QDBusServiceWatcher::serviceUnregistered, this, [this] { onScreenshotDone({}); });
    if (auto *iface = bus.interface())
        m_daemonRunning = iface->isServiceRegistered(kService);
    refresh();   // D-Bus activation starts the daemon if it isn't running
}

void Agent::call(const QString &method, const QVariantList &args, std::function<void(QDBusPendingCallWatcher *)> done)
{
    auto msg = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
    msg.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 15000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        if (done)
            done(w);
        w->deleteLater();
    });
}

void Agent::setQuery(const QString &q)
{
    if (q == m_query)
        return;
    m_query = q;
    Q_EMIT queryChanged();
    refresh();
}

void Agent::refresh()
{
    const QString q = m_query.trimmed();
    call(q.isEmpty() ? u"ListConversations"_s : u"SearchConversations"_s, q.isEmpty() ? QVariantList{} : QVariantList{q},
         [this, q](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> r = *w;
        if (r.isError() || q != m_query.trimmed())
            return;
        QVariantList list = parseList(r.value());
        // Write with Jarvis rewrites live in history too, but the sidebar shows chats
        list.erase(std::remove_if(list.begin(), list.end(), [](const QVariant &v) {
            return v.toMap().value(u"kind"_s).toString() == u"rewrite";
        }), list.end());
        m_conversations = list;
        Q_EMIT conversationsChanged();
        if (!m_current.isEmpty()) {
            for (const auto &v : std::as_const(m_conversations)) {
                const auto m = v.toMap();
                if (m.value(u"id"_s).toString() == m_current && m.value(u"pinned"_s).toBool() != m_pinned) {
                    m_pinned = m.value(u"pinned"_s).toBool();
                    Q_EMIT currentChanged();
                }
            }
        }
    });
}

void Agent::load(const QString &id)
{
    call(u"GetConversation"_s, {id}, [this, id](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> r = *w;
        if (r.isError() || id != m_current || r.value().isEmpty())
            return;
        const QJsonObject o = QJsonDocument::fromJson(r.value().toUtf8()).object();
        m_title = o.value(u"title"_s).toString();
        m_pinned = o.value(u"pinned"_s).toBool();
        m_tainted = o.value(u"tainted"_s).toBool();
        m_transcript = o.value(u"transcript"_s).toArray().toVariantList();
        Q_EMIT currentChanged();
        Q_EMIT transcriptChanged();
        setBusy(o.value(u"busy"_s).toBool());
    });
}

void Agent::open(const QString &id)
{
    if (id.isEmpty())
        return;
    m_current = id;
    m_awaiting = false;
    m_transcript.clear();
    m_title.clear();
    m_tainted = false;
    Q_EMIT currentChanged();
    Q_EMIT transcriptChanged();
    setBusy(false);
    load(id);
}

void Agent::newConversation()
{
    m_current.clear();
    m_awaiting = false;
    m_title.clear();
    m_pinned = m_tainted = false;
    m_transcript.clear();
    Q_EMIT currentChanged();
    Q_EMIT transcriptChanged();
    setBusy(false);
}

void Agent::setBusy(bool busy, const QString &status)
{
    if (busy == m_busy && status == m_status)
        return;
    m_busy = busy;
    m_status = status;
    Q_EMIT busyChanged();
}

void Agent::append(const QVariantMap &item)
{
    m_transcript.append(item);
    Q_EMIT transcriptChanged();
}

void Agent::send(const QString &text)
{
    const QString q = text.trimmed();
    if ((q.isEmpty() && m_attachments.isEmpty()) || m_busy)
        return;
    QVariantMap item{{u"type"_s, u"user"_s}, {u"text"_s, q}};
    if (!m_attachments.isEmpty())
        item[u"files"_s] = m_attachments;
    append(item);
    if (m_title.isEmpty()) {
        m_title = q.left(80);
        Q_EMIT currentChanged();
    }
    setBusy(true, tr("Thinking…"));
    m_awaiting = m_current.isEmpty();
    const QStringList files = m_attachments;
    const auto reply = [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) {
            append({{u"type"_s, u"error"_s},
                    {u"text"_s, tr("Jarvis isn't running. It starts with your Shelf session; to start it now, run "
                                   "systemctl --user start shelf-agent.")}});
            setBusy(false);
            return;
        }
        if (m_current != r.value()) {
            m_current = r.value();
            Q_EMIT currentChanged();
        }
        m_awaiting = false;
        refresh();
    };
    if (!files.isEmpty()) {
        m_tainted = true;   // the daemon marks it too; show the badge at once
        Q_EMIT currentChanged();
        clearAttachments();
        call(u"AskWithFiles"_s, {m_current, q, files}, reply);
    } else {
        call(u"Ask"_s, {m_current, q}, reply);
    }
}

bool Agent::mine(const QString &cid)
{
    if (!m_current.isEmpty())
        return cid == m_current;
    if (m_awaiting && m_busy) {   // a signal raced the Ask reply: adopt its conversation
        m_current = cid;
        m_awaiting = false;
        Q_EMIT currentChanged();
        return true;
    }
    return false;
}

void Agent::onDelta(const QString &cid, const QString &text)
{
    if (!mine(cid))
        return;
    if (!m_transcript.isEmpty()) {
        auto last = m_transcript.last().toMap();
        if (last.value(u"type"_s).toString() == u"assistant") {
            last[u"text"_s] = QString(last.value(u"text"_s).toString() + text);
            m_transcript.last() = last;
            Q_EMIT transcriptChanged();
            if (!m_status.isEmpty())
                setBusy(true);
            return;
        }
    }
    append({{u"type"_s, u"assistant"_s}, {u"text"_s, text}});
    setBusy(true);
}

void Agent::onToolRequest(const QString &cid, const QString &rid, const QString &tool, const QString &command, const QString &detail)
{
    if (!mine(cid))
        return;
    append({{u"type"_s, u"request"_s}, {u"requestId"_s, rid}, {u"tool"_s, tool}, {u"command"_s, command},
            {u"detail"_s, QJsonDocument::fromJson(detail.toUtf8()).object().toVariantMap()}, {u"state"_s, u"pending"_s}});
    setBusy(true, tr("Waiting for you"));
}

void Agent::onNotice(const QString &cid, const QString &kind, const QString &text, const QString &undoId)
{
    if (!mine(cid))
        return;
    if (kind == u"undone") {
        for (int i = m_transcript.size() - 1; i >= 0; --i) {
            auto m = m_transcript[i].toMap();
            if (m.value(u"type"_s).toString() == u"notice" && !m.value(u"undoId"_s).toString().isEmpty()
                && !m.value(u"undone"_s).toBool()) {
                m[u"undone"_s] = true;
                m_transcript[i] = m;
                break;
            }
        }
    }
    append({{u"type"_s, u"notice"_s}, {u"kind"_s, kind}, {u"text"_s, text}, {u"undoId"_s, undoId}});
    if (kind == u"status")
        setBusy(true, text + u"…"_s);
}

void Agent::onDone(const QString &cid, const QString &)
{
    if (!mine(cid))
        return;
    for (int i = 0; i < m_transcript.size(); ++i) {
        auto m = m_transcript[i].toMap();
        if (m.value(u"type"_s).toString() == u"request" && m.value(u"state"_s).toString() == u"pending") {
            m[u"state"_s] = u"expired"_s;
            m_transcript[i] = m;
        }
    }
    Q_EMIT transcriptChanged();
    setBusy(false);
    refresh();
    load(cid);   // the daemon's transcript is the record (titles, states)
    Q_EMIT finished(cid);
}

void Agent::onCard(const QString &cid, const QString &json)
{
    if (!mine(cid))
        return;
    const QVariantMap item = QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap();
    const QString id = item.value(u"id"_s).toString();
    for (QVariant &v : m_transcript)
        if (!id.isEmpty() && v.toMap().value(u"id"_s).toString() == id) {
            v = item;
            Q_EMIT transcriptChanged();
            return;
        }
    append(item);
}

void Agent::useCard(const QString &cardId, const QString &action)
{
    call(u"UseCard"_s, {m_current, cardId, action});
}

void Agent::attachScreenshot()
{
    if (m_shooting)
        return;
    m_shooting = true;
    Q_EMIT takingScreenshot(true);
    QTimer::singleShot(700, this, [this] {   // the window is in the Dock by then (Genie: 500 ms)
        auto msg = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"Screenshot"_s);
        msg << 4;
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 5000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
            if (w->isError())   // no shell: nothing will come
                onScreenshotDone({});
            w->deleteLater();
        });
    });
}

void Agent::onScreenshotDone(const QString &file)
{
    if (!m_shooting)
        return;
    m_shooting = false;
    if (!file.isEmpty())
        attach({file});
    Q_EMIT takingScreenshot(false);
    comeForward();
}

void Agent::comeForward()
{
    // out of the Dock again: a Wayland window can't do that itself
    auto msg = QDBusMessage::createMethodCall(u"org.shelf.Shell"_s, u"/Shell"_s, u"org.shelf.Shell"_s, u"ActivateApp"_s);
    msg << u"org.shelf.jarvis"_s;
    msg.setAutoStartService(false);
    QDBusConnection::sessionBus().asyncCall(msg, 2000);
}

void Agent::setCalendar(const QVariantMap &sheet)
{
    m_calendar = sheet;
    Q_EMIT calendarChanged();
}

void Agent::openEvent(const QString &key)
{
    call(u"GetEvent"_s, {key}, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) {
            append({{u"type"_s, u"error"_s}, {u"text"_s, tr("The event can't be shown: Jarvis isn't running. To start it now, run systemctl --user start shelf-agent.")}});
            return;
        }
        QVariantMap event = QJsonDocument::fromJson(r.value().toUtf8()).object().toVariantMap();
        event[u"kind"_s] = event.isEmpty() ? u"gone"_s : u"event"_s;
        setCalendar(event);
    });
}

void Agent::setEventAlert(int minutes)
{
    const QString key = m_calendar.value(u"key"_s).toString();
    call(u"SetEventAlert"_s, {m_calendar.value(u"id"_s).toLongLong(), minutes}, [this, key](QDBusPendingCallWatcher *) {
        if (m_calendar.value(u"key"_s).toString() == key)
            openEvent(key);   // as it is now
    });
}

void Agent::openCalendarFiles(const QStringList &paths)
{
    call(u"PreviewCalendar"_s, {paths}, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> r = *w;
        QVariantMap found = r.isError() ? QVariantMap{{u"error"_s, tr("Jarvis isn't running. To start it now, run systemctl --user start shelf-agent.")}}
                                        : QJsonDocument::fromJson(r.value().toUtf8()).object().toVariantMap();
        if (found.contains(u"error"_s))
            found = {{u"kind"_s, u"error"_s}, {u"message"_s, found.value(u"error"_s)}};
        else
            found[u"kind"_s] = u"file"_s;
        setCalendar(found);
    });
}

void Agent::addCalendar()
{
    const QString token = m_calendar.value(u"token"_s).toString();
    if (token.isEmpty() || m_adding)
        return;
    m_adding = true;
    call(u"AddCalendar"_s, {token}, [this, token](QDBusPendingCallWatcher *w) {
        m_adding = false;
        QDBusPendingReply<QString> r = *w;
        QVariantMap done = r.isError() ? QVariantMap{{u"error"_s, tr("Jarvis doesn't answer. Look into your calendar before you try again.")}}
                                       : QJsonDocument::fromJson(r.value().toUtf8()).object().toVariantMap();
        const bool failed = done.contains(u"error"_s);
        done[u"message"_s] = done.value(u"error"_s);
        done[u"kind"_s] = failed ? u"error"_s : u"added"_s;
        done[u"token"_s] = token;
        setCalendar(done);
    });
}

void Agent::undoCalendar()
{
    if (m_calendar.value(u"kind"_s).toString() != u"added" || m_adding)
        return;
    m_adding = true;
    call(u"UndoCalendar"_s, {m_calendar.value(u"token"_s).toString()}, [this](QDBusPendingCallWatcher *w) {
        m_adding = false;
        QDBusPendingReply<QString> r = *w;
        QVariantMap done = r.isError() ? QVariantMap{{u"error"_s, tr("Jarvis doesn't answer. Look into your calendar before you try again.")}}
                                       : QJsonDocument::fromJson(r.value().toUtf8()).object().toVariantMap();
        const bool failed = done.contains(u"error"_s);
        done[u"message"_s] = done.value(u"error"_s);
        done[u"kind"_s] = failed ? u"error"_s : u"undone"_s;
        done[u"undoing"_s] = true;
        setCalendar(done);
    });
}

void Agent::deleteEvent(bool allDates)
{
    if (m_calendar.value(u"kind"_s).toString() != u"event")
        return;
    call(u"DeleteEvent"_s, {allDates ? m_calendar.value(u"id"_s).toString() : m_calendar.value(u"key"_s).toString()});
    closeCalendar();
}

void Agent::openSettings()
{
    QProcess::startDetached(u"shelf-settings"_s, {u"--pane"_s, u"jarvis"_s});
}

void Agent::onError(const QString &cid, const QString &message)
{
    if (!mine(cid))
        return;
    append({{u"type"_s, u"error"_s}, {u"text"_s, message}});
    setBusy(false);
    refresh();
    Q_EMIT finished(cid);
}

void Agent::onConversationStarted(const QString &cid, const QString &origin)
{
    Q_UNUSED(origin)
    Q_UNUSED(cid)
    refresh();   // voice/Finder conversations appear in the sidebar
}

void Agent::confirm(const QString &requestId, bool approved)
{
    for (int i = 0; i < m_transcript.size(); ++i) {
        auto m = m_transcript[i].toMap();
        if (m.value(u"requestId"_s).toString() == requestId && m.value(u"state"_s).toString() == u"pending") {
            m[u"state"_s] = approved ? u"allowed"_s : u"denied"_s;
            m_transcript[i] = m;
            Q_EMIT transcriptChanged();
            setBusy(true, tr("Thinking…"));
            call(u"Confirm"_s, {requestId, approved});
            return;
        }
    }
}

void Agent::cancel()
{
    if (!m_current.isEmpty() && m_busy)
        call(u"Cancel"_s, {m_current});
}

void Agent::undo(const QString &undoId)
{
    if (!undoId.isEmpty())
        call(u"Undo"_s, {undoId});
}

void Agent::setPinnedFor(const QString &id, bool pinned)
{
    call(u"PinConversation"_s, {id, pinned}, [this](QDBusPendingCallWatcher *) { refresh(); });
    if (id == m_current) {
        m_pinned = pinned;
        Q_EMIT currentChanged();
    }
}

void Agent::rename(const QString &id, const QString &title)
{
    if (title.trimmed().isEmpty())
        return;
    call(u"RenameConversation"_s, {id, title.trimmed()}, [this](QDBusPendingCallWatcher *) { refresh(); });
    if (id == m_current) {
        m_title = title.trimmed();
        Q_EMIT currentChanged();
    }
}

void Agent::remove(const QString &id)
{
    call(u"DeleteConversation"_s, {id}, [this](QDBusPendingCallWatcher *) { refresh(); });
    if (id == m_current)
        newConversation();
}

void Agent::attach(const QStringList &pathsOrUrls)
{
    for (const QString &p : pathsOrUrls) {
        const QUrl u(p);
        const QString path = u.isLocalFile() ? u.toLocalFile() : QDir::cleanPath(QFileInfo(p).absoluteFilePath());
        if (!path.isEmpty() && QFileInfo::exists(path) && !m_attachments.contains(path))
            m_attachments.append(path);
    }
    Q_EMIT attachmentsChanged();
}

void Agent::removeAttachment(int index)
{
    if (index < 0 || index >= m_attachments.size())
        return;
    m_attachments.removeAt(index);
    Q_EMIT attachmentsChanged();
}

void Agent::clearAttachments()
{
    if (m_attachments.isEmpty())
        return;
    m_attachments.clear();
    Q_EMIT attachmentsChanged();
}

bool Agent::isPicture(const QString &path) const { return ::isPicture(path); }
