#include "service.h"
#include "protocol.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUrl>

#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

static constexpr int kAnswerMs = 20000, kAwayMs = 60000, kWaiting = 32;
static constexpr const char *kPhone = "org.shelf.PhoneApp", *kMessages = "org.shelf.Messages", *kShell = "org.shelf.Shell", *kFinder = "org.shelf.Finder", *kScreen = "org.shelf.PhoneScreen", *kCamera = "org.shelf.PhoneCamera";

static QString runtime(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u'/' + name;
}

static QString json(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QStringList PhoneService::features()
{
    return {u"notifications"_s, u"messages"_s, u"files"_s, u"clipboard"_s, u"pages"_s, u"media"_s, u"calls"_s, u"screen"_s, u"camera"_s};
}

PhoneService::PhoneService(QObject *parent)
    : QObject(parent), m_link(&m_identity, this),
      m_notes(runtime(u"shelf-phone"_s), this), m_files(&m_link, &m_notes, {}, this), m_player(runtime(u"shelf-phone-art"_s), this), m_video(&m_link, this),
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
    connect(&m_link, &PhoneLink::data, this, [this](quint8 kind, const QByteArray &payload) {
        if (!(kind == phone::FileFrame ? m_files.data(payload) : m_video.data(payload)))
            m_link.refuse();
    });
    connect(&m_link, &PhoneLink::arrived, this, [this] {
        m_away.stop();
        const QString name = m_identity.phoneName();
        m_notes.setPhone(name);
        m_files.setPhone(name);
        m_player.setPhone(name);
        sayCan();
        m_files.arrived();
    });
    connect(&m_link, &PhoneLink::paired, this, [this] {
        m_notes.tell(u"paired"_s, tr("Phone Connected"), tr("“%1” can now reach this computer.").arg(m_identity.phoneName()), {}, u"phone"_s);
    });
    connect(&m_link, &PhoneLink::left, this, [this] {
        expire(true);
        m_can.clear();
        m_battery = -1;
        m_ringing = false;
        m_files.left();
        m_video.stop(u"gone"_s, false);
        m_player.clear();
        m_notes.withdraw(u"call"_s);
        m_away.start();
    });
    connect(&m_files, &Files::changed, this, &PhoneService::TransfersChanged);
    connect(&m_player, &PhonePlayer::wanted, this, [this](const QJsonObject &f) { m_link.say(u"media.do"_s, f); });
    connect(&m_notes, &Notes::chosen, this, [this](const QString &tag, const QString &action) {
        static const QStringList does = {u"silence"_s, u"decline"_s, u"answer"_s};
        if (tag == u"call" && does.contains(action) && !m_call.isEmpty())
            m_link.say(u"call.do"_s, {{u"re"_s, ++m_re}, {u"id"_s, m_call}, {u"what"_s, action}});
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
// A well-known name can be taken by any program that runs as the same user while its owner isn't there. So the caller must also run the very
// file that was installed next to this service (the same inode: a path could be made up in a mount namespace). That stops scripts and
// programs that only take the name, not malware that gets into one of Shelf's own apps or changes its program in flight (docs/phone.md)
static bool runs(uint pid, const QString &program)
{
    struct stat its, ours;
    return pid && ::stat(QByteArray("/proc/" + QByteArray::number(pid) + "/exe").constData(), &its) == 0
        && ::stat(QFile::encodeName(QCoreApplication::applicationDirPath() + u"/../bin/"_s + program).constData(), &ours) == 0
        && its.st_dev == ours.st_dev && its.st_ino == ours.st_ino;
}

bool PhoneService::only(std::initializer_list<const char *> names)
{
    if (!calledFromDBus())
        return true;
    auto *bus = connection().interface();
    const QString caller = message().service();
    for (const char *n : names) {
        if (bus->serviceOwner(QLatin1StringView(n)).value() != caller)
            continue;
        const QString program = qstrcmp(n, kShell) == 0 ? u"shelf-shell"_s : qstrcmp(n, kFinder) == 0 ? u"shelf-finder"_s : u"shelf-phone"_s;
        if (runs(bus->servicePid(caller).value(), program))
            return true;
    }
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
                  {u"trouble"_s, m_link.trouble()}, {u"listening"_s, !m_link.addresses().isEmpty()}, {u"networks"_s, QJsonArray::fromStringList(m_link.networks())}, {u"pairing"_s, m_link.pairing()},
                  {u"can"_s, QJsonArray::fromStringList(m_can)}};
    if (m_battery >= 0) {
        o[u"battery"_s] = m_battery;
        o[u"charging"_s] = m_charging;
        o[u"system"_s] = m_release;
    }
    o[u"ringing"_s] = m_ringing;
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
    if (feature == u"media" && !on)
        m_player.clear();
    if (feature == u"files" && !on)
        m_files.clear();
    if (!on && !feature.isEmpty() && m_video.what() == feature)
        m_video.stop(u"off"_s);
    if (feature == u"clipboard" && !on)
        m_clip.clear();
    sayCan();
    Q_EMIT Changed();
}

void PhoneService::Quit()
{
    if (!only({kPhone}))
        return;
    m_link.stopPairing();
    m_video.stop(u"off"_s);
    m_files.clear();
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

// ---------------------------------------------------------------- files, clipboard, pages, ringing
void PhoneService::SendFiles(const QStringList &paths)
{
    if (!only({kPhone, kFinder}))
        return;
    const QString why = !on(u"files"_s) || !can(u"files"_s) ? u"off"_s : m_files.send(paths);
    if (!why.isEmpty())
        fail(why);
}

QString PhoneService::Transfers()
{
    return only({kPhone}) ? json({{u"list"_s, m_files.list()}}) : QString();
}

void PhoneService::AnswerFiles(uint id, bool yes)
{
    if (only({kPhone}))
        m_files.answer(id, yes);
}

void PhoneService::StopFiles(uint id)
{
    if (only({kPhone}))
        m_files.stop(id);
}

void PhoneService::Scan()
{
    if (!only({kPhone, kFinder}))
        return;
    if (!on(u"files"_s) || !can(u"scan"_s)) {
        fail(u"off"_s);
        return;
    }
    m_files.expectScan();
    ask(u"scan.start"_s, {}, u"done"_s);
}

void PhoneService::Copied(const QString &text)
{
    if (!only({kShell}) || !on(u"clipboard"_s) || !can(u"clipboard"_s) || text.isEmpty() || text.size() > 65536 || text == m_lastClip)
        return;   // the last: it came from there
    m_lastClip = text;
    m_link.say(u"clip"_s, {{u"text"_s, text}});
}

QString PhoneService::TakeClip()
{
    return only({kShell}) ? std::exchange(m_clip, QString()) : QString();
}

void PhoneService::SendPage(const QString &url, const QString &title)
{
    if (!only({kPhone}))
        return;
    if (!on(u"pages"_s) || !can(u"pages"_s) || !phone::goodPage(url) || !m_link.say(u"page"_s, {{u"url"_s, url}, {u"title"_s, title.left(256)}}))
        fail(u"failed"_s);
}

void PhoneService::Ring(bool on)
{
    if (!only({kPhone, kShell}))
        return;
    if (!can(u"ring"_s) || !m_link.say(u"ring"_s, {{u"on"_s, on}}))
        fail(u"gone"_s);
}

QDBusUnixFileDescriptor PhoneService::StartVideo(const QString &what, const QString &side, int most)
{
    if (what == u"camera" ? !only({kCamera}) : !only({kScreen}))
        return {};
    if (!on(what) || !can(what) || !(side.isEmpty() || (what == u"camera" && (side == u"back" || side == u"front")))) {
        fail(m_link.connected() ? u"off"_s : u"gone"_s);
        return {};
    }
    const int fd = m_video.start(++m_re, what, side, most, what == u"screen" && can(u"screen.control"_s));
    if (fd < 0) {
        fail(u"failed"_s);
        return {};
    }
    const QDBusUnixFileDescriptor out(fd);   // keeps a copy of its own
    close(fd);
    return out;
}

void PhoneService::sayCan()
{
    QJsonArray can;
    for (const QString &f : features())
        if (f != u"notifications" && f != u"messages" && on(f))
            can.append(f);
    if (on(u"files"_s))
        can.append(u"scan"_s);
    m_link.say(u"state"_s, {{u"can"_s, can}});
}

void PhoneService::call(const QJsonObject &f)
{
    const QString id = f[u"id"].toString(), name = phone::oneLine(f[u"name"].toString()), number = phone::oneLine(f[u"number"].toString());
    if (f[u"state"] != u"ringing"_s) {
        if (id == m_call) {
            m_call.clear();
            m_notes.withdraw(u"call"_s);
        }
        return;
    }
    m_call = id;
    QStringList actions;
    const QJsonArray can = f[u"can"].toArray();
    for (const auto &[what, label] : {std::pair(u"answer"_s, tr("Answer")), std::pair(u"decline"_s, tr("Decline")), std::pair(u"silence"_s, tr("Silence"))})
        if (can.contains(what))
            actions << what << label;
    m_notes.tell(u"call"_s, !name.isEmpty() ? name : !number.isEmpty() ? number : tr("Unknown Caller"), name.isEmpty() || number.isEmpty() ? tr("Incoming call on your phone") : tr("Incoming call, %1").arg(number),
                 actions, {}, true);
}

// ---------------------------------------------------------------- what the phone says (checked against protocol.json)
void PhoneService::heard(const QString &name, const QJsonObject &f)
{
    if (name == u"state") {
        m_battery = f[u"battery"].toInt();
        m_charging = f[u"charging"].toBool();
        m_release = (f[u"system"] == u"ios"_s ? u"iOS "_s : u"Android "_s) + phone::oneLine(f[u"release"].toString());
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
    } else if (name.startsWith(u"file.")) {
        if (!on(u"files"_s) && name == u"file.offer")
            m_link.say(u"file.stop"_s, {{u"id"_s, f[u"id"]}, {u"why"_s, u"declined"_s}});
        else if (!m_files.hear(name, f))
            m_link.refuse();
    } else if (name == u"clip") {
        if (on(u"clipboard"_s) && !f[u"text"].toString().isEmpty()) {
            m_clip = m_lastClip = f[u"text"].toString();
            Q_EMIT ClipArrived();
        }
    } else if (name == u"page") {
        const QString url = f[u"url"].toString(), title = phone::oneLine(f[u"title"].toString());
        if (on(u"pages"_s) && phone::goodPage(url)) {
            const QString host = QUrl(url).host();
            m_notes.tell(u"page"_s, title.isEmpty() ? tr("A page from “%1”").arg(m_identity.phoneName()) : title, tr("Open %1").arg(host), {u"default"_s, tr("Open")}, u"page:"_s + url);
        }
    } else if (name == u"media") {
        if (on(u"media"_s))
            m_player.media(f);
    } else if (name == u"media.art") {
        if (on(u"media"_s))
            m_player.art(f[u"id"].toString(), f[u"png"].toString());
    } else if (name == u"media.gone") {
        m_player.gone(f[u"id"].toString());
    } else if (name == u"call") {
        if (on(u"calls"_s))
            call(f);
    } else if (name == u"ringing") {
        m_ringing = f[u"on"].toBool();
        Q_EMIT Changed();
    } else if (name == u"video.on" || name == u"video.stop") {
        if (!m_video.hear(name, f))
            m_link.refuse();
    } else if (name == u"video.offer") {
        // somebody chose it on the phone; here it still takes a click
        if (on(f[u"what"].toString()) && f[u"what"] == u"screen"_s)
            m_notes.tell(u"screen"_s, tr("Show the screen of “%1”?").arg(m_identity.phoneName()), tr("It was offered on the phone."), {u"default"_s, tr("Show")}, u"screen"_s);
    } else if (f.contains(u"re")) {
        if (m_video.isMine(f[u"re"].toInt()))
            m_video.answered(f);
        else
            answered(f, name);
    }
}

void PhoneService::forget()
{
    expire(true);
    m_video.stop(u"gone"_s, false);
    m_away.stop();
    m_files.clear();
    m_player.clear();
    m_notes.clear();
    m_call.clear();
    m_clip.clear();
    m_lastClip.clear();
    m_can.clear();
    m_battery = -1;
    Q_EMIT Changed();
    Q_EMIT TextsChanged(QString());
}
