#include "service.h"
#include "protocol.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

static constexpr int kAnswerMs = 20000, kAwayMs = 60000, kWaiting = 32;
static constexpr const char *kPhone = "org.shelf.PhoneApp", *kMessages = "org.shelf.Messages";

static QString json(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QStringList PhoneService::features()
{
    return {u"notifications"_s, u"messages"_s};
}

PhoneService::PhoneService(QObject *parent)
    : QObject(parent), m_link(&m_identity, this),
      m_notes(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u"/shelf-phone"_s, this),
      m_settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/phone.conf"_s, QSettings::IniFormat)
{
    m_time.start();
    m_expiry.setInterval(1000);
    connect(&m_expiry, &QTimer::timeout, this, [this] { expire(false); });
    // its notifications outlive a walk to the letter box, not the phone
    m_away.setSingleShot(true);
    m_away.setInterval(kAwayMs);
    connect(&m_away, &QTimer::timeout, &m_notes, &Notes::clear);

    connect(&m_link, &PhoneLink::changed, this, [this] { Q_EMIT Changed(); Q_EMIT PairingChanged(); });
    connect(&m_link, &PhoneLink::heard, this, &PhoneService::heard);
    connect(&m_link, &PhoneLink::arrived, this, [this] {
        m_away.stop();
        m_notes.setPhone(m_identity.phoneName());
    });
    connect(&m_link, &PhoneLink::paired, this, [this] {
        m_notes.setPhone(m_identity.phoneName());
        m_notes.tell(u"paired"_s, tr("Phone Connected"), tr("“%1” can now reach this computer.").arg(m_identity.phoneName()), {}, u"phone"_s);
    });
    connect(&m_link, &PhoneLink::left, this, [this] {
        expire(true);
        m_can.clear();
        m_battery = -1;
        m_away.start();
    });
    connect(&m_link, &PhoneLink::unpaired, this, [this](bool saved) {
        forget();
        if (!saved)
            m_notes.tell(u"unpaired"_s, tr("The phone is still on the disk"), tr("Shelf couldn't delete what it knows about the phone. Look at the folder %1.").arg(Identity::defaultFolder()), {}, u"phone"_s);
    });

    connect(&m_notes, &Notes::dismissed, this, [this](const QString &key) { m_link.say(u"note.dismiss"_s, {{u"key"_s, key}}); });
    connect(&m_notes, &Notes::replied, this, [this](const QString &key, const QString &text) {
        m_waiting.insert(++m_re, {{}, u"done"_s, key, m_time.elapsed() + kAnswerMs});
        m_expiry.start();
        if (!m_link.say(u"note.reply"_s, {{u"re"_s, m_re}, {u"key"_s, key}, {u"text"_s, text.left(2048)}}))
            answered({{u"re"_s, m_re}, {u"ok"_s, false}}, u"done"_s);
    });
}

bool PhoneService::start()
{
    if (!m_identity.load())
        return false;
    m_link.open();
    return true;
}

// ---------------------------------------------------------------- who asks
// A well-known name can be taken by any program that runs as the same user while its owner isn't there: this stops accidents, scripts and
// sandboxed apps (their proxy gives them none of these names), not malware with the user's rights (docs/phone.md)
bool PhoneService::only(std::initializer_list<const char *> names)
{
    if (!calledFromDBus())
        return true;
    for (const char *n : names)
        if (connection().interface()->serviceOwner(QLatin1StringView(n)).value() == message().service())
            return true;
    sendErrorReply(QDBusError::AccessDenied, u"Only for Shelf's own apps"_s);
    return false;
}

QString PhoneService::fail(const QString &why)
{
    if (calledFromDBus())
        sendErrorReply(u"org.shelf.Phone1.Error"_s, why);
    return {};
}

bool PhoneService::on(const QString &feature) const
{
    return features().contains(feature) && m_settings.value(u"features/"_s + feature, feature != u"clipboard").toBool();
}

QString PhoneService::State()
{
    QJsonObject on;
    for (const QString &f : features())
        on[f] = this->on(f);
    QJsonObject o{{u"paired"_s, m_identity.paired()}, {u"connected"_s, m_link.connected()}, {u"name"_s, m_identity.phoneName()}, {u"on"_s, on},
                  {u"trouble"_s, m_link.trouble()}, {u"listening"_s, !m_link.addresses().isEmpty()}, {u"pairing"_s, m_link.pairing()},
                  {u"can"_s, QJsonArray::fromStringList(m_can)}};
    if (m_battery >= 0) {
        o[u"battery"_s] = m_battery;
        o[u"charging"_s] = m_charging;
        o[u"android"_s] = m_android;
    }
    return json(o);
}

// ---------------------------------------------------------------- pairing
QString PhoneService::Pairing()
{
    if (!only({kPhone}))
        return {};
    if (!m_link.pairing())
        return json({});
    return json({{u"seconds"_s, m_link.pairingSeconds()}, {u"link"_s, m_link.linkText()}, {u"code"_s, m_link.code()},
                 {u"candidate"_s, m_link.candidate()}, {u"accepted"_s, m_link.codeAccepted()}});
}

void PhoneService::StartPairing()
{
    if (only({kPhone}))
        m_link.startPairing();
}

void PhoneService::StopPairing()
{
    if (only({kPhone}))
        m_link.stopPairing();
}

void PhoneService::AnswerCode(const QString &code, bool same)
{
    if (only({kPhone}))
        m_link.answerCode(code, same);
}

void PhoneService::Unpair()
{
    if (only({kPhone}) && !m_link.unpair())
        fail(u"disk"_s);
}

void PhoneService::SetFeature(const QString &feature, bool on)
{
    if (!only({kPhone}) || !features().contains(feature))
        return;
    m_settings.setValue(u"features/"_s + feature, on);
    m_settings.sync();
    if (feature == u"notifications" && !on)
        m_notes.clear();
    Q_EMIT Changed();
}

void PhoneService::Quit()
{
    if (!only({kPhone}))
        return;
    m_link.stopPairing();
    m_link.hangUp(u"off"_s);
    m_notes.clear();
    QTimer::singleShot(300, qApp, &QCoreApplication::quit);   // the last word goes out first
}

// ---------------------------------------------------------------- questions to the phone
QString PhoneService::ask(const QString &name, QJsonObject fields, const QString &answer, const QString &key)
{
    if (!m_link.connected())
        return fail(u"gone"_s);
    if (m_waiting.size() >= kWaiting)
        return fail(u"busy"_s);
    fields[u"re"_s] = ++m_re;
    if (!m_link.say(name, fields))
        return fail(u"busy"_s);
    setDelayedReply(true);
    m_waiting.insert(m_re, {message(), answer, key, m_time.elapsed() + kAnswerMs});
    m_expiry.start();
    return {};
}

void PhoneService::answered(const QJsonObject &f, const QString &kind)
{
    const auto it = m_waiting.constFind(f[u"re"].toInt());
    if (it == m_waiting.cend() || (kind != u"done" && (kind != it->answer || (!it->key.isEmpty() && f[u"thread"].toString() != it->key))))
        return;   // nobody asked that
    const Waiting w = *it;
    m_waiting.erase(it);
    const bool ok = kind != u"done" || f[u"ok"].toBool();
    if (w.call.type() != QDBusMessage::MethodCallMessage) {   // a reply typed into a notification
        if (!ok)
            m_notes.tell(u"reply"_s, tr("Your reply wasn't sent"), tr("The phone couldn't send it. The notification may be gone there."), {}, u"phone"_s);
        return;
    }
    // "done" and all is well where a list was asked for: there is none
    if (!ok || (kind == u"done" && w.answer != u"done"))
        QDBusConnection::sessionBus().send(w.call.createErrorReply(u"org.shelf.Phone1.Error"_s, ok ? u"failed"_s : phone::oneLine(f[u"why"].toString(u"failed"_s))));
    else
        QDBusConnection::sessionBus().send(w.call.createReply(json(f)));
}

void PhoneService::expire(bool all)
{
    const qint64 now = m_time.elapsed();
    QList<int> late;
    for (auto it = m_waiting.cbegin(); it != m_waiting.cend(); ++it)
        if (all || it->until < now)
            late << it.key();
    for (int re : std::as_const(late))
        answered({{u"re"_s, re}, {u"ok"_s, false}, {u"why"_s, all ? u"gone"_s : u"no-answer"_s}}, u"done"_s);
    if (m_waiting.isEmpty())
        m_expiry.stop();
}

QString PhoneService::Threads(int count)
{
    if (!only({kMessages}))
        return {};
    return on(u"messages"_s) ? ask(u"sms.threads.get"_s, {{u"count"_s, qBound(1, count, 100)}}, u"sms.threads"_s) : fail(u"off"_s);
}

QString PhoneService::Messages(const QString &thread, qlonglong before, int count)
{
    if (!only({kMessages}))
        return {};
    if (!on(u"messages"_s))
        return fail(u"off"_s);
    if (thread.isEmpty() || thread.size() > 32 || before < 0)
        return fail(u"failed"_s);
    return ask(u"sms.messages.get"_s, {{u"thread"_s, thread}, {u"before"_s, before}, {u"count"_s, qBound(1, count, 50)}}, u"sms.messages"_s, thread);
}

QString PhoneService::SendText(const QString &id, const QString &to, const QString &text)
{
    if (!only({kMessages}))
        return {};
    if (!on(u"messages"_s))
        return fail(u"off"_s);
    if (id.isEmpty() || id.size() > 36 || to.isEmpty() || to.size() > 64 || text.trimmed().isEmpty() || text.size() > 1600)
        return fail(u"failed"_s);
    return ask(u"sms.send"_s, {{u"id"_s, id}, {u"to"_s, to}, {u"text"_s, text}}, u"done"_s);
}

// ---------------------------------------------------------------- what the phone says (checked against protocol.json)
void PhoneService::heard(const QString &name, const QJsonObject &f)
{
    if (name == u"state") {
        m_battery = f[u"battery"].toInt();
        m_charging = f[u"charging"].toBool();
        m_android = f[u"android"].toInt();
        m_can.clear();
        for (const QJsonValue v : f[u"can"].toArray())
            m_can << v.toString();
        Q_EMIT Changed();
    } else if (name == u"icon") {
        m_notes.icon(f[u"pkg"].toString(), f[u"png"].toString());
    } else if (name == u"note") {
        if (on(u"notifications"_s))
            m_notes.show(f);
    } else if (name == u"note.gone") {
        m_notes.gone(f[u"key"].toString());
    } else if (name == u"sms.new") {
        if (on(u"messages"_s))
            Q_EMIT TextsChanged(f[u"thread"].toString());
    } else if (f.contains(u"re")) {
        answered(f, name);
    }
}

void PhoneService::forget()
{
    expire(true);
    m_away.stop();
    m_notes.clear();
    m_can.clear();
    m_battery = -1;
    Q_EMIT Changed();
    Q_EMIT TextsChanged(QString());
}
