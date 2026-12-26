#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <functional>

class QDBusMessage;

// Settings > Users & Groups: the human accounts on this machine from AccountsService (org.freedesktop.Accounts on the
// system bus), falling back to /etc/passwd + /etc/group when the daemon is absent, and SDDM's automatic login user.
//
// Your own full name and picture need no password (org.freedesktop.accounts.change-own-user-data). Everything else (a new
// account, passwords, account types, deleting) is decided by polkit, which asks for an administrator's password in Shelf's own
// dialog (apps/polkit-agent); Settings has no rights of its own.
//
// AccountsService itself would delete or demote anybody it is told to (it runs `userdel -f`, also for the user logged in and
// the last administrator). So every such change reads the accounts and logind's users afresh first and goes through refusal();
// what can't be found out counts as a no.
class UsersBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Users)
    QML_SINGLETON
    // [{login, name, admin, icon (url or ""), current, uid, home, loggedIn, noPassword,
    //   deleteRefusal, demoteRefusal, homeRefusal ("" = can be done)}] current user first
    Q_PROPERTY(QVariantList users READ users NOTIFY changed)
    Q_PROPERTY(QString autoLoginUser READ autoLoginUser NOTIFY changed)
    Q_PROPERTY(bool canEdit READ canEdit NOTIFY changed)    // the current user's name and picture
    Q_PROPERTY(bool canManage READ canManage NOTIFY changed)   // AccountsService answers: accounts can be added and changed
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)      // a change is waiting for polkit or the service
    Q_PROPERTY(QString problem READ problem NOTIFY changed)   // why the last change didn't work
    Q_PROPERTY(int revision READ revision NOTIFY changed)     // the picture's file keeps its name
    Q_PROPERTY(QString source READ source NOTIFY changed)   // "accountsservice" | "passwd"

public:
    using Source = std::function<QVariantList()>;
    explicit UsersBackend(QObject *parent);
    UsersBackend(Source accounts, Source passwd, QStringList sddmConfigs, uint currentUid, QObject *parent);   // tests
    static UsersBackend *create(QQmlEngine *, QJSEngine *);

    // /etc/passwd + /etc/group -> users with 1000 <= uid < 60000 and a login shell; admin = in wheel/sudo/admin
    static QVariantList parsePasswd(const QString &passwd, const QString &group);
    // [Autologin] User= across sddm.conf.d fragments (later files win; empty = off)
    static QString parseSddmAutologin(const QStringList &texts);

    enum Change { Delete, DeleteWithHome, Demote };
    // Why `change` must not be made to the account `uid`; "" = it may. users: as in `users`; loggedIn: uids logind knows,
    // nullptr = it couldn't be asked.
    static QString refusal(Change change, uint uid, uint me, const QVariantList &users, const QSet<uint> *loggedIn);

    QVariantList users() const { return m_users; }
    QString autoLoginUser() const { return m_autoLogin; }
    QString source() const { return m_source; }
    bool canEdit() const { return !m_path.isEmpty(); }
    bool canManage() const { return m_source == QLatin1String("accountsservice"); }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    int revision() const { return m_revision; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void clearProblem();
    // "" = fine, else what is wrong with it: the name goes into /etc/passwd
    Q_INVOKABLE static QString nameProblem(const QString &name);
    Q_INVOKABLE QString loginProblem(const QString &login) const;   // a new account's name, also its home folder's
    Q_INVOKABLE static QString suggestedLogin(const QString &name);
    Q_INVOKABLE void setRealName(const QString &name);
    Q_INVOKABLE QVariantList pictures() const;   // [{name, url}]
    Q_INVOKABLE void setPicture(const QUrl &image);

    // `password`: a SecretInput. It is wiped before these return, whatever happens; only the hash goes on.
    // Each ends with finished(); `problem` says what went wrong.
    Q_INVOKABLE void addUser(const QString &name, const QString &login, bool admin, QObject *password);
    Q_INVOKABLE void setPassword(const QString &login, QObject *password);
    Q_INVOKABLE void setAdmin(const QString &login, bool admin);
    Q_INVOKABLE void deleteUser(const QString &login, bool removeHome);

    // tests: where home folders are, how long an answer may take, and how long polkit's dialog may stay open
    QString homeBase = QStringLiteral("/home");
    int answerMs = 5000;
    int authorizeMs = 5 * 60 * 1000;

Q_SIGNALS:
    void changed();
    void busyChanged();
    void finished(bool ok, bool partly);   // partly: something was changed all the same (an account without a password)

private Q_SLOTS:
    void refreshSoon() { m_soon.start(); }

private:
    struct Snapshot {
        QVariantList users;
        QSet<uint> loggedIn;
        bool answered = false, sessionsKnown = false;
    };
    void fetch(std::function<void(const Snapshot &)> done);
    void take(QVariantList users, const QSet<uint> *loggedIn);
    void change(const QString &method, const QString &value);
    void begin();
    void end(const QString &problem, bool partly = false);
    void call(const QString &path, const QString &interface, const QString &method, const QVariantList &args,
              std::function<void(const QDBusMessage &)> done, int timeout);
    void changeAccount(const QString &login, std::function<QString(const QVariantMap &user, const Snapshot &)> refuse,
                       const QString &interface, const QString &method, std::function<QVariantList(const QVariantMap &)> args);
    static QString why(const QDBusMessage &reply);

    QString m_path, m_problem;   // the current user's AccountsService object
    int m_revision = 0;
    Source m_accounts, m_passwd;
    QStringList m_sddmConfigs;
    uint m_uid;
    QVariantList m_users;
    QString m_autoLogin, m_source;
    bool m_busy = false;
    int m_fetch = 0;   // the latest refresh
    QTimer m_soon;
};
