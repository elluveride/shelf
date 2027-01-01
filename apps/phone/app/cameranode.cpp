#include "cameranode.h"

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>

#include <atomic>
#include <cstring>

struct CameraNode::Private {
    pw_thread_loop *loop = nullptr;
    pw_stream *stream = nullptr;
    spa_hook hook{};
    QSize size;
    QImage picture;   // guarded by the loop's lock
    std::atomic_bool streaming = false;

    static void state(void *data, pw_stream_state, pw_stream_state now, const char *)
    {
        static_cast<Private *>(data)->streaming = now == PW_STREAM_STATE_STREAMING;
    }
    static void param(void *data, uint32_t id, const spa_pod *pod)
    {
        auto *d = static_cast<Private *>(data);
        if (!pod || id != SPA_PARAM_Format)
            return;
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        const int stride = d->size.width() * 4;
        const spa_pod *params[1] = {static_cast<const spa_pod *>(spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
            SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8), SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1), SPA_PARAM_BUFFERS_size, SPA_POD_Int(stride * d->size.height()),
            SPA_PARAM_BUFFERS_stride, SPA_POD_Int(stride), SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr))))};
        pw_stream_update_params(d->stream, params, 1);
    }
    static void process(void *data)
    {
        auto *d = static_cast<Private *>(data);
        pw_buffer *b = pw_stream_dequeue_buffer(d->stream);
        if (!b)
            return;
        spa_data &out = b->buffer->datas[0];
        const qsizetype bytes = qsizetype(d->size.width()) * 4 * d->size.height();
        if (out.data && out.maxsize >= bytes) {
            if (d->picture.size() == d->size && d->picture.sizeInBytes() == bytes)
                memcpy(out.data, d->picture.constBits(), size_t(bytes));
            else
                memset(out.data, 0, size_t(bytes));
            out.chunk->offset = 0;
            out.chunk->stride = d->size.width() * 4;
            out.chunk->size = uint32_t(bytes);
        }
        pw_stream_queue_buffer(d->stream, b);
    }
};

static const pw_stream_events kEvents = [] {
    pw_stream_events e{};
    e.version = PW_VERSION_STREAM_EVENTS;
    return e;
}();

CameraNode::CameraNode()
    : d(new Private)
{
}

CameraNode::~CameraNode()
{
    close();
}

bool CameraNode::open(const QString &name, const QSize &size)
{
    close();
    static const bool once = [] { pw_init(nullptr, nullptr); return true; }();
    Q_UNUSED(once)
    static pw_stream_events events = kEvents;
    events.state_changed = &Private::state;
    events.param_changed = &Private::param;
    events.process = &Private::process;
    d->size = size;
    d->loop = pw_thread_loop_new("phone-camera", nullptr);
    if (!d->loop)
        return false;
    const QByteArray label = name.toUtf8();
    d->stream = pw_stream_new_simple(pw_thread_loop_get_loop(d->loop), label.constData(),
                                     pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CLASS, "Video/Source", PW_KEY_MEDIA_ROLE, "Camera", PW_KEY_NODE_NAME, "shelf-phone-camera",
                                                       PW_KEY_NODE_DESCRIPTION, label.constData(), nullptr),
                                     &events, d.get());
    if (!d->stream) {
        close();
        return false;
    }
    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    spa_video_info_raw info{};
    info.format = SPA_VIDEO_FORMAT_BGRx;
    info.size = {uint32_t(size.width()), uint32_t(size.height())};
    info.framerate = {30, 1};
    const spa_pod *params[1] = {spa_format_video_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
    // we set the pace: a picture goes out when the phone has sent one
    if (pw_stream_connect(d->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, pw_stream_flags(PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_DRIVER), params, 1) < 0 || pw_thread_loop_start(d->loop) < 0) {
        close();
        return false;
    }
    return true;
}

void CameraNode::close()
{
    if (d->loop)
        pw_thread_loop_stop(d->loop);
    if (d->stream)
        pw_stream_destroy(d->stream);
    if (d->loop)
        pw_thread_loop_destroy(d->loop);
    d->stream = nullptr;
    d->loop = nullptr;
    d->streaming = false;
    d->picture = QImage();
}

void CameraNode::push(const QImage &picture)
{
    if (!d->stream || !d->streaming)
        return;
    pw_thread_loop_lock(d->loop);
    d->picture = picture;
    if (pw_stream_get_state(d->stream, nullptr) == PW_STREAM_STATE_STREAMING)
        pw_stream_trigger_process(d->stream);
    pw_thread_loop_unlock(d->loop);
}

bool CameraNode::used() const
{
    return d->streaming;
}
