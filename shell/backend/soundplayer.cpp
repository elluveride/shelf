#include "soundplayer.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QTimer>

#include <pipewire/pipewire.h>
#include <sndfile.h>
#include <spa/param/audio/format-utils.h>

#include <array>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

namespace
{
constexpr int kVoices = 8, kMaxSeconds = 12, kQuietMs = 1500;

struct Sample {
    std::vector<int16_t> stereo;
    int rate = 0;
    QDateTime changed;
    qint64 ms() const { return rate ? qint64(stereo.size() / 2) * 1000 / rate : 0; }
};
using SamplePtr = std::shared_ptr<const Sample>;

SamplePtr decode(const QString &file)
{
    SF_INFO info{};
    SNDFILE *f = sf_open(QFile::encodeName(file).constData(), SFM_READ, &info);
    if (!f)
        return {};
    auto s = std::make_shared<Sample>();
    if (info.channels >= 1 && info.channels <= 8 && info.samplerate >= 8000 && info.samplerate <= 192000
        && info.frames > 0 && info.frames <= qint64(kMaxSeconds) * info.samplerate) {
        std::vector<int16_t> all(size_t(info.frames) * info.channels);
        const sf_count_t n = sf_readf_short(f, all.data(), info.frames);
        s->stereo.resize(size_t(n) * 2);
        for (sf_count_t i = 0; i < n; ++i) {
            s->stereo[i * 2] = all[i * info.channels];
            s->stereo[i * 2 + 1] = all[i * info.channels + (info.channels > 1 ? 1 : 0)];
        }
        s->rate = info.samplerate;
        s->changed = QFileInfo(file).lastModified();
    }
    sf_close(f);
    return s->stereo.empty() ? SamplePtr() : s;
}

// One output at one rate. The sound server's own thread calls process(): it takes no locks and frees nothing.
struct Out {
    struct Voice {
        std::atomic<const Sample *> sample{nullptr};   // null: free
        size_t at = 0;
        float volume = 1;
    };
    pw_stream *stream = nullptr;
    spa_hook hook{};
    std::array<Voice, kVoices> voices;
    std::array<SamplePtr, kVoices> kept;   // what a voice plays stays alive (the caller's thread)
    std::atomic<bool> broken{false}, connected{false};
    qint64 until = 0;                      // when the last sound is over, ms

    void process()
    {
        pw_buffer *b = pw_stream_dequeue_buffer(stream);
        if (!b)
            return;
        spa_data &out = b->buffer->datas[0];
        auto *p = static_cast<float *>(out.data);
        if (!p) {
            pw_stream_queue_buffer(stream, b);
            return;
        }
        uint32_t n = out.maxsize / (2 * sizeof(float));
        if (b->requested)
            n = std::min<uint32_t>(n, b->requested);
        std::fill_n(p, n * 2, 0.f);
        for (Voice &v : voices) {
            const Sample *s = v.sample.load(std::memory_order_acquire);
            if (!s)
                continue;
            const size_t frames = std::min<size_t>(n, s->stereo.size() / 2 - v.at);
            for (size_t i = 0; i < frames * 2; ++i)
                p[i] += s->stereo[v.at * 2 + i] * v.volume / 32768.f;
            v.at += frames;
            if (v.at * 2 >= s->stereo.size())
                v.sample.store(nullptr, std::memory_order_release);
        }
        out.chunk->offset = 0;
        out.chunk->stride = 2 * sizeof(float);
        out.chunk->size = n * 2 * sizeof(float);
        pw_stream_queue_buffer(stream, b);
    }
};

const pw_stream_events kStreamEvents = [] {
    pw_stream_events e{};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.state_changed = [](void *o, pw_stream_state, pw_stream_state now, const char *) {
        auto *out = static_cast<Out *>(o);
        if (now == PW_STREAM_STATE_ERROR || now == PW_STREAM_STATE_UNCONNECTED)
            out->broken = true;
        else if (now == PW_STREAM_STATE_PAUSED || now == PW_STREAM_STATE_STREAMING)
            out->connected = true;
    };
    e.process = [](void *o) { static_cast<Out *>(o)->process(); };
    return e;
}();
}

struct SoundPlayer::Private {
    QMutex mutex;   // samples, outs, server
    QHash<QString, SamplePtr> samples;
    QHash<QString, std::shared_ptr<Out>> outs;   // "<rate> <device>"
    pw_thread_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    spa_hook coreHook{};
    std::atomic<bool> gone{false};   // the sound server ended (an update, a crash)
    std::atomic<bool> preparing{false};
    QTimer rest;

    bool connectServer()   // mutex held
    {
        if (core && !gone)
            return true;
        disconnectServer();
        gone = false;
        loop = pw_thread_loop_new("shelf-sounds", nullptr);
        if (!loop)
            return false;
        context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
        if (context && pw_thread_loop_start(loop) == 0) {
            pw_thread_loop_lock(loop);
            core = pw_context_connect(context, nullptr, 0);
            if (core) {
                static const pw_core_events events = [] {
                    pw_core_events e{};
                    e.version = PW_VERSION_CORE_EVENTS;
                    e.error = [](void *p, uint32_t id, int, int res, const char *) {
                        if (id == PW_ID_CORE && res == -EPIPE)
                            static_cast<Private *>(p)->gone = true;
                    };
                    return e;
                }();
                spa_zero(coreHook);
                pw_core_add_listener(core, &coreHook, &events, this);
            }
            pw_thread_loop_unlock(loop);
        }
        if (!core)
            disconnectServer();
        return core;
    }
    void disconnectServer()
    {
        if (loop) {
            pw_thread_loop_lock(loop);
            for (const auto &o : std::as_const(outs))
                if (o->stream)
                    pw_stream_destroy(o->stream);
            if (core)
                pw_core_disconnect(core);
            pw_thread_loop_unlock(loop);
            pw_thread_loop_stop(loop);
            if (context)
                pw_context_destroy(context);
            pw_thread_loop_destroy(loop);
        }
        outs.clear();
        loop = nullptr;
        context = nullptr;
        core = nullptr;
    }
    std::shared_ptr<Out> out(int rate, const QString &device)   // mutex held
    {
        const QString key = QString::number(rate) + u' ' + device;
        if (const auto o = outs.value(key); o && !o->broken)
            return o;
        auto o = std::make_shared<Out>();
        pw_thread_loop_lock(loop);
        if (const auto old = outs.take(key); old && old->stream)
            pw_stream_destroy(old->stream);
        pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_ROLE, "Event",
                                                 PW_KEY_APP_NAME, "Shelf", PW_KEY_NODE_NAME, "shelf-sounds", PW_KEY_NODE_DESCRIPTION, "Shelf", nullptr);
        pw_properties_setf(props, PW_KEY_NODE_LATENCY, "256/%d", rate);
        if (!device.isEmpty())
            pw_properties_set(props, PW_KEY_TARGET_OBJECT, device.toUtf8().constData());
        o->stream = pw_stream_new(core, "shelf-sounds", props);
        if (o->stream) {
            pw_stream_add_listener(o->stream, &o->hook, &kStreamEvents, o.get());
            uint8_t buffer[1024];
            spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
            spa_audio_info_raw info{};
            info.format = SPA_AUDIO_FORMAT_F32;
            info.rate = uint32_t(rate);
            info.channels = 2;
            info.position[0] = SPA_AUDIO_CHANNEL_FL;
            info.position[1] = SPA_AUDIO_CHANNEL_FR;
            const spa_pod *params[] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
            if (pw_stream_connect(o->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                                  pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS | PW_STREAM_FLAG_INACTIVE),
                                  params, 1) < 0) {
                pw_stream_destroy(o->stream);
                o->stream = nullptr;
            }
        }
        pw_thread_loop_unlock(loop);
        if (!o->stream)
            return {};
        outs.insert(key, o);
        return o;
    }
    void quiet()   // what has nothing left to play stops asking for data: the sound card may sleep
    {
        if (!mutex.tryLock()) {   // busy connecting: the caller must not wait for it
            rest.start(500);
            return;
        }
        const std::unique_lock<QMutex> lock(mutex, std::adopt_lock);
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        qint64 next = 0;
        if (loop)
            pw_thread_loop_lock(loop);
        for (const auto &o : std::as_const(outs)) {
            if (o->until && now >= o->until) {
                pw_stream_set_active(o->stream, false);
                o->until = 0;
                for (int i = 0; i < kVoices; ++i)
                    if (!o->voices[i].sample)
                        o->kept[i].reset();
            } else if (o->until) {
                next = std::max(next, o->until - now);
            }
        }
        if (loop)
            pw_thread_loop_unlock(loop);
        if (next)
            rest.start(int(next));
    }
};

SoundPlayer::SoundPlayer() : d(new Private)
{
    pw_init(nullptr, nullptr);
    d->rest.setSingleShot(true);
    QObject::connect(&d->rest, &QTimer::timeout, [this] { d->quiet(); });
}

SoundPlayer::~SoundPlayer() { d->disconnectServer(); }

SoundPlayer &SoundPlayer::instance()
{
    static auto *player = new SoundPlayer;   // its threads end with the process
    return *player;
}

void SoundPlayer::prepare(const QStringList &files, const QString &device)
{
    if (d->preparing.exchange(true))
        return;
    std::thread([this, files, device] {
        for (const QString &f : files) {
            {
                const QMutexLocker lock(&d->mutex);
                if (const auto s = d->samples.value(f); s && s->changed == QFileInfo(f).lastModified())
                    continue;
            }
            const auto s = decode(f);
            const QMutexLocker lock(&d->mutex);
            if (s)
                d->samples.insert(f, s);
            else
                d->samples.remove(f);
        }
        {
            const QMutexLocker lock(&d->mutex);
            if (d->samples.size() > 24)   // sounds of apps that notified once
                for (const QString &f : d->samples.keys())
                    if (!files.contains(f))
                        d->samples.remove(f);
            if (d->connectServer())
                for (const QString &f : files)
                    if (const auto s = d->samples.value(f))
                        d->out(s->rate, device);
        }
        d->preparing = false;
    }).detach();
}

bool SoundPlayer::play(const QString &file, double volume, const QString &device)
{
    // busy connecting: the caller must not wait for it
    if (!d->mutex.tryLock(2))
        return false;
    const std::unique_lock<QMutex> lock(d->mutex, std::adopt_lock);
    const auto s = d->samples.value(file);
    const auto o = s && d->core && !d->gone ? d->outs.value(QString::number(s->rate) + u' ' + device) : nullptr;
    if (!o || o->broken || !o->connected || s->changed != QFileInfo(file).lastModified()) {
        QMetaObject::invokeMethod(&d->rest, [this, file, device] { prepare({file}, device); }, Qt::QueuedConnection);   // for the next time
        return false;
    }
    for (int i = 0; i < kVoices; ++i) {
        auto &v = o->voices[i];
        if (v.sample)
            continue;
        o->kept[i] = s;
        v.at = 0;
        v.volume = float(std::clamp(volume, 0.0, 1.0));
        v.sample.store(s.get(), std::memory_order_release);
        break;   // eight at once are enough: one more isn't heard anyway
    }
    pw_thread_loop_lock(d->loop);
    pw_stream_set_active(o->stream, true);
    pw_thread_loop_unlock(d->loop);
    o->until = std::max(o->until, QDateTime::currentMSecsSinceEpoch() + s->ms() + kQuietMs);
    if (!d->rest.isActive())
        d->rest.start(int(s->ms()) + kQuietMs);
    return true;
}
