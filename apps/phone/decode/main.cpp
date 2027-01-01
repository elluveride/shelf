// shelf-phone-decode W H: H.264 from the phone in, pictures out (docs/phone.md, The screen). Decoders are the part that breaks on hostile
// input, so this one runs alone: once it is set up it can read fd 0, write fd 1, ask for memory and end. No files, no network, no other
// program, no second process, whatever gets into it.
//   fd 0: records of 4 bytes size (big-endian) and a picture (Annex B); the window sends the next one after the answer to the last
//   fd 1: a byte for each: 0 = nothing to see yet, 1 = a new picture lies in fd 3
//   fd 3: W * H * 4 bytes of shared memory, BGRx
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "door.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
}

static constexpr uint32_t kMost = 2097152;   // protocol.json, videoPicture
static constexpr int kSide = 4096;

static bool take(void *to, size_t n)
{
    auto *p = static_cast<uint8_t *>(to);
    while (n > 0) {
        const ssize_t got = read(0, p, n);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            return false;
        p += got;
        n -= size_t(got);
    }
    return true;
}

int main(int argc, char **argv)
{
    const int w = argc == 3 ? atoi(argv[1]) : 0, h = argc == 3 ? atoi(argv[2]) : 0;
    if (w < 16 || h < 16 || w > kSide || h > kSide)
        return 2;
    const size_t size = size_t(w) * size_t(h) * 4;
    struct stat st;
    if (fstat(3, &st) != 0 || size_t(st.st_size) < size)
        return 2;
    auto *out = static_cast<uint8_t *>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, 3, 0));
    if (out == MAP_FAILED)
        return 2;
    close_range(3, ~0U, 0);
    const rlimit none{0, 0}, memory{1U << 30, 1U << 30};
    setrlimit(RLIMIT_CORE, &none);   // what is on the phone's screen isn't written to the disk
    setrlimit(RLIMIT_NOFILE, &none);
    setrlimit(RLIMIT_AS, &memory);
    prctl(PR_SET_DUMPABLE, 0);
    prctl(PR_SET_PDEATHSIG, 9);

    av_log_set_callback([](void *, int, const char *, va_list) {});
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    AVCodecContext *c = codec ? avcodec_alloc_context3(codec) : nullptr;
    if (!c)
        return 3;
    c->thread_count = 1;   // one is enough (docs/phone.md), and there is no second one in here
    c->flags |= AV_CODEC_FLAG_LOW_DELAY;
    c->max_pixels = int64_t(kSide) * kSide;
    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    auto *buffer = static_cast<uint8_t *>(av_malloc(kMost + AV_INPUT_BUFFER_PADDING_SIZE));
    if (avcodec_open2(c, codec, nullptr) != 0 || !packet || !frame || !buffer || !closeTheDoor())
        return 3;

    SwsContext *sws = nullptr;
    uint8_t *const to[4] = {out, nullptr, nullptr, nullptr};
    const int stride[4] = {w * 4, 0, 0, 0};
    for (;;) {
        uint8_t head[4];
        if (!take(head, sizeof head))
            _exit(0);
        const uint32_t n = uint32_t(head[0]) << 24 | uint32_t(head[1]) << 16 | uint32_t(head[2]) << 8 | head[3];
        if (n == 0 || n > kMost || !take(buffer, n))
            _exit(4);
        memset(buffer + n, 0, AV_INPUT_BUFFER_PADDING_SIZE);
        packet->data = buffer;
        packet->size = int(n);
        uint8_t seen = 0;
        if (avcodec_send_packet(c, packet) == 0) {
            while (avcodec_receive_frame(c, frame) == 0) {
                // whatever size the stream says: the window gets the one the phone named
                sws = sws_getCachedContext(sws, frame->width, frame->height, AVPixelFormat(frame->format), w, h, AV_PIX_FMT_BGR0, SWS_BILINEAR, nullptr, nullptr, nullptr);
                if (sws) {
                    const int space = frame->colorspace == AVCOL_SPC_BT709 || (frame->colorspace == AVCOL_SPC_UNSPECIFIED && frame->height >= 720) ? SWS_CS_ITU709 : SWS_CS_ITU601;
                    sws_setColorspaceDetails(sws, sws_getCoefficients(space), frame->color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
                    sws_scale(sws, frame->data, frame->linesize, 0, frame->height, to, stride);
                    seen = 1;
                }
                av_frame_unref(frame);
            }
        }
        while (write(1, &seen, 1) < 0)
            if (errno != EINTR)
                _exit(0);
    }
}
