#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

#include <functional>

// Settings > Users & Groups: the human accounts on this machine from AccountsService (org.freedesktop.Accounts on the
// system bus), falling back to /etc/passwd + /etc/group when the daemon is absent, and SDDM's automatic login user.
// Your own full name and picture can be changed: polkit lets every user do that without a password
// (org.freedesktop.accounts.change-own-user-data). Everything else needs a polkit flow Shelf doesn't have.
class UsersBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Users)
    QML_SINGLETON
    // [{login, name, admin, icon (url or ""), current, uid}] current user first
    Q_PROPERTY(QVariantList users READ users NOTIFY changed)
    Q_PROPERTY(QString autoLoginUser READ autoLoginUser NOTIFY changed)
    Q_PROPERTY(bool canEdit READ canEdit NOTIFY changed)    // the current user's name and picture
    Q_PROPERTY(QString problem READ problem NOTIFY changed)   // why the last change didn't work
    Q_PROPERTY(int revision READ revision NOTIFY changed)     // the picture's file keeps its name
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
    bool canEdit() const { return !m_path.isEmpty(); }
    QString problem() const { return m_problem; }
    int revision() const { return m_revision; }
    Q_INVOKABLE void refresh();
    // "" = fine, else what is wrong with it: the name goes into /etc/passwd
    Q_INVOKABLE static QString nameProblem(const QString &name);
    Q_INVOKABLE void setRealName(const QString &name);
    Q_INVOKABLE QVariantList pictures() const;   // [{name, url}]
    Q_INVOKABLE void setPicture(const QUrl &image);

Q_SIGNALS:
    void changed();

private:
    void change(const QString &method, const QString &value);
    QString m_path, m_problem;   // the current user's AccountsService object
    int m_revision = 0;
    Source m_accounts, m_passwd;
    QStringList m_sddmConfigs;
    uint m_uid;
    QVariantList m_users;
    QString m_autoLogin, m_source;
};
