#include "recorder.h"

#include "qwayland-screencast.h"

#include <PipeWireRecord>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QScreen>
#include <QStandardPaths>
#include <QWindow>
#include <QtWaylandClient/QWaylandClientExtension>

using namespace Qt::StringLiterals;

class ScreencastManager : public QWaylandClientExtensionTemplate<ScreencastManager>, public QtWayland::zkde_screencast_unstable_v1
{
public:
    ScreencastManager() : QWaylandClientExtensionTemplate(6) { initialize(); }
    ~ScreencastManager() override { if (isActive()) destroy(); }
};

class ScreencastStream : public QObject, public QtWayland::zkde_screencast_stream_unstable_v1
{
    Q_OBJECT
public:
    explicit ScreencastStream(struct ::zkde_screencast_stream_unstable_v1 *s) : QtWayland::zkde_screencast_stream_unstable_v1(s) {}
    ~ScreencastStream() override { close(); }
Q_SIGNALS:
    void ready(uint node, quint64 serial);
    void broken(const QString &reason);
    void ended();

protected:
    void zkde_screencast_stream_unstable_v1_serial(uint32_t hi, uint32_t low) override { m_serial = (quint64(hi) << 32) | low; }
    void zkde_screencast_stream_unstable_v1_created(uint32_t node) override { Q_EMIT ready(node, m_serial); }
    void zkde_screencast_stream_unstable_v1_failed(const QString &error) override { Q_EMIT broken(error); }
    void zkde_screencast_stream_unstable_v1_closed() override { Q_EMIT ended(); }

private:
    quint64 m_serial = 0;
};

Recorder::Recorder(QObject *parent)
    : QObject(parent)
{
    if (QGuiApplication::platformName() == u"wayland")
        m_manager = std::make_unique<ScreencastManager>();
    m_watchdog.setSingleShot(true);
    m_watchdog.setInterval(8000);
    connect(&m_watchdog, &QTimer::timeout, this, [this] {
        if (m_state == Stopping)
            finish();   // the encoder hangs: save what there is
        else
            fail(tr("the screen didn\u2019t start streaming"));
    });
}

Recorder::~Recorder() = default;

bool Recorder::available() const { return m_manager && m_manager->isActive(); }

QString Recorder::fileNameFor(const QDateTime &t, const QString &extension)
{
    return u"Screen Recording "_s + t.toString(u"yyyy-MM-dd"_s) + u" at "_s + QLocale(QLocale::English).toString(t.time(), u"h.mm.ss AP"_s)
        + u'.' + extension;
}

QRect Recorder::evenRect(const QRectF &r)
{
    const QRect a = r.toRect();
    return {a.x(), a.y(), a.width() & ~1, a.height() & ~1};
}

QString Recorder::publish(const QString &file, const QString &dir, const QString &name)
{
    if (!QDir().mkpath(dir))
        return {};
    const QFileInfo n(name);
    for (int i = 1; i < 1000; ++i) {
        const QString to = dir + u'/' + (i == 1 ? name : n.completeBaseName() + u' ' + QString::number(i) + u'.' + n.suffix());
        if (QFileInfo::exists(to) || QFileInfo(to).isSymLink())
            continue;
        return QFile::rename(file, to) ? to : QString();   // never replaces; copies to another volume
    }
    return {};
}

void Recorder::setState(State s)
{
    const bool was = recording();
    m_state = s;
    if (was != recording())
        Q_EMIT recordingChanged();
}

bool Recorder::begin()
{
    if (m_state != Idle)
        return false;
    if (!available()) {
        Q_EMIT failed(tr("KWin doesn\u2019t offer its screen to this app"));
        return false;
    }
    if (QDBusConnection::sessionBus().interface()->isServiceRegistered(u"org.shelf.Recorder"_s)) {
        Q_EMIT failed(tr("a recording is already running"));
        return false;
    }
    setState(Starting);
    return true;
}

void Recorder::recordScreen(QWindow *w)
{
    QScreen *screen = w && w->screen() ? w->screen() : QGuiApplication::primaryScreen();
    auto *native = screen ? screen->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
    if (!begin())
        return;
    if (!native)
        return fail(tr("no display"));
    follow(new ScreencastStream(m_manager->stream_output(native->output(), m_pointer ? 2 : 1)));
}

void Recorder::recordArea(qreal x, qreal y, qreal width, qreal height)
{
    const QRect r = evenRect({x, y, width, height});
    if (!begin())
        return;
    if (r.width() < 2 || r.height() < 2)
        return fail(tr("the selection is too small"));
    follow(new ScreencastStream(m_manager->stream_region(r.x(), r.y(), r.width(), r.height(), wl_fixed_from_int(0), m_pointer ? 2 : 1)));
}

void Recorder::recordWindow()
{
    if (!begin())
        return;
    auto m = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s, u"queryWindowInfo"_s);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 5 * 60 * 1000), this);   // the user picks
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        const QString uuid = reply.isError() ? QString() : reply.value().value(u"uuid"_s).toString();
        if (uuid.isEmpty())
            return fail(QString());   // Esc: back to the toolbar, nothing to complain about
        follow(new ScreencastStream(m_manager->stream_window(uuid, m_pointer ? 2 : 1)));
    });
}

void Recorder::follow(ScreencastStream *stream)
{
    m_stream.reset(stream);
    m_watchdog.start();
    connect(stream, &ScreencastStream::ready, this, &Recorder::encode);
    connect(stream, &ScreencastStream::broken, this, [this](const QString &e) { m_state == Running ? stop() : fail(e); }, Qt::QueuedConnection);   // keep what was recorded
    connect(stream, &ScreencastStream::ended, this, [this] {   // the window was closed, the display unplugged
        m_state == Running ? stop() : fail(tr("the picture went away"));
    }, Qt::QueuedConnection);
}

void Recorder::encode(uint node, quint64 serial)
{
    m_record = new PipeWireRecord(this);
    if (serial)
        m_record->setObjectSerial(serial);
    else {
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        m_record->setNodeId(node);
        QT_WARNING_POP
    }
    const auto encoders = m_record->suggestedEncoders();
    for (const auto e : {PipeWireRecord::H264Main, PipeWireRecord::H264Baseline, PipeWireRecord::VP9, PipeWireRecord::VP8})
        if (encoders.contains(e)) {
            m_record->setEncoder(e);
            break;
        }
    m_record->setMaxFramerate(60);
    m_record->setRecordMicrophone(m_microphone);
    m_record->setRecordSystemAudio(m_systemAudio);
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/shelf/recordings"_s;
    QDir().mkpath(dir);
    m_begun = QDateTime::currentDateTime();
    m_file = dir + u'/' + m_begun.toString(u"yyyyMMdd-HHmmss-zzz"_s) + u'.' + m_record->extension();
    m_record->setOutput(m_file);
    connect(m_record, &PipeWireRecord::errorFound, this, [this](const QString &e) { m_state == Starting ? fail(e) : stop(); }, Qt::QueuedConnection);
    connect(m_record, &PipeWireRecord::stateChanged, this, [this] {
        if (m_record && m_record->state() == PipeWireRecord::Recording && m_state == Starting) {
            m_watchdog.stop();
            m_clock.start();
            auto bus = QDBusConnection::sessionBus();
            bus.registerObject(u"/Recorder"_s, this, QDBusConnection::ExportScriptableSlots);
            bus.registerService(u"org.shelf.Recorder"_s);
            setState(Running);
            Q_EMIT started();
        } else if (m_record && m_record->state() == PipeWireRecord::Idle && (m_state == Stopping || m_state == Running)) {
            finish();
        }
    }, Qt::QueuedConnection);
    m_record->start();
}

void Recorder::stop()
{
    if (m_state == Starting)
        return fail(QString());
    if (m_state != Running)
        return;
    QDBusConnection::sessionBus().unregisterService(u"org.shelf.Recorder"_s);   // the stop button goes at once
    setState(Stopping);
    m_watchdog.start();
    m_record->stop();
}

void Recorder::finish()
{
    if (m_state == Running)
        QDBusConnection::sessionBus().unregisterService(u"org.shelf.Recorder"_s);
    const QString file = m_file;
    const QString name = fileNameFor(m_begun, QFileInfo(file).suffix());
    reset();
    if (QFileInfo(file).size() <= 0) {
        QFile::remove(file);
        Q_EMIT failed(tr("the recording is empty"));
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const QString to = publish(file, dir.isEmpty() ? QDir::homePath() : dir, name);
    if (to.isEmpty())
        Q_EMIT failed(tr("it couldn\u2019t be put on the Desktop and is still at %1").arg(file));
    else
        Q_EMIT saved(QUrl::fromLocalFile(to));
}

void Recorder::fail(const QString &reason)
{
    if (m_state == Idle)
        return;
    const QString file = m_file;
    reset();
    if (!file.isEmpty())
        QFile::remove(file);   // never got a picture
    Q_EMIT failed(reason);
}

void Recorder::reset()
{
    m_watchdog.stop();
    m_clock.invalidate();
    if (m_record) {
        m_record->disconnect(this);
        m_record->deleteLater();
        m_record = nullptr;
    }
    if (m_stream)
        m_stream.release()->deleteLater();   // may be called from its own event
    m_file.clear();
    setState(Idle);
}

#include "recorder.moc"
