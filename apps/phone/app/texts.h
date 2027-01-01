#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

// The phone's conversations for the Messages window. They live in this process's memory while it is open, and nowhere else.
class Texts : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList threads READ threads NOTIFY threadsChanged)   // {id, title, initials, text, time, unread, group, address, known}
    Q_PROPERTY(bool more READ more NOTIFY threadsChanged)
    Q_PROPERTY(QString current READ current WRITE open NOTIFY currentChanged)
    Q_PROPERTY(QVariantMap thread READ thread NOTIFY currentChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)   // {id, out, text, when, from, extras, state: ""|sending|failed, why, day, tail}
    Q_PROPERTY(bool older READ older NOTIFY messagesChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY threadsChanged)
    Q_PROPERTY(QString trouble READ trouble NOTIFY threadsChanged)   // why there is no list
public:
    explicit Texts(QObject *parent = nullptr);

    QVariantList threads() const { return m_threads; }
    bool more() const { return m_more; }
    QString current() const { return m_current; }
    QVariantMap thread() const;
    QVariantList messages() const { return m_shown; }
    bool older() const { return m_older; }
    bool loading() const { return m_loading; }
    QString trouble() const { return m_trouble; }

    Q_INVOKABLE void open(const QString &thread);
    Q_INVOKABLE void loadOlder();
    Q_INVOKABLE void loadMore();   // conversations
    Q_INVOKABLE void send(const QString &text);              // into the open conversation
    Q_INVOKABLE bool begin(const QString &to, const QString &text);   // to a number; false: that is none
    Q_INVOKABLE void again(const QString &id);               // one that failed
    Q_INVOKABLE void drop(const QString &id);
    Q_INVOKABLE static int parts(const QString &text);
    Q_INVOKABLE static bool isNumber(const QString &text);
    static QString initials(const QString &name);

Q_SIGNALS:
    void threadsChanged();
    void currentChanged();
    void messagesChanged();

private:
    struct Mine { QString id, to, thread, text, why; qint64 when = 0; bool failed = false; };
    void reload();
    void loadThreads();
    void loadMessages(qint64 before);
    void dispatch(const Mine &m);
    void show();

    QVariantList m_threads, m_shown;
    QHash<QString, QJsonArray> m_messages;   // of the open conversation only
    QList<Mine> m_mine;      // on their way, or failed
    QString m_current, m_trouble, m_awaited;
    QTimer m_soon;
    int m_count = 50, m_turn = 0;
    bool m_more = false, m_older = false, m_loading = false, m_fetching = false;
};
