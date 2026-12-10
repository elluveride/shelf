#include "jarvis.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace {
const QString kService = u"org.shelf.Agent1"_s;
const QString kPath = u"/org/shelf/Agent1"_s;
const QString kInterface = u"org.shelf.Agent1"_s;
}

Jarvis::Jarvis(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    // Signals are matched on the well-known name, so they keep arriving after the daemon restarts.
    bus.connect(kService, kPath, kInterface, u"Delta"_s, this, SLOT(onDelta(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"ToolRequest"_s, this,
                SLOT(onToolRequest(QString, QString, QString, QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Notice"_s, this, SLOT(onNotice(QString, QString, QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Done"_s, this, SLOT(onDone(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Error"_s, this, SLOT(onError(QString, QString)));
    m_watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        const bool running = !owner.isEmpty();
        if (running == m_daemonRunning)
            return;
        m_daemonRunning = running;
        Q_EMIT daemonRunningChanged();
        if (!running && busy())   // the daemon died mid-answer
            fail(tr("Jarvis stopped unexpectedly. It restarts on its own; ask again in a moment."), true);
    });
    if (auto *iface = bus.interface())
        m_daemonRunning = iface->isServiceRegistered(kService);
}

void Jarvis::setCardOpen(bool open)
{
    if (open == m_cardOpen)
        return;
    m_cardOpen = open;
    Q_EMIT cardOpenChanged();
}

void Jarvis::openCard()
{
    if (!busy() && m_request.isEmpty())
        reset();
    setCardOpen(true);
}

void Jarvis::reset()
{
    if (busy() && !m_conversation.isEmpty())
        call(u"Cancel"_s, {m_conversation});
    m_conversation.clear();
    m_awaitingConversation = false;
    m_question.clear();
    m_answer.clear();
    m_error.clear();
    m_offline = false;
    m_notices.clear();
    m_request.clear();
    m_phase = u"idle"_s;
    Q_EMIT noticesChanged();
    Q_EMIT requestChanged();
    Q_EMIT changed();
}

void Jarvis::setPhase(const QString &p)
{
    if (p == m_phase)
        return;
    m_phase = p;
    Q_EMIT changed();
}

void Jarvis::fail(const QString &message, bool offline)
{
    m_error = message;
    m_offline = offline;
    if (!m_request.isEmpty()) {
        m_request.clear();
        Q_EMIT requestChanged();
    }
    m_phase = u"error"_s;
    Q_EMIT changed();
}

void Jarvis::call(const QString &method, const QVariantList &args, std::function<void(QDBusPendingCallWatcher *)> done)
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

void Jarvis::ask(const QString &text)
{
    const QString q = text.trimmed();
    if (q.isEmpty())
        return;
    if (busy()) {
        if (!m_request.isEmpty())   // a follow-up while the sheet is up means "no" to the pending action
            confirm(false);
        else
            return;
    }
    setCardOpen(true);
    m_question = q;
    m_answer.clear();
    m_error.clear();
    m_offline = false;
    m_notices.clear();
    Q_EMIT noticesChanged();
    m_phase = u"thinking"_s;
    m_awaitingConversation = m_conversation.isEmpty();
    Q_EMIT changed();
    call(u"Ask"_s, {m_conversation, q}, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> reply = *w;
        if (reply.isError()) {
            const auto type = reply.error().type();
            const bool offline = type == QDBusError::ServiceUnknown || type == QDBusError::NoReply
                                 || type == QDBusError::Disconnected || type == QDBusError::NoServer
                                 || type == QDBusError::Other;   // Other covers Spawn.* (activation failed)
            fail(offline ? tr("Jarvis isn't running. It starts with your Shelf session; to start it now, run "
                              "systemctl --user start shelf-agent.")
                         : reply.error().message(), offline);
            return;
        }
        m_conversation = reply.value();
        m_awaitingConversation = false;
    });
}

bool Jarvis::mine(const QString &cid)
{
    if (!m_conversation.isEmpty())
        return cid == m_conversation;
    if (m_awaitingConversation && busy()) {   // a signal raced the Ask reply: adopt its conversation
        m_conversation = cid;
        m_awaitingConversation = false;
        return true;
    }
    return false;
}

void Jarvis::onDelta(const QString &cid, const QString &text)
{
    if (!mine(cid) || m_phase == u"error")
        return;
    m_answer += text;
    if (m_phase != u"confirm")
        m_phase = u"streaming"_s;
    Q_EMIT changed();
}

void Jarvis::onToolRequest(const QString &cid, const QString &rid, const QString &tool, const QString &command, const QString &detail)
{
    if (!mine(cid))
        return;
    QVariantMap r = QJsonDocument::fromJson(detail.toUtf8()).object().toVariantMap();
    r[u"requestId"_s] = rid;
    r[u"tool"_s] = tool;
    r[u"command"_s] = command;   // exactly what will run, shown verbatim on the sheet
    m_request = r;
    Q_EMIT requestChanged();
    setPhase(u"confirm"_s);
}

void Jarvis::onNotice(const QString &cid, const QString &kind, const QString &text, const QString &undoId)
{
    if (!mine(cid))
        return;
    if (kind == u"status") {   // transient "Reading notes.txt" line, not a chip
        m_notices.append(QVariantMap{{u"kind"_s, kind}, {u"text"_s, text}, {u"undoId"_s, QString()}});
    } else if (kind == u"undone") {
        for (auto &n : m_notices) {
            auto m = n.toMap();
            if (m.value(u"kind"_s).toString() == u"action" && m.value(u"undoPending"_s).toBool() && !m.value(u"undone"_s).toBool()) {
                m[u"undone"_s] = true;
                m[u"text"_s] = text;
                n = m;
            }
        }
    } else {
        m_notices.append(QVariantMap{{u"kind"_s, kind}, {u"text"_s, text}, {u"undoId"_s, undoId}});
    }
    Q_EMIT noticesChanged();
}

void Jarvis::onDone(const QString &cid, const QString &info)
{
    if (!mine(cid))
        return;
    Q_UNUSED(info)
    if (!m_request.isEmpty()) {
        m_request.clear();
        Q_EMIT requestChanged();
    }
    setPhase(u"done"_s);
}

void Jarvis::onError(const QString &cid, const QString &message)
{
    if (!mine(cid))
        return;
    fail(message, false);
}

void Jarvis::confirm(bool approved)
{
    if (m_request.isEmpty())
        return;
    const QString rid = m_request.value(u"requestId"_s).toString();
    m_request.clear();
    Q_EMIT requestChanged();
    setPhase(u"streaming"_s);
    call(u"Confirm"_s, {rid, approved});
}

void Jarvis::cancel()
{
    if (m_conversation.isEmpty() || !busy())
        return;
    call(u"Cancel"_s, {m_conversation});
}

void Jarvis::undo(const QString &undoId)
{
    if (undoId.isEmpty())
        return;
    for (auto &n : m_notices) {
        auto m = n.toMap();
        if (m.value(u"undoId"_s).toString() == undoId) {
            m[u"undoPending"_s] = true;
            n = m;
        }
    }
    Q_EMIT noticesChanged();
    call(u"Undo"_s, {undoId});
}
