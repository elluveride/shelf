#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

#include <functional>

class QDBusMessage;

// "Switch User" (IDEA.md 9): this session is locked and stays open, and the login window comes up for somebody else. SDDM has no
// way to start with a certain user, so every way there leads to its list of users.
//
// The order is the point: nothing is switched before KWin says the screen is locked. Whoever sits down at the login window
// could otherwise come back to an open desktop with Ctrl+Alt+F-keys. When the lock doesn't come, the switch is off.
// SDDM opens another login window with every SwitchToGreeter, so one that is still open is brought back through logind instead.
class UserSwitch : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // a second person can log in here, and SDDM runs: only then is it offered anywhere
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QVariantList users READ users NOTIFY usersChanged)   // [{login, name, current}] for the menu bar's list
public:
    explicit UserSwitch(QObject *parent) : UserSwitch(QStringLiteral("/etc/passwd"), parent) {}
    UserSwitch(const QString &passwdFile, QObject *parent);   // tests
    static UserSwitch *instance();
    static UserSwitch *create(QQmlEngine *, QJSEngine *);

    static QVariantList people(const QByteArray &passwd, uint current);   // whom SDDM lists: 1000 <= uid < 60000 with a login shell

    bool available() const { return m_users.size() > 1 && m_seat; }
    QVariantList users() const { return m_users; }
    bool busy() const { return m_step != Idle; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void refresh();   // before a menu or panel shows it: reads /etc/passwd, asks for SDDM in the background
    Q_INVOKABLE void start();

    int lockMs = 10000, answerMs = 5000;   // tests

Q_SIGNALS:
    void availableChanged();
    void usersChanged();
    void busyChanged();
    void failed(const QString &problem);
    void switched();   // SDDM or logind took it

private Q_SLOTS:
    void lockChanged(bool locked);

private:
    enum Step { Idle, Locking, Switching };
    void setStep(Step s);
    void fail(const QString &problem);
    void askLocked();
    void findGreeter();
    void openGreeter();
    void call(bool system, const QString &service, const QString &path, const QString &interface, const QString &method,
              const QVariantList &args, int timeout, std::function<void(const QDBusMessage &)> done);

    QString m_passwd, m_seatPath, m_problem;
    QVariantList m_users;
    int m_run = 0;
    bool m_seat = false, m_listening = false;
    Step m_step = Idle;
    QTimer m_lockLimit;
};
