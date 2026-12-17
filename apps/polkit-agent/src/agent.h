#pragma once
#include <PolkitQt1/Agent/Listener>
#include <PolkitQt1/Agent/Session>
#include <PolkitQt1/Identity>
#include <QObject>
#include <QPointer>
#include <QVariantList>

// Exit status meaning "this agent can't show its dialog": the unit doesn't restart on it but goes straight to
// its OnFailure= fallback (KDE's agent). See session/systemd/shelf-polkit-agent.service.
inline constexpr int kExitCantShowDialog = 3;

// One authentication request as the QML dialog sees it (qml/AuthDialog.qml). The polkit side (Listener) feeds it;
// --demo feeds it without polkit.
class AuthRequest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString message READ message CONSTANT)          // polkit's message ("Authentication is required to ...")
    Q_PROPERTY(QString iconName READ iconName CONSTANT)
    Q_PROPERTY(QString actionId READ actionId CONSTANT)
    Q_PROPERTY(QString appName READ appName CONSTANT)          // the asking program, from details/action id
    Q_PROPERTY(QVariantList identities READ identities CONSTANT)   // [{ id, name }]
    Q_PROPERTY(int identity READ identity WRITE setIdentity NOTIFY identityChanged)
    Q_PROPERTY(QString prompt READ prompt NOTIFY promptChanged)    // PAM's question ("Password: ")
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)       // "" | last failure
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
public:
    AuthRequest(const QString &actionId, const QString &message, const QString &iconName, const QString &appName,
                const QVariantList &identities, QObject *parent = nullptr);
    QString message() const { return m_message; }
    QString iconName() const { return m_icon; }
    QString actionId() const { return m_action; }
    QString appName() const { return m_app; }
    QVariantList identities() const { return m_identities; }
    int identity() const { return m_identity; }
    void setIdentity(int i);
    QString prompt() const { return m_prompt; }
    QString error() const { return m_error; }
    bool busy() const { return m_busy; }

    void setPrompt(const QString &p);
    void setError(const QString &e);
    void setBusy(bool b);

    Q_INVOKABLE void submit(const QString &secret);
    Q_INVOKABLE void cancel();

    // "Authentication is required to run X as the super user" etc. -> the macOS-like heading/body (tests)
    static QString headingFor(const QString &appName);

Q_SIGNALS:
    void identityChanged();
    void promptChanged();
    void errorChanged();
    void busyChanged();
    void submitted(const QString &secret);
    void cancelled();
    void failed();      // wrong password: the dialog shakes
    void finished();    // close the dialog

private:
    QString m_action, m_message, m_icon, m_app;
    QVariantList m_identities;
    int m_identity = 0;
    QString m_prompt;
    QString m_error;
    bool m_busy = false;
};

class QQmlApplicationEngine;

// The polkit authentication agent for Shelf sessions (replaces polkit-kde-authentication-agent-1 there).
class ShelfPolkitListener : public PolkitQt1::Agent::Listener
{
    Q_OBJECT
public:
    explicit ShelfPolkitListener(QQmlApplicationEngine *engine, QObject *parent = nullptr);

public Q_SLOTS:
    void initiateAuthentication(const QString &actionId, const QString &message, const QString &iconName,
                                const PolkitQt1::Details &details, const QString &cookie,
                                const PolkitQt1::Identity::List &identities,
                                PolkitQt1::Agent::AsyncResult *result) override;
    bool initiateAuthenticationFinish() override;
    void cancelAuthentication() override;

private:
    void startSession();
    void finish();
    void dropSession();
    QQmlApplicationEngine *m_engine;
    QPointer<AuthRequest> m_request;
    QPointer<QObject> m_window;
    QPointer<PolkitQt1::Agent::Session> m_session;
    PolkitQt1::Identity::List m_identities;
    QString m_cookie;
    PolkitQt1::Agent::AsyncResult *m_result = nullptr;
    bool m_awaitingResponse = false;   // PAM asked a question nobody has answered yet
    bool m_lastPamMessage = false;     // PAM showed its own error/info since the last submit
    bool m_gained = false;
    QString m_pendingSecret;
};
