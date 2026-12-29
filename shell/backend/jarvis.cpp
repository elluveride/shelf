#include "jarvis.h"
#include "../../shelfkit/typing/fieldreply.h"
#include "launch.h"

#include "windows.h"
#include "windowshot.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QBuffer>
#include <QClipboard>
#include <QDateTime>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QProcess>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>

#include <memory>

#include "shelf_tokens.h"

using namespace Qt::StringLiterals;

namespace {
const QString kService = u"org.shelf.Agent1"_s;
const QString kPath = u"/org/shelf/Agent1"_s;
const QString kInterface = u"org.shelf.Agent1"_s;
constexpr int kPictureSide = 1568;       // the longest side Claude looks at; more only costs upload
constexpr int kPictureWaitMs = 2000;     // then the question goes out with the window's text alone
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
    bus.connect(kService, kPath, kInterface, u"Card"_s, this, SLOT(onCard(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Done"_s, this, SLOT(onDone(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Error"_s, this, SLOT(onError(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"VoiceState"_s, this, SLOT(onVoiceState(QString, QString)));
    bus.connect(kService, kPath, kInterface, u"Transcript"_s, this, SLOT(onTranscript(QString, QString)));
    m_voiceHide = new QTimer(this);
    m_voiceHide->setSingleShot(true);
    connect(m_voiceHide, &QTimer::timeout, this, [this] { setVoice(u"idle"_s, {}); });
    m_watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        const bool running = !owner.isEmpty();
        if (running == m_daemonRunning)
            return;
        m_daemonRunning = running;
        Q_EMIT daemonRunningChanged();
        if (!running && busy())   // the daemon died mid-answer
            fail(tr("Jarvis stopped unexpectedly. It restarts on its own; ask again in a moment."), true);
        if (!running && m_writePhase == u"streaming") {
            m_writePhase = u"error"_s;
            m_writeError = tr("Jarvis stopped unexpectedly. It restarts on its own; try again in a moment.");
            Q_EMIT writeChanged();
        }
        if (!running && (m_voiceState == u"listening" || m_voiceState == u"transcribing"))
            setVoice(u"error"_s, tr("Jarvis stopped unexpectedly. Try again in a moment."));
    });
    connect(this, &Jarvis::frontAppNameChanged, this, &Jarvis::updateSharing);
    if (auto *iface = bus.interface())
        m_daemonRunning = iface->isServiceRegistered(kService);
}

void Jarvis::setCardOpen(bool open)
{
    if (open == m_cardOpen)
        return;
    m_cardOpen = open;
    updateSharing();
    Q_EMIT cardOpenChanged();
}

// ---------------------------------------------------------------- screen awareness
bool Jarvis::screenAwareness()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/agent.json"_s);
    return f.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(f.readAll()).object().value(u"screenAwareness"_s).toBool(false);
}

void Jarvis::updateSharing()
{
    QString app;
    if (m_cardOpen && screenAwareness())
        if (auto *t = WindowTracker::instance(); t && !t->frontWindow().isEmpty())
            app = m_frontAppName.isEmpty() ? t->frontWindow().value(u"appId"_s).toString() : m_frontAppName;
    if (app == m_sharingApp)
        return;
    m_sharingApp = app;
    Q_EMIT sharingAppChanged();
}

void Jarvis::withFrontWindow(std::function<void(const QString &, const QByteArray &)> then)
{
    auto *tracker = WindowTracker::instance();
    QVariantMap window = tracker && screenAwareness() ? tracker->frontWindow() : QVariantMap();
    if (window.isEmpty()) {
        then({}, {});
        return;
    }
    const QString uuid = window.take(u"uuid"_s).toString();
    if (!m_frontAppName.isEmpty())
        window[u"app"_s] = m_frontAppName;
    const QString info = QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(window)).toJson(QJsonDocument::Compact));
    auto sent = std::make_shared<bool>(false);
    auto once = [sent, info, then](const QByteArray &picture) {
        if (!std::exchange(*sent, true))
            then(info, picture);
    };
    QTimer::singleShot(kPictureWaitMs, this, [once] { once({}); });
    captureWindow(uuid, this, [this, once](const QImage &img, const QString &error) {
        if (img.isNull()) {
            fprintf(stderr, "Jarvis: no picture of the front window: %s\n", qPrintable(error));
            once({});
            return;
        }
        QThreadPool::globalInstance()->start([this, once, img] {   // PNG takes tens of ms: not on the GUI thread
            QByteArray png;
            QBuffer out(&png);
            out.open(QIODevice::WriteOnly);
            const bool large = qMax(img.width(), img.height()) > kPictureSide;
            (large ? img.scaled(kPictureSide, kPictureSide, Qt::KeepAspectRatio, Qt::SmoothTransformation) : img)
                .convertToFormat(QImage::Format_RGB32).save(&out, "PNG");
            QMetaObject::invokeMethod(this, [once, png] { once(png); }, Qt::QueuedConnection);
        });
    });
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
    ++m_askSerial;
    updateSharing();
    m_conversation.clear();
    m_awaitingConversation = false;
    m_question.clear();
    m_answer.clear();
    m_error.clear();
    m_offline = false;
    m_notices.clear();
    clearCards();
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

void Jarvis::openInApp()
{
    Launch::detached(u"shelf-jarvis"_s, m_conversation.isEmpty() ? QStringList() : QStringList{u"--open"_s, m_conversation});
}

void Jarvis::openSettings()
{
    Launch::detached(u"shelf-settings"_s, {u"--pane"_s, u"jarvis"_s});
    setCardOpen(false);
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
    clearCards();
    Q_EMIT noticesChanged();
    m_phase = u"thinking"_s;
    m_awaitingConversation = m_conversation.isEmpty();
    Q_EMIT changed();
    const int serial = ++m_askSerial;
    withFrontWindow([this, q, serial](const QString &info, const QByteArray &picture) {
        if (serial != m_askSerial)   // stopped, or a new conversation meanwhile
            return;
        if (info.isEmpty())
            send(u"Ask"_s, {m_conversation, q});
        else
            send(u"AskWithScreen"_s, {m_conversation, q, info, picture});
    });
}

void Jarvis::send(const QString &method, const QVariantList &args)
{
    const int serial = m_askSerial;
    call(method, args, [this, serial](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> reply = *w;
        if (serial != m_askSerial) {   // stopped before the daemon answered: stop it there too
            if (!reply.isError() && reply.value() != m_conversation)
                call(u"Cancel"_s, {reply.value()});
            return;
        }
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
        Q_EMIT changed();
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
    if (writeEvent(cid)) {
        m_writeResult += text;
        m_writePhase = u"streaming"_s;
        Q_EMIT writeChanged();
        return;
    }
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

void Jarvis::onCard(const QString &cid, const QString &json)
{
    const QVariantMap item = QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap();
    const QString id = item.value(u"id"_s).toString();
    if (id.isEmpty() || !mine(cid))
        return;
    for (QVariant &v : m_cards)
        if (v.toMap().value(u"id"_s).toString() == id) {   // the same card as it is now
            v = item;
            Q_EMIT cardsChanged();
            return;
        }
    if (!busy())   // an earlier question's, ticked in the Jarvis app
        return;
    m_cards.append(item);
    Q_EMIT cardsChanged();
}

void Jarvis::clearCards()
{
    if (m_cards.isEmpty())
        return;
    m_cards.clear();
    Q_EMIT cardsChanged();
}

void Jarvis::useCard(const QString &cardId, const QString &action)
{
    if (!m_conversation.isEmpty())
        call(u"UseCard"_s, {m_conversation, cardId, action});
}

void Jarvis::onDone(const QString &cid, const QString &info)
{
    if (writeEvent(cid)) {
        m_writePhase = u"done"_s;
        m_writeResult = m_writeResult.trimmed();
        Q_EMIT writeChanged();
        checkField();
        return;
    }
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
    if (writeEvent(cid)) {
        m_writePhase = u"error"_s;
        m_writeError = message;
        Q_EMIT writeChanged();
        return;
    }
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
    if (!busy())
        return;
    if (m_conversation.isEmpty()) {   // not with the daemon yet
        ++m_askSerial;
        m_awaitingConversation = false;
        setPhase(u"done"_s);
        return;
    }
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

// ---------------------------------------------------------------- push-to-talk
void Jarvis::setVoice(const QString &state, const QString &text)
{
    if (state == m_voiceState && text == m_voiceText)
        return;
    m_voiceState = state;
    m_voiceText = text;
    if (state != u"listening")
        m_voiceToggle = false;
    m_voiceHide->stop();
    if (state == u"unavailable" || state == u"error")
        m_voiceHide->start(int(shelf::tokens::voicePill_errorMs));
    else if (state == u"heard")
        m_voiceHide->start(int(shelf::tokens::voicePill_holdMs));
    Q_EMIT voiceChanged();
}

void Jarvis::startListening()
{
    setVoice(u"listening"_s, {});   // optimistic: the pill shows at once; the daemon confirms or says what's missing
    call(u"StartListening"_s, {m_conversation.isEmpty() || !m_cardOpen ? QString() : m_conversation},
         [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<bool> reply = *w;
        if (reply.isError())
            setVoice(u"error"_s, tr("Jarvis isn't running, so it can't listen. Start it with systemctl --user start shelf-agent."));
        // false: VoiceState(unavailable|error, hint) arrives as a signal
    });
}

void Jarvis::voicePress()
{
    if (m_voiceState == u"listening") {   // second tap of a toggle, or a press while listening: send it
        stopListening(true);
        return;
    }
    m_voicePressedAt = QDateTime::currentMSecsSinceEpoch();
    m_voiceToggle = false;
    startListening();
}

void Jarvis::voiceRelease()
{
    if (m_voiceState != u"listening" || !m_voicePressedAt)
        return;
    const qint64 held = QDateTime::currentMSecsSinceEpoch() - m_voicePressedAt;
    m_voicePressedAt = 0;
    if (held < qint64(shelf::tokens::voicePill_tapMs)) {   // a tap: keep listening until the next tap
        m_voiceToggle = true;
        Q_EMIT voiceChanged();
        return;
    }
    stopListening(true);
}

void Jarvis::stopListening(bool submit)
{
    m_voicePressedAt = 0;
    if (m_voiceState == u"listening")
        setVoice(submit ? u"transcribing"_s : u"idle"_s, {});
    if (!submit) {
        call(u"StopListening"_s, {false});
        return;
    }
    withFrontWindow([this](const QString &info, const QByteArray &picture) {
        if (info.isEmpty())
            call(u"StopListening"_s, {true});
        else
            call(u"StopListeningWithScreen"_s, {info, picture});
    });
}

void Jarvis::dismissVoice()
{
    if (m_voiceState == u"listening")
        stopListening(false);
    else
        setVoice(u"idle"_s, {});
}

void Jarvis::onVoiceState(const QString &state, const QString &text)
{
    if (state == u"idle" && m_voiceState == u"heard")
        return;   // the transcript stays up for its hold time
    if (state == u"idle" && !text.isEmpty()) {   // "I didn't catch that."
        setVoice(u"error"_s, text);
        return;
    }
    setVoice(state, text);
}

void Jarvis::onTranscript(const QString &cid, const QString &text)
{
    // The daemon already asked; adopt that conversation so the card streams its answer.
    if (cid != m_conversation)
        m_conversation = cid;
    m_awaitingConversation = false;
    m_question = text;
    m_answer.clear();
    m_error.clear();
    m_offline = false;
    m_notices.clear();
    clearCards();
    if (!m_request.isEmpty()) {
        m_request.clear();
        Q_EMIT requestChanged();
    }
    m_phase = u"thinking"_s;
    Q_EMIT noticesChanged();
    Q_EMIT changed();
    setVoice(u"heard"_s, text);
    setCardOpen(true);
    Q_EMIT voiceAsked();
}

// ---------------------------------------------------------------- Write with Jarvis
void Jarvis::setWriteOpen(bool open)
{
    if (open == m_writeOpen)
        return;
    m_writeOpen = open;
    if (!open && m_writePhase == u"streaming" && !m_writeConversation.isEmpty())
        call(u"Cancel"_s, {m_writeConversation});
    Q_EMIT writeChanged();
}

// The field's app decides, now and again when Replace is clicked. It may hang, or be gone: then nothing is replaced.
void Jarvis::askField(const QString &method, const QVariantList &args, std::function<void(int)> answered)
{
    auto msg = QDBusMessage::createMethodCall(m_writeService, u"/Field"_s, u"org.shelf.Field"_s, method);
    msg.setArguments(QVariantList{m_writeField} + args);
    msg.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, FieldReply::AnswerMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, answered, id = m_writeField] {
        w->deleteLater();
        const QDBusPendingReply<int> r = *w;
        if (id == m_writeField)      // else another text is on the panel by now
            answered(r.isError() ? int(FieldReply::Gone) : r.value());
    });
}

void Jarvis::fieldLost(int why)
{
    m_writeField.clear();
    m_writeReplace.clear();
    m_writeNote = why == FieldReply::Changed ? tr("The text has changed meanwhile, so it can't be replaced. You can still copy this.")
                                             : tr("The field isn't there any more, so nothing can be replaced. You can still copy this.");
    Q_EMIT writeChanged();
}

void Jarvis::checkField()
{
    if (m_writeField.isEmpty() || m_writeResult.isEmpty())
        return;
    askField(u"CanReplace"_s, {}, [this](int answer) {
        if (answer != FieldReply::Done) {
            fieldLost(answer);
        } else if (m_writePhase == u"done") {      // not another way of writing it, begun meanwhile
            m_writeReplace = u"ready"_s;
            Q_EMIT writeChanged();
        }
    });
}

void Jarvis::replaceWithWriteResult()
{
    if (m_writeReplace != u"ready" || m_writePhase != u"done" || m_writeResult.isEmpty())
        return;
    m_writeReplace = u"waiting"_s;      // one click, one time
    Q_EMIT writeChanged();
    // the space around the selected words stays: the result has none
    const auto edge = [this](bool first) {
        qsizetype n = 0;
        while (n < m_writeSource.size() && m_writeSource.at(first ? n : m_writeSource.size() - 1 - n).isSpace())
            ++n;
        return first ? m_writeSource.first(n) : m_writeSource.last(n);
    };
    askField(u"Replace"_s, {QString(edge(true) + m_writeResult + edge(false)), qlonglong(FieldReply::now())}, [this](int answer) {
        if (answer != FieldReply::Done) {
            fieldLost(answer);
            return;
        }
        m_writeField.clear();
        m_writeReplace.clear();
        setWriteOpen(false);
        Q_EMIT writeChanged();
    });
}

void Jarvis::openWrite(const QString &text, const QString &service, const QString &id)
{
    m_writeNote.clear();
    m_writeService = service;
    // the shell's own fields (Spotlight) close for this panel: there is nothing to go back to
    m_writeField = service.startsWith(u':') && service != QDBusConnection::sessionBus().baseService() && !text.trimmed().isEmpty() ? id : QString();
    m_writeReplace = m_writeField.isEmpty() ? QString() : u"waiting"_s;
    m_writeMode.clear();
    m_writeResult.clear();
    m_writeError.clear();
    m_writePhase = u"idle"_s;
    m_writeConversation.clear();
    m_writeSource = text;
    if (m_writeSource.trimmed().isEmpty()) {
        // the selection: Wayland's primary selection holds the selected text of the focused app; the Edit menu
        // path copies first, so fall back to the clipboard
        for (const QStringList &args : {QStringList{u"--primary"_s, u"--no-newline"_s}, QStringList{u"--no-newline"_s}}) {
            if (QStandardPaths::findExecutable(u"wl-paste"_s).isEmpty())
                break;
            // a password copied from a password manager is marked: never shown here, never sent
            QProcess p;
            p.start(u"wl-paste"_s, QStringList{u"--list-types"_s} + args.mid(0, args.size() - 1));
            if (!p.waitForFinished(800) || p.readAllStandardOutput().contains("x-kde-passwordManagerHint"))
                continue;
            p.start(u"wl-paste"_s, args);
            if (p.waitForFinished(800) && p.exitCode() == 0)
                m_writeSource = QString::fromUtf8(p.readAllStandardOutput());
            if (!m_writeSource.trimmed().isEmpty())
                break;
        }
        if (m_writeSource.trimmed().isEmpty())
            if (auto *cb = QGuiApplication::clipboard(); cb && cb->mimeData() && !cb->mimeData()->hasFormat(u"x-kde-passwordManagerHint"_s))
                m_writeSource = cb->text();
    }
    m_writeOpen = true;
    Q_EMIT writeChanged();
}

void Jarvis::rewrite(const QString &mode)
{
    if (m_writeSource.trimmed().isEmpty() || m_writePhase == u"streaming")
        return;
    m_writeMode = mode;
    m_writeResult.clear();
    m_writeError.clear();
    m_writePhase = u"streaming"_s;
    if (!m_writeReplace.isEmpty())
        m_writeReplace = u"waiting"_s;
    m_writeConversation.clear();
    Q_EMIT writeChanged();
    call(u"Rewrite"_s, {mode, m_writeSource}, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> reply = *w;
        if (reply.isError()) {
            m_writePhase = u"error"_s;
            m_writeError = tr("Jarvis isn't running. Start it with systemctl --user start shelf-agent.");
        } else {
            m_writeConversation = reply.value();
        }
        Q_EMIT writeChanged();
    });
}

void Jarvis::copyWriteResult()
{
    if (m_writeResult.isEmpty())
        return;
    if (auto *cb = QGuiApplication::clipboard())
        cb->setText(m_writeResult);
}
