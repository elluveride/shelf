#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QRect>
#include <QTimer>
#include <QUrl>
#include <memory>

class PipeWireRecord;
class QScreen;
class QWindow;
class ScreencastManager;
class ScreencastStream;

// Screen recording for the Cmd+Shift+5 toolbar (IDEA.md 5.12): KWin streams an output, a region or a window over PipeWire
// (zkde_screencast_unstable_v1, granted by org.shelf.screenshot.desktop) and KPipeWire's PipeWireRecord encodes it.
// The file is written in the cache and moved to the Desktop once it is complete, never over an existing one.
// While recording, the process owns org.shelf.Recorder on the session bus: the menu bar shows its stop button and calls
// Stop().
class Recorder : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.Recorder")
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(bool microphone MEMBER m_microphone NOTIFY optionsChanged)
    Q_PROPERTY(bool systemAudio MEMBER m_systemAudio NOTIFY optionsChanged)
    Q_PROPERTY(bool showPointer MEMBER m_pointer NOTIFY optionsChanged)

public:
    explicit Recorder(QObject *parent = nullptr);
    ~Recorder() override;

    bool available() const;
    bool recording() const { return m_state == Running; }

    Q_INVOKABLE void recordScreen(QWindow *onScreenOf);
    Q_INVOKABLE void recordArea(qreal x, qreal y, qreal w, qreal h);   // global logical px
    Q_INVOKABLE void recordWindow();                                   // KWin lets the user pick one
    Q_INVOKABLE void stop();

    // Pure helpers, public for tests
    static QString fileNameFor(const QDateTime &t, const QString &extension);   // "Screen Recording 2026-12-23 at 9.41.00 AM.mp4"
    static QRect evenRect(const QRectF &r);   // H.264 needs even sizes
    // moves `file` into `dir` under `name`, or "name 2" ...; "" = failed (the file stays where it is)
    static QString publish(const QString &file, const QString &dir, const QString &name);

public Q_SLOTS:
    Q_SCRIPTABLE void Stop() { stop(); }
    Q_SCRIPTABLE int Seconds() const { return m_clock.isValid() ? int(m_clock.elapsed() / 1000) : 0; }

Q_SIGNALS:
    void recordingChanged();
    void optionsChanged();
    void started();
    void saved(const QUrl &file);
    void failed(const QString &reason);

private:
    enum State { Idle, Starting, Running, Stopping };
    bool begin();
    void follow(ScreencastStream *stream);
    void encode(uint node, quint64 serial);
    void finish();
    void fail(const QString &reason);
    void reset();
    void setState(State s);
    State m_state = Idle;
    bool m_microphone = false, m_systemAudio = false, m_pointer = true;
    std::unique_ptr<ScreencastManager> m_manager;
    std::unique_ptr<ScreencastStream> m_stream;
    PipeWireRecord *m_record = nullptr;
    QString m_file;
    QDateTime m_begun;
    QElapsedTimer m_clock;
    QTimer m_watchdog;   // KWin or PipeWire never answered
};
