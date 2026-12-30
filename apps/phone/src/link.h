#pragma once
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSslSocket>
#include <QTcpServer>
#include <QTimer>

#include "identity.h"

// The PC's end of the line (docs/phone.md): listens on the home network's addresses, lets strangers in only while pairing is
// open, and hands on what the paired phone says once it is checked. Nothing a phone says is ever written to the log.
class PhoneLink : public QObject
{
    Q_OBJECT
public:
    PhoneLink(Identity *identity, QObject *parent);
    ~PhoneLink() override;

    void open();                      // from here on there is an open port
    QStringList addresses() const;    // where it listens
    int port() const { return m_port; }
    QString trouble() const { return m_trouble; }   // "port": something else has it; "network": no home network

    bool connected() const { return m_phone; }
    bool say(const QString &name, QJsonObject fields = {});   // to the phone; false without one

    // Pairing: open for two minutes. With a phone already paired the link only tells it the new address.
    void startPairing();
    void stopPairing();
    bool pairing() const { return m_until.isActive(); }
    int pairingSeconds() const { return int(m_until.remainingTime() / 1000); }
    QString linkText() const;
    QString code() const { return m_code; }              // six digits to compare; empty: none asked
    bool codeAccepted() const { return m_mine; }         // here; now the phone's turn
    QString candidate() const;                           // the name it gives itself
    void answerCode(bool same);
    void unpair();
    void hangUp(const QString &why);                     // "off"

Q_SIGNALS:
    void changed();                   // addresses, pairing, connected
    void paired();
    void unpaired();
    void arrived();                   // the phone is there
    void left();
    void heard(const QString &name, const QJsonObject &fields);

private:
    struct Peer;
    class Door;
    void lookAtNetwork();
    void welcome(qintptr descriptor);
    void read(Peer *p);
    void handle(Peer *p, const QString &name, const QJsonObject &fields);
    void pairStep(Peer *p, const QString &name, const QJsonObject &fields);
    void wrongTry(Peer *p);
    void greet(Peer *p, bool known);
    void makeKnown(Peer *p);
    void settleCode();
    void tell(Peer *p, const QString &name, QJsonObject fields = {});
    void farewell(Peer *p, const QString &why);
    void drop(Peer *p);

    Identity *m_identity;
    QList<Door *> m_doors;
    QList<Peer *> m_peers;
    Peer *m_phone = nullptr;
    int m_port = 0;
    QString m_trouble;
    QTimer m_settle, m_pulse, m_until;

    QByteArray m_secret, m_noncePc, m_noncePhone;
    Peer *m_candidate = nullptr;
    QString m_code;
    int m_tries = 0;
    bool m_mine = false, m_theirs = false;
};
