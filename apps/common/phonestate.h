#pragma once
#include <QDBusConnection>
#include <QObject>
#include <QVariantMap>

#include <functional>

// How the phone is, for programs that only look (shell, Finder): shelf-phone-link's State() (docs/phone.md), fetched when it says that
// something changed. While Phone is off there is no service, and this costs nothing. Never starts the service.
class PhoneState : public QObject
{
    Q_OBJECT
public:
    explicit PhoneState(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool connected() const { return m_state.value(QStringLiteral("connected")).toBool(); }
    QString name() const { return m_state.value(QStringLiteral("name")).toString(); }
    // the phone can do it, and it is switched on here
    bool able(const QString &what) const;
    // {name, glyph, percent, charging} for the Batteries widget; empty without a connected phone
    QVariantMap battery() const;
    QVariantMap state() const { return m_state; }
    void call(const QString &method, const QVariantList &arguments, std::function<void(const QString &answer, const QString &why)> then = {});

Q_SIGNALS:
    void changed();
    void clipArrived();   // the shell may fetch it with TakeClip

private Q_SLOTS:
    void fetch();

private:
    QDBusConnection m_bus;
    QVariantMap m_state;
    int m_turn = 0;
};
