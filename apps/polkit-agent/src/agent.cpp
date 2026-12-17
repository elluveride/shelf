#include "agent.h"

#include <PolkitQt1/Details>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <pwd.h>
#include <unistd.h>

#include "windowshadow.h"

Q_LOGGING_CATEGORY(lcAgent, "shelf.polkit", QtInfoMsg)

using namespace Qt::StringLiterals;

AuthRequest::AuthRequest(const QString &actionId, const QString &message, const QString &iconName,
                         const QString &appName, const QVariantList &identities, QObject *parent)
    : QObject(parent)
    , m_action(actionId)
    , m_message(message)
    , m_icon(iconName)
    , m_app(appName)
    , m_identities(identities)
{
}

void AuthRequest::setIdentity(int i)
{
    if (i < 0 || i >= m_identities.size() || i == m_identity)
        return;
    m_identity = i;
    Q_EMIT identityChanged();
}

void AuthRequest::setPrompt(const QString &p)
{
    if (p == m_prompt)
        return;
    m_prompt = p;
    Q_EMIT promptChanged();
}

void AuthRequest::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    Q_EMIT errorChanged();
}

void AuthRequest::setBusy(bool b)
{
    if (b == m_busy)
        return;
    m_busy = b;
    Q_EMIT busyChanged();
}

void AuthRequest::submit(const QString &secret)
{
    if (m_busy)
        return;
    setError({});
    setBusy(true);
    Q_EMIT submitted(secret);
}

void AuthRequest::cancel()
{
    Q_EMIT cancelled();
}

QString AuthRequest::headingFor(const QString &appName)
{
    return appName.isEmpty() ? u"Shelf wants to make changes."_s : u"%1 wants to make changes."_s.arg(appName);
}

// ---------------------------------------------------------------- listener
ShelfPolkitListener::ShelfPolkitListener(QQmlApplicationEngine *engine, QObject *parent)
    : PolkitQt1::Agent::Listener(parent)
    , m_engine(engine)
{
}

static QString userName(uid_t uid)
{
    const passwd *pw = getpwuid(uid);
    if (!pw)
        return QString::number(uid);
    QString full = pw->pw_gecos ? QString::fromLocal8Bit(pw->pw_gecos).section(u',', 0, 0) : QString();
    return full.isEmpty() ? QString::fromLocal8Bit(pw->pw_name) : full;
}

// The program asking: pkexec's "program", else a readable name from the action id ("org.freedesktop.udisks2.x"
// -> "udisks2"), else nothing (the heading then says Shelf).
static QString askingProgram(const QString &actionId, const PolkitQt1::Details &details)
{
    const QString program = details.lookup(u"program"_s);
    if (!program.isEmpty())
        return QFileInfo(program).fileName();
    if (actionId.startsWith(u"org.shelf."_s))
        return u"Shelf"_s;
    const QStringList parts = actionId.split(u'.');
    return parts.size() >= 3 ? parts.at(2) : QString();
}

void ShelfPolkitListener::initiateAuthentication(const QString &actionId, const QString &message,
                                                 const QString &iconName, const PolkitQt1::Details &details,
                                                 const QString &cookie, const PolkitQt1::Identity::List &identities,
                                                 PolkitQt1::Agent::AsyncResult *result)
{
    qCInfo(lcAgent) << "authenticate" << actionId << identities.size() << "identities";
    if (m_request) {
        result->setError(u"Another authentication is in progress"_s);
        result->setCompleted();
        return;
    }
    // the logged-in user first (wheel members are usually listed too), then root, then the rest
    const passwd *me = getpwuid(getuid());
    const QString mine = me ? u"unix-user:"_s + QString::fromLocal8Bit(me->pw_name) : QString();
    PolkitQt1::Identity::List ordered;
    for (const auto &id : identities)
        if (id.toString() == mine)
            ordered.append(id);
    for (const auto &id : identities)
        if (id.toString() != mine)
            ordered.append(id);
    m_identities = ordered;
    m_cookie = cookie;
    m_result = result;
    m_gained = false;

    QVariantList ids;
    for (const auto &id : std::as_const(m_identities)) {
        PolkitQt1::Identity copy = id;
        const auto user = copy.toUnixUserIdentity();
        ids.append(QVariantMap{{u"id"_s, id.toString()}, {u"name"_s, user.isValid() ? userName(user.uid()) : id.toString()}});
    }
    m_request = new AuthRequest(actionId, message, iconName, askingProgram(actionId, details), ids, this);
    connect(m_request, &AuthRequest::submitted, this, [this](const QString &secret) {
        if (m_session)
            m_session->setResponse(secret);
        else
            m_pendingSecret = secret;
    });
    connect(m_request, &AuthRequest::identityChanged, this, &ShelfPolkitListener::startSession);
    connect(m_request, &AuthRequest::cancelled, this, [this] {
        if (m_session)
            m_session->cancel();
        finish();
    });

    QQmlComponent component(m_engine, u"ShelfPolkitAgent"_s, u"AuthDialog"_s);
    m_window = component.createWithInitialProperties({{u"request"_s, QVariant::fromValue<QObject *>(m_request)}});
    if (!m_window) {
        qCWarning(lcAgent) << component.errorString();
        finish();
        return;
    }
    if (auto *w = qobject_cast<QQuickWindow *>(m_window)) {
        new ShelfWindowShadow(w);
        w->show();
        w->raise();
        w->requestActivate();
    }
    startSession();
}

void ShelfPolkitListener::startSession()
{
    if (!m_request)
        return;
    if (m_session) {
        m_session->cancel();
        m_session->deleteLater();
    }
    const PolkitQt1::Identity identity = m_identities.value(m_request->identity());
    m_session = new PolkitQt1::Agent::Session(identity, m_cookie, m_result, this);
    connect(m_session, &PolkitQt1::Agent::Session::request, this, [this](const QString &prompt, bool) {
        m_request->setPrompt(prompt);
        m_request->setBusy(false);
        if (!m_pendingSecret.isEmpty())
            m_session->setResponse(std::exchange(m_pendingSecret, {}));
    });
    connect(m_session, &PolkitQt1::Agent::Session::showError, this, [this](const QString &t) { m_request->setError(t); });
    connect(m_session, &PolkitQt1::Agent::Session::showInfo, this, [this](const QString &t) { m_request->setError(t); });
    connect(m_session, &PolkitQt1::Agent::Session::completed, this, [this](bool gained) {
        qCInfo(lcAgent) << "session completed, gained:" << gained;
        if (gained) {
            m_gained = true;
            finish();
            return;
        }
        // wrong password (or PAM refused): shake, and a fresh session for the next try
        m_request->setBusy(false);
        m_request->setError(u"Incorrect password. Try again."_s);
        Q_EMIT m_request->failed();
        QMetaObject::invokeMethod(this, &ShelfPolkitListener::startSession, Qt::QueuedConnection);
    });
    m_session->initiate();
}

void ShelfPolkitListener::finish()
{
    if (m_session) {
        m_session->deleteLater();
        m_session = nullptr;
    }
    if (m_result) {
        m_result->setCompleted();   // gained or not, the request is answered (polkitd checks the outcome itself)
        m_result = nullptr;
    }
    if (m_request) {
        Q_EMIT m_request->finished();
        m_request->deleteLater();
    }
    if (m_window)
        m_window->deleteLater();
    m_pendingSecret.clear();
}

bool ShelfPolkitListener::initiateAuthenticationFinish()
{
    return true;
}

void ShelfPolkitListener::cancelAuthentication()
{
    qCInfo(lcAgent) << "cancelled by polkitd";
    if (m_session)
        m_session->cancel();
    finish();
}
