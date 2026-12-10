#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

#include <functional>

// Settings > Users & Groups (read-only): the human accounts on this machine from AccountsService
// (org.freedesktop.Accounts on the system bus), falling back to /etc/passwd + /etc/group when the daemon is absent,
// and SDDM's automatic login user. Creating users or changing passwords needs a polkit flow Shelf doesn't have.
class UsersBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Users)
    QML_SINGLETON
    // [{login, name, admin, icon (url or ""), current, uid}] current user first
    Q_PROPERTY(QVariantList users READ users NOTIFY changed)
    Q_PROPERTY(QString autoLoginUser READ autoLoginUser NOTIFY changed)
    Q_PROPERTY(QString source READ source NOTIFY changed)   // "accountsservice" | "passwd"

public:
    using Source = std::function<QVariantList()>;
    explicit UsersBackend(QObject *parent = nullptr);
    UsersBackend(Source accounts, Source passwd, QStringList sddmConfigs, uint currentUid, QObject *parent);   // tests
    static UsersBackend *create(QQmlEngine *, QJSEngine *);

    // /etc/passwd + /etc/group -> users with 1000 <= uid < 60000 and a login shell; admin = in wheel/sudo/admin
    static QVariantList parsePasswd(const QString &passwd, const QString &group);
    // [Autologin] User= across sddm.conf.d fragments (later files win; empty = off)
    static QString parseSddmAutologin(const QStringList &texts);

    QVariantList users() const { return m_users; }
    QString autoLoginUser() const { return m_autoLogin; }
    QString source() const { return m_source; }
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    Source m_accounts, m_passwd;
    QStringList m_sddmConfigs;
    uint m_uid;
    QVariantList m_users;
    QString m_autoLogin, m_source;
};
