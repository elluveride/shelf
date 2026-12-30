#pragma once
#include <KIO/AuthInfo>
#include <QDBusConnection>
#include <QDBusContext>
#include <QList>
#include <QObject>
#include <QPointer>

#include <functional>

class NetRequest;
class SecretStore;

// Shelf's kpasswdserver (M4 "no KDE UI"): KIO workers (smb, sftp, webdav, ftp) ask KPasswdServerClient for logins,
// which calls org.kde.KPasswdServer on the session bus name org.kde.kpasswdserver6, path /modules/kpasswdserver.
// shelf-net-agent owns that name in Shelf sessions and answers with a Golden Gate sheet ("Enter your name and
// password for the server “nas”." Name / Password / Remember this password in my keychain, Cancel / Connect).
// Fail-safe: the name is D-Bus-activatable as KDE's kiod6 module, so whenever this agent isn't running (crash,
// not installed, other desktops) KIO gets KDE's dialog exactly as before.
// Same protocol as KDE's: results go out as checkAuthInfoAsyncResult / queryAuthInfoAsyncResult signals after the
// call returned its request id; logins are cached for the session per protocol+user+host+port(+realm), and
// "Remember" ones go to the Secret Service keychain (SecretStore: only when it is running and unlocked).
class ShelfPasswdServer : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KPasswdServer")
public:
    static constexpr const char *kServiceName = "org.kde.kpasswdserver6";
    static constexpr const char *kObjectPath = "/modules/kpasswdserver";

    // keychain may be null (tests without a Secret Service)
    explicit ShelfPasswdServer(SecretStore *keychain, QObject *parent = nullptr);
    // export on `bus` and take the name (queued behind kiod6 if KDE's already runs)
    bool start(const QDBusConnection &bus);

    // "smb-taylor@nas:445" (KDE's createCacheKey)
    static QString cacheKey(const KIO::AuthInfo &info);
    // the server's name as the sheet shows it: host, or "host:port" for a non-default port
    static QString serverLabel(const QUrl &url);

public Q_SLOTS:
    Q_SCRIPTABLE qlonglong checkAuthInfoAsync(const KIO::AuthInfo &info, qlonglong windowId, qlonglong usertime);
    Q_SCRIPTABLE qlonglong queryAuthInfoAsync(const KIO::AuthInfo &info, const QString &errorMessage,
                                              qlonglong windowId, qlonglong seqNr, qlonglong usertime);
    Q_SCRIPTABLE void addAuthInfo(const KIO::AuthInfo &info, qlonglong windowId);
    Q_SCRIPTABLE void removeAuthInfo(const QString &host, const QString &protocol, const QString &user);

Q_SIGNALS:
    Q_SCRIPTABLE void checkAuthInfoAsyncResult(qlonglong requestId, qlonglong seqNr, const KIO::AuthInfo &info);
    Q_SCRIPTABLE void queryAuthInfoAsyncResult(qlonglong requestId, qlonglong seqNr, const KIO::AuthInfo &info);

public:
    // shows a sheet (a callback, not a signal: every signal of this object is relayed to D-Bus)
    std::function<void(NetRequest *)> onRequest;

private:
    struct Entry {
        QString key, realm, user, password;
        qlonglong seq = 0;
        bool keep = false;
    };
    struct Query {
        qlonglong id;
        KIO::AuthInfo info;
        QString error;
        qlonglong seqNr;
    };
    const Entry *find(const KIO::AuthInfo &info) const;
    void remember(const KIO::AuthInfo &info, bool keep);
    void showNext();
    void finishQuery(const Query &q, const KIO::AuthInfo &answer);

    SecretStore *m_keychain;
    QList<Entry> m_cache;
    QList<Query> m_queue;   // one sheet at a time; the rest wait (and may be answered from the first's result)
    QPointer<NetRequest> m_showing;
    qlonglong m_nextId = 1;
    qlonglong m_seq = 0;
};
