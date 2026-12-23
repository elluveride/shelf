#include "passwdserver.h"

#include "netrequest.h"
#include "secretstore.h"

#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
const QString kHideUser = u"hide-username-line"_s;   // KIO's AUTHINFO_EXTRAFIELD_HIDE_USERNAME_INPUT
}

ShelfPasswdServer::ShelfPasswdServer(SecretStore *keychain, QObject *parent)
    : QObject(parent)
    , m_keychain(keychain)
{
    KIO::AuthInfo::registerMetaTypes();
}

bool ShelfPasswdServer::start(const QDBusConnection &bus)
{
    QDBusConnection b(bus);
    if (!b.registerObject(QString::fromLatin1(kObjectPath), this,
                          QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals))
        return false;
    // Queue: if KDE's kiod6 module already owns the name (activated before this agent started), wait behind it
    const auto r = b.interface()->registerService(QString::fromLatin1(kServiceName),
                                                  QDBusConnectionInterface::QueueService,
                                                  QDBusConnectionInterface::AllowReplacement);
    return r.isValid() && r.value() != QDBusConnectionInterface::ServiceNotRegistered;
}

QString ShelfPasswdServer::cacheKey(const KIO::AuthInfo &info)
{
    QString key = info.url.scheme() + u'-';
    if (!info.url.userName().isEmpty())
        key += info.url.userName() + u'@';
    key += info.url.host();
    if (info.url.port() > 0)
        key += u':' + QString::number(info.url.port());
    return key;
}

QString ShelfPasswdServer::serverLabel(const QUrl &url)
{
    if (url.host().isEmpty())
        return url.toDisplayString(QUrl::RemoveUserInfo);
    return url.port() > 0 ? url.host() + u':' + QString::number(url.port()) : url.host();
}

const ShelfPasswdServer::Entry *ShelfPasswdServer::find(const KIO::AuthInfo &info) const
{
    const QString key = cacheKey(info);
    for (const Entry &e : m_cache) {
        if (e.key != key)
            continue;
        if (!info.realmValue.isEmpty() && !e.realm.isEmpty() && e.realm != info.realmValue)
            continue;
        if (!info.username.isEmpty() && e.user != info.username)
            continue;
        return &e;
    }
    return nullptr;
}

void ShelfPasswdServer::remember(const KIO::AuthInfo &info, bool keep)
{
    const QString key = cacheKey(info);
    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [&](const Entry &e) {
                      return e.key == key && e.user == info.username && e.realm == info.realmValue;
                  }),
                  m_cache.end());
    m_cache.prepend({key, info.realmValue, info.username, info.password, ++m_seq, keep});
    if (keep && m_keychain)
        m_keychain->store(SecretStore::attributesFor(info.url.scheme(), info.url.host(), info.url.port(), info.username),
                          tr("%1 (%2)").arg(serverLabel(info.url), info.username), info.password.toUtf8());
}

qlonglong ShelfPasswdServer::checkAuthInfoAsync(const KIO::AuthInfo &info, qlonglong, qlonglong)
{
    const qlonglong id = m_nextId++;
    KIO::AuthInfo out = info;
    out.setModified(false);
    if (const Entry *e = find(info)) {
        out.username = e->user;
        out.password = e->password;
        out.keepPassword = e->keep;
        out.setModified(true);
    } else if (m_keychain) {
        const auto attrs = SecretStore::attributesFor(info.url.scheme(), info.url.host(), info.url.port(), info.username);
        if (const auto found = m_keychain->lookup(attrs)) {
            out.username = found->user;
            out.password = QString::fromUtf8(found->secret);
            out.keepPassword = true;
            out.setModified(true);
            m_cache.prepend({cacheKey(info), info.realmValue, out.username, out.password, ++m_seq, true});
        }
    }
    const qlonglong seq = m_seq;
    // the client learns the id from this call's reply, so the result signal must go out after it
    QTimer::singleShot(0, this, [this, id, seq, out] { Q_EMIT checkAuthInfoAsyncResult(id, seq, out); });
    return id;
}

qlonglong ShelfPasswdServer::queryAuthInfoAsync(const KIO::AuthInfo &info, const QString &errorMessage, qlonglong,
                                                qlonglong seqNr, qlonglong)
{
    const qlonglong id = m_nextId++;
    m_queue.append({id, info, errorMessage, seqNr});
    QTimer::singleShot(0, this, &ShelfPasswdServer::showNext);
    return id;
}

void ShelfPasswdServer::finishQuery(const Query &q, const KIO::AuthInfo &answer)
{
    Q_EMIT queryAuthInfoAsyncResult(q.id, m_seq, answer);
}

void ShelfPasswdServer::showNext()
{
    while (!m_showing && !m_queue.isEmpty()) {
        const Query q = m_queue.first();
        // another request for this server got (new) credentials since this client last asked: use those (KDE's
        // seqNr rule), unless the client says they failed
        if (const Entry *e = find(q.info); e && e->seq > q.seqNr && q.error.isEmpty()) {
            m_queue.removeFirst();
            KIO::AuthInfo out = q.info;
            out.username = e->user;
            out.password = e->password;
            out.keepPassword = e->keep;
            out.setModified(true);
            finishQuery(q, out);
            continue;
        }
        const bool hideUser = q.info.getExtraField(kHideUser).toBool();
        NetRequest *req = NetRequest::server(serverLabel(q.info.url), q.info.username,
                                             q.info.readOnly || hideUser, m_keychain && m_keychain->available(),
                                             q.error, this);
        m_showing = req;
        const qlonglong id = q.id;
        auto take = [this, id]() -> std::optional<Query> {
            for (qsizetype i = 0; i < m_queue.size(); ++i)
                if (m_queue[i].id == id)
                    return m_queue.takeAt(i);
            return std::nullopt;
        };
        connect(req, &NetRequest::accepted, this, [this, take](const QString &user, const QString &password, bool keep) {
            const auto q2 = take();
            if (!q2)
                return;
            KIO::AuthInfo out = q2->info;
            out.username = user;
            out.password = password;
            out.keepPassword = keep;
            out.setModified(true);
            remember(out, keep);
            finishQuery(*q2, out);
        });
        connect(req, &NetRequest::rejected, this, [this, take] {
            const auto q2 = take();
            if (!q2)
                return;
            KIO::AuthInfo out = q2->info;
            out.setModified(false);
            finishQuery(*q2, out);
        });
        connect(req, &NetRequest::closed, this, [this, req] {
            req->deleteLater();
            m_showing = nullptr;
            QTimer::singleShot(0, this, &ShelfPasswdServer::showNext);
        });
        if (onRequest)
            onRequest(req);
        else
            req->reject();
    }
}

void ShelfPasswdServer::addAuthInfo(const KIO::AuthInfo &info, qlonglong)
{
    remember(info, info.keepPassword);
}

void ShelfPasswdServer::removeAuthInfo(const QString &host, const QString &protocol, const QString &user)
{
    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [&](const Entry &e) {
                      return e.key.startsWith(protocol + u'-') && (e.key.endsWith(u'@' + host) || e.key.contains(u'@' + host + u':')
                                                                   || e.key == protocol + u'-' + host
                                                                   || e.key.startsWith(protocol + u'-' + host + u':'))
                             && (user.isEmpty() || e.user == user);
                  }),
                  m_cache.end());
    if (m_keychain)
        m_keychain->remove(SecretStore::attributesFor(protocol, host, 0, user));
}
