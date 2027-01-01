#pragma once
#include <QDBusContext>
#include <QDBusMessage>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSettings>

#include "identity.h"
#include "link.h"
#include "notes.h"

// org.shelf.Phone1 on /Phone: the phone for the apps Phone and Messages, the shell and Finder. What holds something of the phone's or makes
// it do something is answered only to the program it is for (only()), goes to that one alone and never into a signal: signals reach
// every program on the bus, so they only say that there is something new. Lists are JSON, for both ends are Shelf's.
class PhoneService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Phone1")
public:
    explicit PhoneService(QObject *parent = nullptr);
    bool start();   // false: no key could be made or read
    static QStringList features();

public Q_SLOTS:
    Q_SCRIPTABLE QString State();     // {paired, connected, name, battery, charging, android, can, on, trouble, listening, pairing}
    Q_SCRIPTABLE QString Pairing();   // {seconds, link, code, candidate, accepted}
    Q_SCRIPTABLE void StartPairing();
    Q_SCRIPTABLE void StopPairing();
    Q_SCRIPTABLE void AnswerCode(const QString &code, bool same);
    Q_SCRIPTABLE void Unpair();
    Q_SCRIPTABLE void SetFeature(const QString &feature, bool on);
    Q_SCRIPTABLE void Quit();
    Q_SCRIPTABLE QString Threads(int count);
    Q_SCRIPTABLE QString Messages(const QString &thread, qlonglong before, int count);
    Q_SCRIPTABLE QString SendText(const QString &id, const QString &to, const QString &text);

Q_SIGNALS:
    Q_SCRIPTABLE void Changed();
    Q_SCRIPTABLE void PairingChanged();
    Q_SCRIPTABLE void TextsChanged(const QString &thread);   // "" = anything may have

private:
    struct Waiting { QDBusMessage call; QString answer, key; qint64 until = 0; };
    bool only(std::initializer_list<const char *> names);
    bool on(const QString &feature) const;
    bool can(const QString &what) const { return m_can.contains(what); }
    QString fail(const QString &why);
    // a question to the phone whose answer is a message of the kind `answer`; the caller gets it, or why there is none
    QString ask(const QString &name, QJsonObject fields, const QString &answer, const QString &key = {});
    void answered(const QJsonObject &fields, const QString &kind);
    void expire(bool all);
    void heard(const QString &name, const QJsonObject &fields);
    void forget();

    Identity m_identity;
    PhoneLink m_link;
    Notes m_notes;
    QSettings m_settings;
    QHash<int, Waiting> m_waiting;
    QTimer m_expiry, m_away;
    QElapsedTimer m_time;
    int m_re = 0;
    QStringList m_can;
    int m_battery = -1, m_android = 0;
    bool m_charging = false;
};
