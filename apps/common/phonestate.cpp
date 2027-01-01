#include "phonestate.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

static const QString kService = u"org.shelf.Phone1"_s, kPath = u"/Phone"_s;

PhoneState::PhoneState(QObject *parent, const QDBusConnection &bus)
    : QObject(parent), m_bus(bus)
{
    if (!m_bus.isConnected())
        return;
    m_bus.connect(kService, kPath, kService, u"Changed"_s, this, SLOT(fetch()));
    m_bus.connect(kService, kPath, kService, u"ClipArrived"_s, this, SIGNAL(clipArrived()));
    auto *watch = new QDBusServiceWatcher(kService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &now) {
        if (!now.isEmpty()) {
            fetch();
            return;
        }
        ++m_turn;
        if (!m_state.isEmpty()) {
            m_state.clear();
            Q_EMIT changed();
        }
    });
    fetch();
}

void PhoneState::fetch()
{
    call(u"State"_s, {}, [this, turn = ++m_turn](const QString &answer, const QString &) {
        if (turn != m_turn)
            return;
        const QVariantMap now = QJsonDocument::fromJson(answer.toUtf8()).object().toVariantMap();
        if (now == m_state)
            return;
        m_state = now;
        Q_EMIT changed();
    });
}

bool PhoneState::able(const QString &what) const
{
    return connected() && m_state.value(u"can"_s).toStringList().contains(what) && m_state.value(u"on"_s).toMap().value(what, true).toBool();
}

QVariantMap PhoneState::battery() const
{
    if (!connected() || !m_state.contains(u"battery"_s))
        return {};
    return {{u"name"_s, name()}, {u"glyph"_s, u"iphone"_s}, {u"percent"_s, std::clamp(m_state.value(u"battery"_s).toInt(), 0, 100)}, {u"charging"_s, m_state.value(u"charging"_s).toBool()}, {u"internal"_s, false}};
}

void PhoneState::call(const QString &method, const QVariantList &arguments, std::function<void(const QString &, const QString &)> then)
{
    auto m = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    m.setAutoStartService(false);
    m.setArguments(arguments);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, then] {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        const bool ok = r.type() == QDBusMessage::ReplyMessage;
        if (then)
            then(ok && !r.arguments().isEmpty() ? r.arguments().constFirst().toString() : QString(), ok ? QString() : r.errorName() == u"org.shelf.Phone1.Error" ? r.errorMessage() : u"gone"_s);
    });
}
