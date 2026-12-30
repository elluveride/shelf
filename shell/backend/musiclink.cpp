#include "musiclink.h"
#include "musicservice.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

MusicLink::MusicLink(QObject *parent) : MusicLink(defaultPaths(), parent) {}

MusicLink::MusicLink(const QStringList &paths, QObject *parent)
    : QObject(parent), m_paths(paths)
{
    init();
}

MusicLink *MusicLink::create(QQmlEngine *, QJSEngine *)
{
    static MusicLink *instance = new MusicLink(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QStringList MusicLink::defaultPaths()
{
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (run.isEmpty())
        return {};
    const QString service = MusicService::chosen();
    if (service != u"youtube" && service != u"apple")
        return {};
    const QString name = service == u"apple" ? u"/shelf-music-apple.sock"_s : u"/shelf-music.sock"_s;
    return {run + u"/app/app.zen_browser.zen"_s + name, run + name};   // the Flatpak, a packaged Zen
}

void MusicLink::setPaths(const QStringList &paths)
{
    if (paths == m_paths)
        return;
    m_paths = paths;
    m_tries = 0;
    setMini(false);
    m_retry.stop();
    if (m_socket.state() == QLocalSocket::UnconnectedState)
        retry();
    else
        m_socket.abort();   // init()'s stateChanged starts the next try
}

void MusicLink::init()
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &MusicLink::retry);
    m_repeatLimit.setSingleShot(true);
    m_repeatLimit.setInterval(2000);
    connect(&m_repeatLimit, &QTimer::timeout, this, [this] { m_repeat.clear(); });
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        m_tries = 0;
        if (m_covered)
            app(u"covered"_s);
        Q_EMIT changed();
    });
    connect(&m_socket, &QLocalSocket::readyRead, this, &MusicLink::read);
    connect(&m_socket, &QLocalSocket::stateChanged, this, [this](QLocalSocket::LocalSocketState s) {
        if (s != QLocalSocket::UnconnectedState)
            return;
        m_text.clear();
        m_state.clear();
        Q_EMIT changed();
        if (m_running && !m_paths.isEmpty() && !m_retry.isActive())   // not there yet, or Zen restarts it: soon at first, then seldom
            m_retry.start(m_tries < 20 ? 500 : 30000);
    });
}

void MusicLink::setRunning(bool on)
{
    if (on == m_running)
        return;
    m_running = on;
    m_tries = 0;
    if (on) {
        retry();
    } else {
        m_retry.stop();
        m_socket.abort();
        setMini(false);
        setCovered(false);
    }
    Q_EMIT runningChanged();
}

void MusicLink::retry()
{
    if (!m_running || m_paths.isEmpty() || m_socket.state() != QLocalSocket::UnconnectedState)
        return;
    m_socket.connectToServer(m_paths.at(m_tries++ % m_paths.size()));
}

void MusicLink::setMini(bool on)
{
    on = on && m_running;
    if (on == m_mini)
        return;
    m_mini = on;
    Q_EMIT miniChanged();
}

void MusicLink::setCovered(bool on)
{
    on = on && m_running;
    if (on == m_covered)
        return;
    m_covered = on;
    app(on ? u"covered"_s : u"seen"_s);
    Q_EMIT coveredChanged();
}

void MusicLink::send(const QJsonObject &message)
{
    if (connected())
        m_socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

void MusicLink::read()
{
    m_text += m_socket.readAll();
    for (qsizetype end; (end = m_text.indexOf('\n')) >= 0;) {
        const QByteArray line = m_text.left(end);
        m_text.remove(0, end + 1);
        if (line.size() <= kMaxLine)
            take(line);
        if (!connected())
            return;
    }
    if (m_text.size() > kMaxLine)
        m_socket.abort();
}

void MusicLink::take(const QByteArray &line)
{
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    if (o.contains("state"_L1))
        setState(parseState(o["state"_L1].toObject()));
    const QString what = o["do"_L1].toString();
    if (what == u"close")
        Q_EMIT closeRequested();
    else if (what == u"show")
        Q_EMIT showRequested();
    else if (what == u"mini")
        Q_EMIT miniRequested();
}

QVariantMap MusicLink::parseState(const QJsonObject &o)
{
    QVariantMap out;
    for (const QLatin1StringView key : {"signedIn"_L1, "shuffle"_L1, "liked"_L1, "lyrics"_L1, "upNext"_L1, "fullPlayer"_L1})
        if (const QJsonValue v = o[key]; v.isBool())
            out[key] = v.toBool();
    if (const QString v = o["repeat"_L1].toString(); v == u"off" || v == u"all" || v == u"one")
        out[u"repeat"_s] = v;
    if (const QString v = o["page"_L1].toString(); v == u"home" || v == u"explore" || v == u"library" || v == u"search" || v == u"other")
        out[u"page"_s] = v;
    if (const QJsonValue v = o["volume"_L1]; v.isDouble() && v.toDouble() >= 0 && v.toDouble() <= 100)
        out[u"volume"_s] = qRound(v.toDouble());
    // the page is there and says something, even if it knows nothing: its commands can be used
    if (!o.isEmpty())
        out[u"ready"_s] = true;
    return out;
}

void MusicLink::setState(const QVariantMap &state)
{
    const QVariant before = m_state.value(u"repeat"_s);
    if (state != m_state) {
        m_state = state;
        Q_EMIT changed();
    }
    if (m_repeat.isEmpty() || before == m_state.value(u"repeat"_s))   // the press hasn't shown yet
        return;
    if (m_state.value(u"repeat"_s) == m_repeat || !m_state.contains(u"repeat"_s) || m_presses >= 2)
        m_repeat.clear();
    else {
        ++m_presses;
        page(u"repeat"_s);
    }
}

void MusicLink::setRepeat(const QString &mode)
{
    if (!m_state.contains(u"repeat"_s) || m_state.value(u"repeat"_s) == mode)
        return;
    m_repeat = mode;
    m_presses = 1;
    m_repeatLimit.start();
    page(u"repeat"_s);
}

void MusicLink::setShuffle(bool on)
{
    if (m_state.contains(u"shuffle"_s) && m_state.value(u"shuffle"_s).toBool() != on)
        page(u"shuffle"_s);
}
