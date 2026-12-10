#pragma once
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <memory>

class CommandRunner;

// A live microphone level for Settings > Sound > Input. The real one streams 8 kHz mono s16 from `parec` (stdin on
// /dev/null, killed when stopped, when the pane goes away, or when no audio arrives for a few seconds); tests use a
// fake that pushes levels by hand.
class LevelSource
{
public:
    using Level = std::function<void(qreal)>;   // 0..1 peak of the latest block
    virtual ~LevelSource() = default;
    virtual void start(const QString &source, Level level) = 0;
    virtual void stop() = 0;
    virtual bool running() const = 0;
    static std::unique_ptr<LevelSource> parec();
};

// Settings > Sound: output/input devices, volumes, mute and the input level, through PipeWire's PulseAudio interface
// (pactl; every call bounded by a timeout and run one at a time), plus a preview player for the alert sounds.
// QML singleton `Audio`.
class AudioBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Audio)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // [{name, description, volume (0..1), muted, isDefault}]
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)
    Q_PROPERTY(QVariantList inputs READ inputs NOTIFY changed)
    Q_PROPERTY(QString defaultOutput READ defaultOutput NOTIFY changed)
    Q_PROPERTY(QString defaultInput READ defaultInput NOTIFY changed)
    Q_PROPERTY(qreal outputVolume READ outputVolume NOTIFY changed)
    Q_PROPERTY(bool outputMuted READ outputMuted NOTIFY changed)
    Q_PROPERTY(qreal inputVolume READ inputVolume NOTIFY changed)
    Q_PROPERTY(qreal inputLevel READ inputLevel NOTIFY levelChanged)
    // the input meter runs only while this is true (the Input tab is showing)
    Q_PROPERTY(bool metering READ metering WRITE setMetering NOTIFY meteringChanged)

public:
    explicit AudioBackend(QObject *parent = nullptr);
    AudioBackend(CommandRunner *runner, std::unique_ptr<LevelSource> level, QObject *parent);   // tests
    ~AudioBackend() override;
    static AudioBackend *create(QQmlEngine *, QJSEngine *);

    // `pactl -f json list sinks|sources` -> device maps (monitor sources dropped); `defaultName` marks isDefault
    static QVariantList parseDevices(const QByteArray &json, const QString &defaultName);
    // peak of a block of signed 16-bit little-endian samples, 0..1
    static qreal peak(const QByteArray &s16le);

    bool available() const { return m_available; }
    QVariantList outputs() const { return m_outputs; }
    QVariantList inputs() const { return m_inputs; }
    QString defaultOutput() const { return m_defaultOutput; }
    QString defaultInput() const { return m_defaultInput; }
    qreal outputVolume() const;
    bool outputMuted() const;
    qreal inputVolume() const;
    qreal inputLevel() const { return m_level; }
    bool metering() const { return m_metering; }
    void setMetering(bool on);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setDefaultOutput(const QString &name);
    Q_INVOKABLE void setDefaultInput(const QString &name);
    Q_INVOKABLE void setOutputVolume(qreal v);
    Q_INVOKABLE void setOutputMuted(bool on);
    Q_INVOKABLE void setInputVolume(qreal v);
    // preview: plays the alert sound `id` ("" = Shelf's own) at `volume` through `device` ("" = default)
    Q_INVOKABLE void playAlert(const QString &id, qreal volume, const QString &device);

Q_SIGNALS:
    void changed();
    void levelChanged();
    void meteringChanged();

private:
    void enqueue(const QStringList &args, std::function<void(int, const QString &)> done = {});
    void next();
    void updateMeter();
    QVariantMap find(const QVariantList &list, const QString &name) const;
    static bool sane(const QString &deviceName);

    CommandRunner *m_runner;
    std::unique_ptr<LevelSource> m_levelSource;
    struct Job { QStringList args; std::function<void(int, const QString &)> done; };
    QList<Job> m_queue;
    bool m_busy = false;
    bool m_available = false;
    QVariantList m_outputs, m_inputs;
    QString m_defaultOutput, m_defaultInput;
    QString m_meterSource;
    qreal m_level = 0;
    bool m_metering = false;
    QTimer m_volumeDebounce;   // slider drags: one pactl call per settle, not per pixel
    std::function<void()> m_pendingVolume;
};
