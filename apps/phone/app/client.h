#pragma once
#include <QJsonObject>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// shelf-phone-link for QML (org.shelf.Phone1, docs/phone.md), and the switch that lets it run at all
class PhoneClient : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Phone)
    QML_SINGLETON
    Q_PROPERTY(bool on READ on NOTIFY changed)             // Phone is switched on
    Q_PROPERTY(bool running READ running NOTIFY changed)   // the service answers
    Q_PROPERTY(bool failed READ failed NOTIFY changed)     // switched on, and still no service
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)        // PhoneService::State()
    Q_PROPERTY(QStringList able READ able NOTIFY changed)   // what the phone can do and is switched on here; empty while it is away
    Q_PROPERTY(QVariantMap pairing READ pairing NOTIFY pairingChanged)   // {seconds, link, code, candidate, accepted}
    Q_PROPERTY(bool denied READ denied NOTIFY changed)     // the service doesn't take this program for Shelf's own (PhoneService::only)
    Q_PROPERTY(QString firewall READ firewall NOTIFY changed)          // "ufw" or "firewalld" when one is on, and then
    Q_PROPERTY(QString firewallCommand READ firewallCommand NOTIFY changed)   // what lets the phone through
    Q_PROPERTY(QVariantList transfers READ transfers NOTIFY transfersChanged)
public:
    explicit PhoneClient(QObject *parent);   // no default: QML would make its own instead of calling create()
    static PhoneClient *create(QQmlEngine *, QJSEngine *);
    static PhoneClient *instance();

    bool on() const { return m_on; }
    bool running() const { return m_running; }
    bool failed() const { return m_failed; }
    QVariantMap state() const { return m_state; }
    bool denied() const { return m_denied; }
    QString firewall() const { return m_firewall; }
    QString firewallCommand() const { return m_firewallCommand; }
    Q_INVOKABLE static void copy(const QString &text);
    QVariantMap pairing() const { return m_pairing; }
    QVariantList transfers() const { return m_transfers; }

    Q_INVOKABLE void turn(bool on);
    bool can(const QString &what) const;
    QStringList able() const;
    Q_INVOKABLE void startPairing() { call(QStringLiteral("StartPairing")); }
    Q_INVOKABLE void stopPairing() { call(QStringLiteral("StopPairing")); }
    Q_INVOKABLE void answerCode(const QString &code, bool same) { call(QStringLiteral("AnswerCode"), {code, same}); }
    Q_INVOKABLE void unpair() { call(QStringLiteral("Unpair")); }
    Q_INVOKABLE void setFeature(const QString &feature, bool on) { call(QStringLiteral("SetFeature"), {feature, on}); }
    Q_INVOKABLE void ring(bool on) { call(QStringLiteral("Ring"), {on}); }
    Q_INVOKABLE void answerFiles(uint id, bool yes) { call(QStringLiteral("AnswerFiles"), {id, yes}); }
    Q_INVOKABLE void stopFiles(uint id) { call(QStringLiteral("StopFiles"), {id}); }
    Q_INVOKABLE void send(const QList<QUrl> &urls);        // files as files, a web address as a page
    Q_INVOKABLE void sendDropped(const QList<QUrl> &urls, const QString &own);   // apps/common/fileurls.h
    Q_INVOKABLE void openMessages();
    Q_INVOKABLE void openPhone();
    Q_INVOKABLE void openScreen();
    Q_INVOKABLE void openCamera();
    Q_INVOKABLE void scan();
    Q_INVOKABLE static QString size(double bytes);
    // method with arguments; `then` gets the answer and "" or why there is none
    void call(const QString &method, const QVariantList &arguments = {}, std::function<void(const QString &answer, const QString &why)> then = {});

Q_SIGNALS:
    void changed();
    void pairingChanged();
    void transfersChanged();
    void textsChanged(const QString &thread);
    void complained(const QString &what);   // to be shown in the window

private Q_SLOTS:
    void onChanged();
    void onPairing();
    void onTransfers();

private:
    void start();
    bool m_on = false, m_running = false, m_failed = false, m_denied = false;
    QString m_firewall, m_firewallCommand;
    QVariantMap m_state, m_pairing;
    QVariantList m_transfers;
    QTimer m_tick, m_patience;
};
