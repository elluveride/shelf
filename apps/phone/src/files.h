#pragma once
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>

class PhoneLink;
class Notes;

// Files both ways (docs/phone.md, Files). What comes in is a stranger's: nothing before the person here said yes, a name made safe, a hidden
// unfinished file until the hash fits, never over an existing one, never executable, marked as coming from the phone, never opened.
class Files : public QObject
{
    Q_OBJECT
public:
    Files(PhoneLink *link, Notes *notes, const QString &folder = {}, QObject *parent = nullptr);
    ~Files() override;

    void setPhone(const QString &name) { m_phone = name; }
    bool hear(const QString &name, const QJsonObject &fields);   // false: that can't be, hang up
    bool data(const QByteArray &payload);
    void arrived();          // the phone is there: go on with what broke off
    void left();
    void clear();            // everything ends, nothing stays

    QString send(const QStringList &paths);   // "" or why not: gone, none, folder, unreadable, many, busy
    bool answer(quint32 id, bool yes);
    void stop(quint32 id);
    void expectScan() { m_scanAsked.start(); }
    QJsonArray list() const;   // [{id, out, names, count, done, total, state: asking|waiting|moving|paused}]

Q_SIGNALS:
    void changed();

private:
    struct Item { QString name, path; qint64 size = 0; int fd = -1; qint64 stamp = 0; };
    struct Moving {
        bool out = false, agreed = false, scan = false, paused = false, ended = false;   // ended: the last file.end is out
        QList<Item> items;
        int file = 0;
        qint64 at = 0, told = 0, before = 0, total = 0;   // told: confirmed; before: of the files that are through
        qint64 hashed = 0;
        QCryptographicHash *hash = nullptr;
        int fd = -1;             // in: the unfinished file
        QByteArray part;
        qint64 until = 0;        // what it waits for has to come by then
        QStringList kept;
    };
    void offered(const QJsonObject &fields);
    bool open(Moving &m);        // the unfinished file for the next one
    bool keep(Moving &m);        // give it its name
    void over(quint32 id, const QString &why, bool tell);
    void release(Moving &m);
    void pump();
    void look();
    void touched();
    QString folder() const;
    static QString size(qint64 bytes);

    PhoneLink *m_link;
    Notes *m_notes;
    QString m_folder, m_phone;
    QMap<quint32, Moving> m_moving;
    QMap<quint32, QPair<int, qint64>> m_finished;   // in: only the last word may have got lost
    QTimer m_clock, m_news;
    QElapsedTimer m_time, m_scanAsked;
    qint64 m_stray = 0;
};
