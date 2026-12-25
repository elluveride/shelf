#include "audio.h"
#include "commandrunner.h"
#include "settings.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QFileInfo>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPactlTimeoutMs = 4000;

class ParecLevel : public LevelSource
{
public:
    ~ParecLevel() override { stop(); }
    bool running() const override { return m_proc != nullptr; }
    void start(const QString &source, Level level) override
    {
        stop();
        const QString fakeDir = qEnvironmentVariable("SHELF_SETTINGS_TOOL_DIR");
        const QString program = fakeDir.isEmpty() ? u"parec"_s : fakeDir + u"/parec"_s;
        if (fakeDir.isEmpty() ? !shelfHasSystemProgram(u"parec"_s) : !QFileInfo(program).isExecutable())
            return;
        m_proc = new QProcess;
        m_proc->setStandardInputFile(QProcess::nullDevice());
        m_proc->setStandardErrorFile(QProcess::nullDevice());
        auto *watchdog = new QTimer(m_proc);   // no audio for 3 s (device gone, PipeWire stuck): give up
        watchdog->setSingleShot(true);
        watchdog->setInterval(3000);
        QObject::connect(watchdog, &QTimer::timeout, m_proc, [this] { stop(); });
        QObject::connect(m_proc, &QProcess::readyReadStandardOutput, m_proc, [this, level, watchdog] {
            watchdog->start();
            const QByteArray block = m_proc->readAllStandardOutput();
            if (level)
                level(AudioBackend::peak(block));
        });
        QProcess *p = m_proc;
        QObject::connect(m_proc, &QProcess::finished, m_proc, [this, p] {
            if (m_proc == p) {
                m_proc = nullptr;
                p->deleteLater();
            }
        });
        QStringList args{u"--raw"_s, u"--format=s16le"_s, u"--channels=1"_s, u"--rate=8000"_s, u"--latency-msec=60"_s};
        if (!source.isEmpty())
            args << u"--device="_s + source;
        watchdog->start();
        m_proc->start(program, args);
    }
    void stop() override
    {
        if (!m_proc)
            return;
        QProcess *p = m_proc;
        m_proc = nullptr;
        p->disconnect();
        p->kill();
        p->waitForFinished(500);
        p->deleteLater();
    }

private:
    QProcess *m_proc = nullptr;
};

qreal volumeOf(const QJsonObject &dev)
{
    const QJsonObject vol = dev.value(u"volume"_s).toObject();
    if (vol.isEmpty())
        return 0;
    double sum = 0;
    int n = 0;
    for (auto it = vol.constBegin(); it != vol.constEnd(); ++it) {
        sum += it.value().toObject().value(u"value"_s).toDouble();
        ++n;
    }
    return n ? std::clamp(sum / n / 65536.0, 0.0, 1.0) : 0;
}

} // namespace

std::unique_ptr<LevelSource> LevelSource::parec() { return std::make_unique<ParecLevel>(); }

AudioBackend::AudioBackend(QObject *parent)
    : AudioBackend(CommandRunner::system(), LevelSource::parec(), parent)
{
}

AudioBackend::AudioBackend(CommandRunner *runner, std::unique_ptr<LevelSource> level, QObject *parent)
    : QObject(parent), m_runner(runner), m_levelSource(std::move(level))
{
    m_volumeDebounce.setSingleShot(true);
    m_volumeDebounce.setInterval(60);
    connect(&m_volumeDebounce, &QTimer::timeout, this, [this] {
        if (auto f = std::exchange(m_pendingVolume, {}))
            f();
    });
    refresh();
}

AudioBackend::~AudioBackend()
{
    if (m_levelSource)
        m_levelSource->stop();
}

AudioBackend *AudioBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new AudioBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QVariantList AudioBackend::parseDevices(const QByteArray &json, const QString &defaultName)
{
    QVariantList out;
    const QJsonArray arr = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &v : arr) {
        const QJsonObject d = v.toObject();
        const QString name = d.value(u"name"_s).toString();
        const QJsonObject props = d.value(u"properties"_s).toObject();
        if (name.isEmpty())
            continue;
        if (props.value(u"device.class"_s).toString() == u"monitor" || name.endsWith(u".monitor"_s))
            continue;
        QString desc = d.value(u"description"_s).toString();
        if (desc.isEmpty())
            desc = name;
        out << QVariantMap{{u"name"_s, name}, {u"description"_s, desc}, {u"volume"_s, volumeOf(d)},
                           {u"muted"_s, d.value(u"mute"_s).toBool()}, {u"isDefault"_s, name == defaultName},
                           {u"type"_s, props.value(u"device.bus"_s).toString()}};
    }
    return out;
}

qreal AudioBackend::peak(const QByteArray &s16le)
{
    int peak = 0;
    const qsizetype n = s16le.size() / 2;
    const auto *d = reinterpret_cast<const uchar *>(s16le.constData());
    for (qsizetype i = 0; i < n; ++i) {
        const qint16 v = qint16(d[2 * i] | (d[2 * i + 1] << 8));
        peak = std::max(peak, v == -32768 ? 32767 : std::abs(int(v)));
    }
    return peak / 32767.0;
}

QVariantMap AudioBackend::find(const QVariantList &list, const QString &name) const
{
    for (const QVariant &v : list)
        if (v.toMap().value(u"name"_s).toString() == name)
            return v.toMap();
    return {};
}

qreal AudioBackend::outputVolume() const { return find(m_outputs, m_defaultOutput).value(u"volume"_s).toReal(); }
bool AudioBackend::outputMuted() const { return find(m_outputs, m_defaultOutput).value(u"muted"_s).toBool(); }
qreal AudioBackend::inputVolume() const { return find(m_inputs, m_defaultInput).value(u"volume"_s).toReal(); }

bool AudioBackend::sane(const QString &n)
{
    return !n.isEmpty() && !n.startsWith(u'-') && !n.contains(u' ') && !n.contains(u'/');
}

void AudioBackend::enqueue(const QStringList &args, std::function<void(int, const QString &)> done)
{
    m_queue.append({args, std::move(done)});
    next();
}

void AudioBackend::next()
{
    if (m_busy || m_queue.isEmpty())
        return;
    const Job job = m_queue.takeFirst();
    m_busy = true;
    // one pactl at a time; a hung PipeWire gets killed after the timeout and the queue moves on
    m_runner->run(u"pactl"_s, job.args, kPactlTimeoutMs, this, [this, job](int code, const QString &out) {
        m_busy = false;
        if (job.done)
            job.done(code, out);
        next();
    });
}

void AudioBackend::refresh()
{
    if (!m_runner->hasProgram(u"pactl"_s)) {
        m_available = false;
        Q_EMIT changed();
        return;
    }
    // drop queued refreshes: the last one wins
    m_queue.erase(std::remove_if(m_queue.begin(), m_queue.end(),
                                 [](const Job &j) { return j.args.value(0) == u"get-default-sink" || j.args.value(0) == u"get-default-source"
                                                        || j.args.value(2) == u"list"; }),
                  m_queue.end());
    auto defaults = std::make_shared<QPair<QString, QString>>();
    enqueue({u"get-default-sink"_s}, [defaults](int code, const QString &out) { if (code == 0) defaults->first = out.trimmed(); });
    enqueue({u"get-default-source"_s}, [defaults](int code, const QString &out) { if (code == 0) defaults->second = out.trimmed(); });
    enqueue({u"-f"_s, u"json"_s, u"list"_s, u"sinks"_s}, [this, defaults](int code, const QString &out) {
        m_available = code == 0;
        m_defaultOutput = defaults->first;
        m_outputs = code == 0 ? parseDevices(out.toUtf8(), m_defaultOutput) : QVariantList();
    });
    enqueue({u"-f"_s, u"json"_s, u"list"_s, u"sources"_s}, [this, defaults](int code, const QString &out) {
        m_defaultInput = defaults->second;
        m_inputs = code == 0 ? parseDevices(out.toUtf8(), m_defaultInput) : QVariantList();
        Q_EMIT changed();
        updateMeter();
    });
}

void AudioBackend::setDefaultOutput(const QString &name)
{
    if (!sane(name) || name == m_defaultOutput)
        return;
    enqueue({u"set-default-sink"_s, name});
    refresh();
}

void AudioBackend::setDefaultInput(const QString &name)
{
    if (!sane(name) || name == m_defaultInput)
        return;
    enqueue({u"set-default-source"_s, name});
    refresh();
}

static QString percent(qreal v) { return QString::number(std::lround(std::clamp(v, 0.0, 1.0) * 100)) + u'%'; }

static void setLocalVolume(QVariantList &list, const QString &name, const char *key, const QVariant &value)
{
    for (QVariant &v : list) {
        QVariantMap m = v.toMap();
        if (m.value(u"name"_s).toString() == name) {
            m[QString::fromLatin1(key)] = value;
            v = m;
        }
    }
}

void AudioBackend::setOutputVolume(qreal v)
{
    if (!m_available || m_defaultOutput.isEmpty())
        return;
    setLocalVolume(m_outputs, m_defaultOutput, "volume", std::clamp(v, 0.0, 1.0));
    Q_EMIT changed();
    const QString sink = m_defaultOutput;
    m_pendingVolume = [this, sink, v] { enqueue({u"set-sink-volume"_s, sink, percent(v)}); };
    m_volumeDebounce.start();
}

void AudioBackend::setOutputMuted(bool on)
{
    if (!m_available || m_defaultOutput.isEmpty())
        return;
    setLocalVolume(m_outputs, m_defaultOutput, "muted", on);
    Q_EMIT changed();
    enqueue({u"set-sink-mute"_s, m_defaultOutput, on ? u"1"_s : u"0"_s});
}

void AudioBackend::setInputVolume(qreal v)
{
    if (!m_available || m_defaultInput.isEmpty())
        return;
    setLocalVolume(m_inputs, m_defaultInput, "volume", std::clamp(v, 0.0, 1.0));
    Q_EMIT changed();
    const QString source = m_defaultInput;
    m_pendingVolume = [this, source, v] { enqueue({u"set-source-volume"_s, source, percent(v)}); };
    m_volumeDebounce.start();
}

void AudioBackend::setMetering(bool on)
{
    if (m_metering == on)
        return;
    m_metering = on;
    Q_EMIT meteringChanged();
    updateMeter();
}

void AudioBackend::updateMeter()
{
    if (!m_levelSource)
        return;
    const bool want = m_metering && m_available && !m_defaultInput.isEmpty();
    if (!want) {
        m_levelSource->stop();
        m_meterSource.clear();
        if (m_level != 0) {
            m_level = 0;
            Q_EMIT levelChanged();
        }
        return;
    }
    if (m_levelSource->running() && m_meterSource == m_defaultInput)
        return;
    m_meterSource = m_defaultInput;
    m_levelSource->start(m_defaultInput, [this](qreal l) {
        // fast attack, slow release, like a VU meter
        const qreal next = l > m_level ? l : m_level * 0.7 + l * 0.3;
        if (std::abs(next - m_level) > 0.005) {
            m_level = next;
            Q_EMIT levelChanged();
        }
    });
}

void AudioBackend::playAlert(const QString &id, qreal volume, const QString &device)
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/sounds/shelf/stereo/shelf-"_s;
    QString file = base + (id.isEmpty() ? u"notification"_s : id) + u".oga"_s;
    if (!ShellSettings::alertSounds().contains(id) && !id.isEmpty())
        return;
    if (!QFileInfo::exists(file))
        return;
    const QString dev = sane(device) ? device : QString();
    for (const QString &player : {u"pw-play"_s, u"paplay"_s}) {
        if (m_runner->hasProgram(player)) {
            m_runner->run(player, ShellSettings::playerArguments(player, file, volume, dev), 10000, this, {});
            return;
        }
    }
}
