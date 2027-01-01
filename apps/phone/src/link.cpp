#include "link.h"
#include "protocol.h"

#include <QDir>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QSocketNotifier>
#include <QSslConfiguration>

#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>

using namespace Qt::StringLiterals;
using phone::limits;

static constexpr int kQuietMs = 240000, kPongMs = 60000;   // a phone that says nothing is asked, and given up a minute later

struct PhoneLink::Peer {
    QSslSocket *socket = nullptr;
    QByteArray buffer, hash;
    QString name;
    QTimer patience;          // a stranger's, or the wait for a pong
    QElapsedTimer refill, heard;
    double messages = limits().burst, acks = limits().acksBurst;
    bool greeted = false, known = false, leaving = false, asked = false;
};

// One listening socket for each address
class PhoneLink::Door : public QTcpServer
{
public:
    Door(PhoneLink *link, const QNetworkAddressEntry &entry)
        : QTcpServer(link), m_link(link), m_entry(entry)
    {
        setMaxPendingConnections(limits().strangers);
        setListenBacklogSize(8);
    }
    const QNetworkAddressEntry &entry() const { return m_entry; }

protected:
    void incomingConnection(qintptr descriptor) override { m_link->welcome(descriptor); }

private:
    PhoneLink *m_link;
    QNetworkAddressEntry m_entry;
};

PhoneLink::PhoneLink(Identity *identity, QObject *parent)
    : QObject(parent), m_identity(identity)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(1000);
    m_again.setSingleShot(true);
    m_again.setInterval(2000);
    connect(&m_again, &QTimer::timeout, this, &PhoneLink::lookAtNetwork);
    connect(&m_settle, &QTimer::timeout, this, &PhoneLink::lookAtNetwork);
    m_until.setSingleShot(true);
    connect(&m_until, &QTimer::timeout, this, &PhoneLink::stopPairing);
    m_pulse.setInterval(kQuietMs / 4);
    m_pulse.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_pulse, &QTimer::timeout, this, [this] {
        if (!m_phone || m_phone->asked || m_phone->heard.elapsed() < kQuietMs)
            return;
        m_phone->asked = true;
        m_phone->patience.start(kPongMs);
        tell(m_phone, u"ping"_s);
    });
}

PhoneLink::~PhoneLink()
{
    for (Peer *p : std::as_const(m_peers)) {
        p->socket->disconnect(this);
        delete p->socket;
        delete p;
    }
    qDeleteAll(m_dropped);
    if (m_news >= 0)
        ::close(m_news);
}

bool PhoneLink::isHome(const QString &interface, const QString &sys)
{
    // By what it is, not by its name: ZeroTier, Waydroid and the next container tool all call theirs something else
    const QString dir = sys + u'/' + interface;
    if (QFileInfo::exists(dir + u"/device"_s))
        return true;
    const QStringList below = QDir(dir).entryList({u"lower_*"_s}, QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
    return std::any_of(below.cbegin(), below.cend(), [&](const QString &l) { return QFileInfo::exists(sys + u'/' + l.sliced(6) + u"/device"_s); });
}

void PhoneLink::open()
{
    lookAtNetwork();
    if (m_news >= 0)
        return;
    // the kernel says when an address comes or goes
    const int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_ROUTE);
    sockaddr_nl a{};
    a.nl_family = AF_NETLINK;
    a.nl_groups = RTMGRP_IPV4_IFADDR | RTMGRP_LINK;
    if (fd < 0 || bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0) {
        if (fd >= 0)
            ::close(fd);
        return;
    }
    m_news = fd;
    auto *news = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(news, &QSocketNotifier::activated, this, [this, fd] {
        char drain[8192];
        while (recv(fd, drain, sizeof drain, 0) > 0) { }
        m_settle.start();
    });
}

void PhoneLink::lookAtNetwork()
{
    QList<QNetworkAddressEntry> want;
    const QString test = qEnvironmentVariable("SHELF_PHONE_LISTEN");   // tests: loopback only, never a real network
    if (!test.isEmpty()) {
        QNetworkAddressEntry e;
        e.setIp(QHostAddress(test));
        e.setPrefixLength(24);   // 127.0.0.2 is a neighbour, 127.0.1.1 is not
        if (e.ip().isLoopback())
            want << e;
    } else {
        for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
            const auto f = i.flags();
            if (!f.testFlags(QNetworkInterface::IsUp | QNetworkInterface::IsRunning) || f.testAnyFlags(QNetworkInterface::IsLoopBack | QNetworkInterface::IsPointToPoint) || !isHome(i.name()))
                continue;
            for (const QNetworkAddressEntry &e : i.addressEntries())
                if (want.size() < 4 && phone::isPrivate(e.ip().toString()))
                    want << e;
        }
    }
    const QStringList before = addresses();
    const QString troubleBefore = m_trouble;
    m_trouble = want.isEmpty() ? u"network"_s : QString();
    for (qsizetype i = m_doors.size() - 1; i >= 0; --i)
        if (!m_doors[i]->isListening() || !want.contains(m_doors[i]->entry()))
            m_doors.takeAt(i)->deleteLater();
    for (const QNetworkAddressEntry &e : std::as_const(want)) {
        if (std::any_of(m_doors.cbegin(), m_doors.cend(), [&e](Door *d) { return d->entry() == e; }))
            continue;
        auto *door = new Door(this, e);
        const int port = m_port ? m_port : test.isEmpty() ? limits().port : qEnvironmentVariableIntValue("SHELF_PHONE_PORT");
        if (door->listen(e.ip(), quint16(port))) {
            m_port = door->serverPort();
            m_doors << door;
        } else {
            m_trouble = u"port"_s;
            delete door;
        }
    }
    if (m_trouble == u"port")   // whatever has it may let go; the network won't say so
        m_again.start();
    else
        m_again.stop();
    if (before != addresses() || troubleBefore != m_trouble)
        Q_EMIT changed();
}

QStringList PhoneLink::addresses() const
{
    QStringList out;
    for (const Door *d : m_doors)
        out << d->serverAddress().toString();
    return out;
}

QStringList PhoneLink::networks() const
{
    QStringList out;
    for (const Door *d : m_doors) {
        const int length = d->entry().prefixLength();
        out << QHostAddress(d->entry().ip().toIPv4Address() & (length > 0 ? ~0U << (32 - length) : 0U)).toString() + u'/' + QString::number(length);
    }
    out.removeDuplicates();
    return out;
}

// ---------------------------------------------------------------- strangers
void PhoneLink::welcome(qintptr descriptor)
{
    auto *s = new QSslSocket(this);
    if (!s->setSocketDescriptor(descriptor)) {
        delete s;
        return;
    }
    const auto strangers = std::count_if(m_peers.cbegin(), m_peers.cend(), [](Peer *p) { return !p->known; });
    // one device that holds all the places would keep the phone out
    const auto fromThere = std::count_if(m_peers.cbegin(), m_peers.cend(), [s](Peer *p) { return !p->known && p->socket->peerAddress() == s->peerAddress(); });
    const bool near = std::any_of(m_doors.cbegin(), m_doors.cend(), [s](Door *d) {
        return d->serverAddress() == s->localAddress() && s->peerAddress().isInSubnet(d->entry().ip(), d->entry().prefixLength());
    });
    if (!near || strangers >= limits().strangers || fromThere >= (limits().strangers + 1) / 2) {
        s->abort();
        s->deleteLater();
        return;
    }
    s->setReadBufferSize(limits().frame + 8);
    QSslConfiguration c;
    c.setProtocol(QSsl::TlsV1_3);
    c.setLocalCertificate(m_identity->certificate());
    c.setPrivateKey(m_identity->key());
    c.setPeerVerifyMode(QSslSocket::QueryPeer);   // self-made: no authority knows it. Its hash is what counts, below
    c.setSslOption(QSsl::SslOptionDisableSessionTickets, true);
    c.setSslOption(QSsl::SslOptionDisableSessionSharing, true);
    c.setSslOption(QSsl::SslOptionDisableSessionPersistence, true);
    s->setSslConfiguration(c);

    auto *p = new Peer;
    p->socket = s;
    p->refill.start();
    p->heard.start();
    p->patience.setSingleShot(true);
    connect(&p->patience, &QTimer::timeout, this, [this, p] { drop(p); });
    p->patience.start(limits().seconds * 1000);
    m_peers << p;
    connect(s, &QSslSocket::encrypted, this, [p] {
        if (const QSslCertificate c = p->socket->peerCertificate(); !c.isNull())
            p->hash = phone::hash(c.toDer());
    });
    connect(s, &QSslSocket::readyRead, this, [this, p] { read(p); });
    connect(s, &QSslSocket::encryptedBytesWritten, this, [this, p] { if (p == m_phone && roomForData()) Q_EMIT drained(); });
    connect(s, &QSslSocket::disconnected, this, [this, p] { drop(p); });
    connect(s, &QSslSocket::errorOccurred, this, [this, p] { if (!p->socket->isEncrypted()) drop(p); });
    s->startServerEncryption();
}

void PhoneLink::read(Peer *p)
{
    const QPointer<QSslSocket> alive(p->socket);
    p->buffer += p->socket->readAll();
    while (alive && m_peers.contains(p)) {
        if (p->leaving) {
            p->buffer.clear();
            return;
        }
        const phone::Taken t = phone::takeFrame(p->buffer, p->known ? limits().frame : limits().frameNew);
        if (t.what == phone::Taken::Nothing)
            return;
        if (p->known && (t.kind == phone::FileFrame || t.kind == phone::VideoFrame)) {   // limited by what was agreed on, not by their number
            p->heard.restart();
            Q_EMIT data(t.kind, t.payload);
            continue;
        }
        const phone::Checked m = t.what == phone::Taken::Broken || t.kind != phone::JsonFrame ? phone::Checked() : phone::check(phone::Side::Phone, t.payload);
        const double passed = p->refill.restart() / 1000.0;
        p->messages = std::min(double(limits().burst), p->messages + passed * limits().perSecond);
        p->acks = std::min(double(limits().acksBurst), p->acks + passed * limits().acksPerSecond);
        if ((p->known && m.result == phone::Checked::Ok && phone::isAck(m.name) ? p->acks : p->messages) < 1)
            return farewell(p, u"limit"_s);
        (p->known && m.result == phone::Checked::Ok && phone::isAck(m.name) ? p->acks : p->messages) -= 1;
        if (p->hash.isEmpty())
            return farewell(p, u"bad-message"_s);
        if (m.result == phone::Checked::Bad)
            return farewell(p, u"bad-message"_s);
        p->heard.restart();
        if (p->known && p->asked) {
            p->asked = false;
            p->patience.stop();
        }
        if (m.result == phone::Checked::Ok)
            handle(p, m.name, m.fields);
    }
}

void PhoneLink::handle(Peer *p, const QString &name, const QJsonObject &fields)
{
    if (!p->greeted) {
        if (name != u"hello")
            return farewell(p, u"bad-message"_s);
        p->greeted = true;
        p->name = phone::oneLine(fields[u"name"].toString());
        if (p->name.isEmpty())
            p->name = u"Android"_s;
        if (fields[u"v"].toInt() != limits().version)
            return farewell(p, u"version"_s);
        if (m_identity->paired() && phone::same(p->hash, m_identity->phone()))
            return makeKnown(p);
        if (m_identity->paired() || !pairing())
            return farewell(p, u"not-paired"_s);
        return greet(p, false);
    }
    if (!p->known) {
        if (!phone::forStrangers(name) || name == u"hello")
            return farewell(p, u"not-paired"_s);
        return pairStep(p, name, fields);
    }
    if (name == u"unpair") {
        const bool saved = m_identity->unpair();
        drop(p);
        Q_EMIT unpaired(saved);
        Q_EMIT changed();
    } else if (name != u"pong" && !phone::forStrangers(name)) {
        Q_EMIT heard(name, fields);
    }
}

void PhoneLink::greet(Peer *p, bool known)
{
    QJsonObject o{{u"v"_s, limits().version}, {u"name"_s, QHostInfo::localHostName().left(64)}, {u"paired"_s, known}};
    if (known)
        o[u"addresses"_s] = QJsonArray::fromStringList(addresses());
    tell(p, u"hello"_s, o);
}

void PhoneLink::makeKnown(Peer *p)
{
    p->known = true;
    p->patience.stop();
    if (Peer *old = std::exchange(m_phone, nullptr)) {   // the same phone again: its old connection is dead or about to be
        old->known = false;
        Q_EMIT left();
        farewell(old, u"replaced"_s);
    }
    m_phone = p;
    m_pulse.start();
    greet(p, true);
    Q_EMIT arrived();
    Q_EMIT changed();
}

// ---------------------------------------------------------------- pairing
void PhoneLink::startPairing()
{
    stopPairing();
    m_secret = phone::random(16);
    m_tries = 0;
    m_until.start(limits().pairSeconds * 1000);
    Q_EMIT changed();
}

void PhoneLink::stopPairing()
{
    m_until.stop();
    m_secret.clear();
    Peer *p = m_candidate;
    forgetCode();
    if (p && !p->known) {
        tell(p, u"pair.no"_s);
        farewell(p, u"not-paired"_s);
    }
    Q_EMIT changed();
}

QString PhoneLink::linkText() const
{
    // paired already: a phone that knows this PC only takes the addresses, and the secret opens nothing
    return pairing() ? phone::linkText({m_port, m_identity->hash(), m_secret, addresses()}) : QString();
}

QString PhoneLink::candidate() const
{
    return m_candidate ? m_candidate->name : QString();
}

void PhoneLink::wrongTry(Peer *p)
{
    farewell(p, u"not-paired"_s);
    if (++m_tries >= limits().pairTries)
        stopPairing();
}

void PhoneLink::pairStep(Peer *p, const QString &name, const QJsonObject &fields)
{
    if (!pairing() || m_identity->paired())
        return farewell(p, u"not-paired"_s);
    if (name == u"pair.qr") {
        const auto got = phone::data64(fields[u"proof"].toString(), 32);
        if (!got || !phone::same(*got, phone::proof(m_secret, "phone", m_identity->hash(), p->hash)))
            return wrongTry(p);
        const QString mine = phone::text64(phone::proof(m_secret, "pc", m_identity->hash(), p->hash));
        if (!m_identity->pair(p->hash, p->name))
            return farewell(p, u"off"_s);
        stopPairing();             // the secret is used up
        tell(p, u"pair.done"_s, {{u"proof"_s, mine}});
        makeKnown(p);
        Q_EMIT paired();
        return;
    }
    if (name == u"pair.start") {
        if (m_candidate)
            return farewell(p, u"busy"_s);
        if (++m_tries > limits().pairTries)
            return stopPairing();
        m_candidate = p;
        m_noncePc = phone::random(32);
        p->patience.start(m_until.remainingTime() + 1000);
        tell(p, u"pair.commit"_s, {{u"commit"_s, phone::text64(phone::commitment(m_noncePc, m_identity->hash(), p->hash))}});
        return;
    }
    if (p != m_candidate)
        return farewell(p, u"bad-message"_s);
    if (name == u"pair.nonce" && m_noncePhone.isEmpty()) {
        const auto theirs = phone::data64(fields[u"nonce"].toString(), 32);
        if (!theirs)
            return farewell(p, u"bad-message"_s);
        m_noncePhone = *theirs;
        m_code = phone::code(m_identity->hash(), p->hash, m_noncePc, m_noncePhone);
        tell(p, u"pair.reveal"_s, {{u"nonce"_s, phone::text64(m_noncePc)}});
        Q_EMIT changed();
    } else if (name == u"pair.ok" && !m_code.isEmpty()) {
        m_theirs = true;
        settleCode();
    } else {                       // pair.no, or something out of turn
        farewell(p, u"not-paired"_s);
    }
}

void PhoneLink::answerCode(const QString &code, bool same)
{
    if (!m_candidate || m_code.isEmpty() || code != m_code)
        return;
    if (!same) {
        stopPairing();
        return;
    }
    m_mine = true;
    Q_EMIT changed();
    settleCode();
}

void PhoneLink::settleCode()
{
    if (!m_mine || !m_theirs || !m_candidate)
        return;
    Peer *p = std::exchange(m_candidate, nullptr);
    const bool saved = m_identity->pair(p->hash, p->name);
    stopPairing();
    if (!saved)
        return farewell(p, u"off"_s);
    tell(p, u"pair.ok"_s);
    makeKnown(p);
    Q_EMIT paired();
}

bool PhoneLink::unpair()
{
    if (m_phone)
        tell(m_phone, u"unpair"_s);
    const bool saved = m_identity->unpair();
    hangUp(u"not-paired"_s);
    Q_EMIT unpaired(saved);
    Q_EMIT changed();
    return saved;
}

void PhoneLink::hangUp(const QString &why)
{
    if (Peer *p = std::exchange(m_phone, nullptr)) {
        p->known = false;
        m_pulse.stop();
        farewell(p, why);
        Q_EMIT left();
        Q_EMIT changed();
    }
}

// ---------------------------------------------------------------- talking
bool PhoneLink::say(const QString &name, QJsonObject fields)
{
    return m_phone && tell(m_phone, name, std::move(fields));
}

bool PhoneLink::roomForData() const
{
    return m_phone && m_phone->socket->bytesToWrite() + m_phone->socket->encryptedBytesToWrite() < 2 * limits().fileChunk;
}

void PhoneLink::sendData(const QByteArray &frame)
{
    if (m_phone)
        m_phone->socket->write(frame);
}

void PhoneLink::refuse()
{
    if (m_phone)
        farewell(m_phone, u"bad-message"_s);
}

bool PhoneLink::tell(Peer *p, const QString &name, QJsonObject fields)
{
    if (p->leaving || p->socket->bytesToWrite() > limits().frame)   // it doesn't read: that much is enough to keep for it
        return false;
    fields[u"t"_s] = name;
    const QByteArray json = QJsonDocument(fields).toJson(QJsonDocument::Compact);
    return json.size() < limits().frame && p->socket->write(phone::frame(json)) > 0;
}

void PhoneLink::forgetCode()
{
    m_candidate = nullptr;
    m_code.clear();
    m_noncePc.clear();
    m_noncePhone.clear();
    m_mine = m_theirs = false;
}

// Says why and hangs up a moment later: closing with something unread throws the last words away
void PhoneLink::farewell(Peer *p, const QString &why)
{
    if (p->leaving)
        return;
    tell(p, u"bye"_s, {{u"why"_s, why}});
    p->leaving = true;
    p->buffer.clear();
    if (p == m_candidate) {
        forgetCode();
        Q_EMIT changed();
    }
    if (p == m_phone) {
        m_phone = nullptr;
        p->known = false;
        m_pulse.stop();
        Q_EMIT left();
        Q_EMIT changed();
    }
    p->patience.start(1000);
}

void PhoneLink::drop(Peer *p)
{
    if (!m_peers.removeOne(p))
        return;
    p->patience.stop();
    p->socket->disconnect(this);
    p->socket->abort();
    p->socket->deleteLater();
    const bool phone = p == m_phone, candidate = p == m_candidate;
    if (phone) {
        m_phone = nullptr;
        m_pulse.stop();
    }
    if (candidate)
        forgetCode();
    p->patience.disconnect(this);
    m_dropped << p;   // it may be the one being read
    QTimer::singleShot(0, this, [this, p] { m_dropped.removeOne(p); delete p; });
    if (phone)
        Q_EMIT left();
    if (phone || candidate)
        Q_EMIT changed();
}
