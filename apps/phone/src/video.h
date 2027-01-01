#pragma once
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QTimer>

class PhoneLink;

// What the PC checks about pictures before a decoder sees them (VideoIn in tools/dev/fakephone.py)
class PictureIn
{
public:
    struct Picture { bool whole = false; quint32 number = 0; quint8 flags = 0; QByteArray data; };
    void start(quint32 video) { *this = {}; m_video = video; }
    bool data(const QByteArray &payload, Picture *out);   // false: this can't be
private:
    quint32 m_video = 0, m_number = 0;
    quint8 m_flags = 0;
    bool m_any = false, m_within = false;
    QByteArray m_parts;
    QElapsedTimer m_time;
    double m_bytes = -1;
};

// The phone's screen or camera (docs/phone.md, Screen and camera), one at a time, handed to the window that asked over a socket of its own.
// Both ways in frames like the phone's (phone::frame):
//   to the window: {"t":"on","width","height","turn"}, {"t":"end","why"}, and whole pictures (kind 2): number 4, flags 1, H.264
//   from it: {"t":"video.shown","picture"}, {"t":"video.key"}, input.stroke, input.key and input.text, without the id
// The pictures themselves are never looked at here: the window gives them to shelf-phone-decode, which can do nothing else.
class Video : public QObject
{
    Q_OBJECT
public:
    Video(PhoneLink *link, QObject *parent);
    ~Video() override { stop(QString(), false); }
    int start(int re, const QString &what, const QString &side, int most, bool control);   // the window's end, -1: no
    bool data(const QByteArray &payload);
    void answered(const QJsonObject &done);           // to video.start
    bool isMine(int re) const { return m_window && re == m_re; }
    bool hear(const QString &name, const QJsonObject &fields);   // video.on, video.stop; false: this can't be
    void stop(const QString &why, bool tellPhone = true);
    QString what() const { return m_window ? m_what : QString(); }

private:
    void window();   // what the window says
    void toWindow(const QByteArray &frame);
    void flush();
    PhoneLink *m_link;
    QPointer<QLocalSocket> m_window;
    PictureIn m_in;
    QByteArray m_heard;
    QString m_what;
    int m_id = 0, m_re = 0, m_stroke = 0;
    bool m_on = false, m_control = false, m_waitKey = true, m_last = false;
    qint64 m_shown = -1, m_told = -1;
    QJsonArray m_points;
    double m_budget = 0;
    QElapsedTimer m_refill;
    QTimer m_flush;
};
