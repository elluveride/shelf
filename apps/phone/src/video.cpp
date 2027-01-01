#include "video.h"
#include "link.h"
#include "protocol.h"

#include <QJsonDocument>
#include <QtEndian>

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

enum { Key = 1, Config = 2, Last = 4 };
static constexpr int kFlushMs = 50, kFps = 30;
static constexpr double kReserve = 150, kPerSecond = 18;   // a little less than the phone's patience (protocol.json, perSecond and burst)

bool PictureIn::data(const QByteArray &payload, Picture *out)
{
    *out = {};
    QByteArrayView data;
    const auto head = phone::takeVideoHead(payload, data);
    if (!head)
        return false;
    const double most = phone::limits().videoPerSecond + double(phone::limits().videoPicture);
    m_bytes = m_bytes < 0 ? most : std::min(most, m_bytes + m_time.elapsed() * phone::limits().videoPerSecond / 1000.0);
    m_time.start();
    m_bytes -= double(payload.size());
    if (m_bytes < 0)
        return false;
    if (!m_video || head->video != m_video)
        return true;   // of one that was stopped; its bytes still count
    const quint8 flags = head->flags & (Key | Config);
    if (!m_within ? m_any && head->picture <= m_number : head->picture != m_number || flags != m_flags)
        return false;
    if (m_parts.size() + data.size() > phone::limits().videoPicture)
        return false;
    m_any = true;
    m_number = head->picture;
    m_flags = flags;
    m_parts += data;
    m_within = !(head->flags & Last);
    if (!m_within)
        *out = {true, m_number, m_flags, std::exchange(m_parts, QByteArray())};
    return true;
}

Video::Video(PhoneLink *link, QObject *parent)
    : QObject(parent), m_link(link), m_budget(kReserve)
{
    m_refill.start();
    m_flush.setSingleShot(true);
    m_flush.setInterval(kFlushMs);
    connect(&m_flush, &QTimer::timeout, this, &Video::flush);
}

int Video::start(int re, const QString &what, const QString &side, int most, bool control)
{
    stop(u"stopped"_s);
    int ends[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, ends) != 0)
        return -1;
    auto *w = new QLocalSocket(this);
    if (!w->setSocketDescriptor(ends[0])) {
        delete w;
        close(ends[0]);
        close(ends[1]);
        return -1;
    }
    w->setReadBufferSize(phone::limits().frameNew * 32);
    QJsonObject f{{u"re"_s, re}, {u"id"_s, m_id + 1}, {u"what"_s, what}, {u"most"_s, qBound(240, most, 4096)}, {u"fps"_s, kFps}};
    if (!side.isEmpty())
        f[u"side"_s] = side;
    if (!m_link->say(u"video.start"_s, f)) {
        delete w;
        close(ends[1]);
        return -1;
    }
    m_id += 1;
    m_re = re;
    m_what = what;
    m_control = control;
    m_on = m_last = false;
    m_waitKey = true;
    m_shown = m_told = -1;
    m_points = {};
    m_heard.clear();
    m_in.start(quint32(m_id));
    m_window = w;
    connect(w, &QLocalSocket::readyRead, this, &Video::window);
    connect(w, &QLocalSocket::disconnected, this, [this, w] { if (w == m_window) stop(u"stopped"_s); });   // the window was closed
    return ends[1];
}

void Video::stop(const QString &why, bool tellPhone)
{
    if (!m_window)
        return;
    QLocalSocket *w = m_window;
    m_window = nullptr;
    m_in.start(0);
    m_flush.stop();
    w->disconnect(this);
    if (tellPhone)
        m_link->say(u"video.stop"_s, {{u"id"_s, m_id}, {u"why"_s, u"stopped"_s}});
    if (!why.isEmpty() && w->state() == QLocalSocket::ConnectedState)
        w->write(phone::frame(QJsonDocument(QJsonObject{{u"t"_s, u"end"_s}, {u"why"_s, why}}).toJson(QJsonDocument::Compact)));
    // what is written still goes out, unless the window doesn't read
    connect(w, &QLocalSocket::disconnected, w, &QObject::deleteLater);
    QTimer::singleShot(2000, w, &QObject::deleteLater);
    w->disconnectFromServer();
}

void Video::toWindow(const QByteArray &frame)
{
    m_window->write(frame);
}

void Video::answered(const QJsonObject &done)
{
    if (!done[u"ok"].toBool())
        stop(phone::oneLine(done[u"why"].toString(u"refused"_s)), false);
}

bool Video::hear(const QString &name, const QJsonObject &f)
{
    if (!m_window || f[u"id"].toInt() != m_id)
        return true;   // of one that is over
    if (name == u"video.stop") {
        stop(f[u"why"].toString(), false);
        return true;
    }
    if (f[u"what"].toString() != m_what)
        return false;
    m_on = m_waitKey = true;
    toWindow(phone::frame(QJsonDocument(QJsonObject{{u"t"_s, u"on"_s}, {u"width"_s, f[u"width"]}, {u"height"_s, f[u"height"]}, {u"turn"_s, f[u"turn"]}}).toJson(QJsonDocument::Compact)));
    return true;
}

bool Video::data(const QByteArray &payload)
{
    PictureIn::Picture p;
    if (!m_in.data(payload, &p))
        return false;
    if (!p.whole || !m_window)
        return true;
    if (!m_on)
        return false;   // pictures of an unknown size
    // The window doesn't keep up (or hangs): leave out everything up to the next picture that needs no other
    if (m_window->bytesToWrite() > 2 * phone::limits().videoPicture) {
        if (!m_waitKey)
            m_link->say(u"video.key"_s, {{u"id"_s, m_id}});
        m_waitKey = true;
        return true;
    }
    if (m_waitKey && !(p.flags & (Key | Config)))
        return true;
    if (p.flags & Key)
        m_waitKey = false;
    QByteArray out(5, Qt::Uninitialized);
    qToBigEndian(p.number, out.data());
    out[4] = char(p.flags);
    toWindow(phone::frame(out + p.data, phone::VideoFrame));
    return true;
}

// ---------------------------------------------------------------- the window speaks: Shelf's own program, yet no more is taken from it than it needs
void Video::window()
{
    static constexpr int kMost = 65536;
    while (m_window) {
        m_heard += m_window->readAll();
        const phone::Taken t = phone::takeFrame(m_heard, kMost);
        if (t.what == phone::Taken::Nothing)
            return;
        const QJsonObject o = t.kind == phone::JsonFrame ? QJsonDocument::fromJson(t.payload).object() : QJsonObject();
        const QString name = o[u"t"].toString();
        if (t.what == phone::Taken::Broken || name.isEmpty())
            return stop(u"failed"_s);
        if (name == u"video.shown") {
            m_shown = std::max(m_shown, o[u"picture"].toInteger(-1));
        } else if (name == u"video.key") {
            m_waitKey = true;
            m_link->say(name, {{u"id"_s, m_id}});
        } else if (m_control && m_on && name == u"input.stroke") {
            const int stroke = o[u"stroke"].toInt();
            if (stroke != m_stroke && !m_points.isEmpty()) {   // the one before ends first
                m_last = true;
                flush();
            }
            m_stroke = stroke;
            for (const QJsonValue p : o[u"points"].toArray())
                if (m_points.size() < 512)
                    m_points.append(QJsonObject{{u"x"_s, qBound(0, p[u"x"].toInt(), 65535)}, {u"y"_s, qBound(0, p[u"y"].toInt(), 65535)}, {u"at"_s, qBound(0, p[u"at"].toInt(), 60000)}});
            m_last = m_last || o[u"last"].toBool();
        } else if (m_control && m_on && (name == u"input.key" || name == u"input.text")) {
            m_last = m_last || !m_points.isEmpty();
            flush();   // in the order it was done
            QJsonObject f{{u"id"_s, m_id}, {name == u"input.key" ? u"what"_s : u"text"_s, name == u"input.key" ? o[u"what"] : o[u"text"]}};
            f[u"t"_s] = name;
            if (phone::check(phone::Side::Pc, QJsonDocument(f).toJson(QJsonDocument::Compact)).result == phone::Checked::Ok) {
                m_budget -= 1;
                m_link->say(name, f);
            }
        }
        if (!m_flush.isActive())
            m_flush.start();
    }
}

void Video::flush()
{
    if (!m_window)
        return;
    m_budget = std::min(kReserve, m_budget + m_refill.restart() * kPerSecond / 1000.0);
    // where the finger is matters more than which picture was seen; an end of a stroke must arrive
    while ((!m_points.isEmpty() || m_last) && m_stroke > 0 && (m_budget >= 1 || m_last)) {
        QJsonArray now;
        while (now.size() < 64 && !m_points.isEmpty())
            now.append(m_points.takeAt(0));
        const bool last = m_last && m_points.isEmpty();
        m_budget -= 1;
        m_link->say(u"input.stroke"_s, {{u"id"_s, m_id}, {u"stroke"_s, m_stroke}, {u"points"_s, now}, {u"last"_s, last}});
        if (last) {
            m_last = false;
            break;
        }
    }
    if (m_shown > m_told && m_budget >= 1) {
        m_budget -= 1;
        m_told = m_shown;
        m_link->say(u"video.shown"_s, {{u"id"_s, m_id}, {u"picture"_s, m_told}});
    }
    if (!m_points.isEmpty() || m_shown > m_told)
        m_flush.start();
}
