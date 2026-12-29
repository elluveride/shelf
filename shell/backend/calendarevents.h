#pragma once
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QVector>

// What is on next, for the Calendar widget. Jarvis' daemon keeps the calendar and replaces one small file on every change
// (agent/shelf_agent/events.py, upcoming.json); this watches the file's folder. The daemon is never asked, so a widget
// doesn't start it, and nothing polls: the list is looked at again when the file or the minute changes.
// The texts in the file can come from anywhere: they are shown as plain text only.
class CalendarEvents : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The next events that aren't over, soonest first: [{key, title, place, day, today, time}]. `day` is the heading ("Today",
    // "Tomorrow", "Friday"), `time` "3:00 – 4:00 PM" or "all-day".
    Q_PROPERTY(QVariantList coming READ coming NOTIFY changed)
    Q_PROPERTY(bool clock24h READ clock24h WRITE setClock24h NOTIFY changed)

public:
    static constexpr int Days = 7;        // today and the six after it
    static constexpr int Shown = 12;
    static constexpr qint64 MaxBytes = 4 * 1024 * 1024;

    static CalendarEvents *create(QQmlEngine *engine, QJSEngine *);
    explicit CalendarEvents(const QString &file, QObject *parent = nullptr);

    QVariantList coming() const { return m_coming; }
    bool clock24h() const { return m_clock24h; }
    void setClock24h(bool on);
    void setNow(const QDateTime &now);
    // the event's page in the Jarvis app
    Q_INVOKABLE void open(const QString &key);

Q_SIGNALS:
    void changed();

private:
    struct Event {
        QString key, title, place;
        QDateTime start, end;   // an all-day one: midnight to midnight here, wherever "here" is now
        bool allDay = false;
    };
    void read();
    void update();
    QString times(const Event &e, const QDate &day) const;
    QString m_file;
    QFileSystemWatcher m_watch;
    QVector<Event> m_events;
    QVariantList m_coming;
    QDateTime m_now;
    bool m_clock24h = false;
};
