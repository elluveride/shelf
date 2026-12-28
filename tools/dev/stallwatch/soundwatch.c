/* Dev only: when does a sound start? Records the monitor of the default sink (in a nested session: the silent one of
 * quiet-sound.sh) and prints, for every onset after 120 ms of silence, the CLOCK_MONOTONIC time of its first sample in ns and how
 * long the graph's cycle was (the time is known to one cycle). "ready" comes first. */
#include <math.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdio.h>

struct data { struct pw_main_loop *loop; struct pw_stream *stream; long quiet; int ready; };

static void on_process(void *p)
{
    struct data *d = p;
    struct pw_buffer *b = pw_stream_dequeue_buffer(d->stream);
    if (!b) return;
    struct pw_time t;
    pw_stream_get_time_n(d->stream, &t, sizeof t);
    const float *s = b->buffer->datas[0].data;
    const long n = s ? b->buffer->datas[0].chunk->size / sizeof(float) : 0;
    if (!d->ready) { d->ready = 1; puts("ready"); fflush(stdout); }
    for (long i = 0; i < n; ++i) {
        if (fabsf(s[i]) < 0.004f) { ++d->quiet; continue; }
        if (d->quiet > 48000 * 12 / 100)
            printf("%lld %ld\n", (long long)(t.now + (i - n) * 1000000000LL / 48000), n), fflush(stdout);
        d->quiet = 0;
    }
    pw_stream_queue_buffer(d->stream, b);
}
static const struct pw_stream_events events = { PW_VERSION_STREAM_EVENTS, .process = on_process };

int main(int argc, char **argv)
{
    struct data d = { .quiet = 48000 };
    uint8_t buf[1024];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(buf, sizeof buf);
    pw_init(&argc, &argv);
    d.loop = pw_main_loop_new(NULL);
    d.stream = pw_stream_new_simple(pw_main_loop_get_loop(d.loop), "soundwatch",
        pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_STREAM_CAPTURE_SINK, "true",
                          PW_KEY_NODE_LATENCY, argc > 1 ? argv[1] : "1024/48000", NULL), &events, &d);
    const struct spa_pod *params[1] = { spa_format_audio_raw_build(&pb, SPA_PARAM_EnumFormat,
        &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32, .channels = 1, .rate = 48000)) };
    pw_stream_connect(d.stream, PW_DIRECTION_INPUT, PW_ID_ANY, PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS, params, 1);
    pw_main_loop_run(d.loop);
    return 0;
}
