// XePlayer local SDR decoder. FFmpeg 7.1+, libdav1d and libvpx-vp9.
// The callback borrows the AVFrame only until return. xe_pack writes active
// samples directly into locked CV planes. No staging frame or swscale pass.
#if defined(__linux__) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE
#endif
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
#include <sys/mman.h>
#include <unistd.h>
#include <libavcodec/avcodec.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

typedef int (*XeFrame)(void *, void *, int, int, int, int, int, double);

static int dimensions(int w, int h) {
    return w >= 2 && w <= 3840 && h >= 2 && h <= 2160 && !(w & 1) && !(h & 1);
}

static int depth(const AVFrame *f) {
    return f->format == AV_PIX_FMT_YUV420P ? 8 : f->format == AV_PIX_FMT_YUV420P10LE ? 10 : 0;
}

// Borrow read-only Y/U/V bytes until the callback returns. Native 10-bit
// samples occupy the low bits of little-endian words, unlike P010. Upload
// synchronously or acquire a separate reference before crossing a queue.
int xe_plane(void *frame, int plane, void **base, int *stride) {
    const AVFrame *f = frame;
    if (!base || !stride)
        return AVERROR(EINVAL);
    *base = NULL;
    *stride = 0;
    if (!f || plane < 0 || plane > 2 || !dimensions(f->width, f->height) || !depth(f))
        return AVERROR(EINVAL);
    int pitch = f->linesize[plane];
    int bytes = depth(f) == 10 ? 2 : 1;
    if (!f->data[plane] || pitch < bytes * (plane ? f->width / 2 : f->width) ||
        (bytes == 2 && (((uintptr_t)f->data[plane] | pitch) & 1)))
        return AVERROR(EINVAL);
    *base = f->data[plane];
    *stride = pitch;
    return 0;
}

// Intel little endian. Caller supplies height Y and height/2 UV rows.
int xe_pack(void *frame, void *y, int ys, void *uv, int uvs) {
    const AVFrame *f = frame;
    if (!f || !y || !uv || !dimensions(f->width, f->height) || !depth(f))
        return AVERROR(EINVAL);
    const int w = f->width, ten = depth(f) == 10;
    const int row = w * (1 + ten);
    if (ys < row || uvs < row || !f->data[0] || !f->data[1] || !f->data[2] ||
        f->linesize[0] < row || f->linesize[1] < row / 2 || f->linesize[2] < row / 2)
        return AVERROR(EINVAL);
    if (ten &&
        (((uintptr_t)y | (uintptr_t)uv | ys | uvs | (uintptr_t)f->data[0] | (uintptr_t)f->data[1] |
          (uintptr_t)f->data[2] | f->linesize[0] | f->linesize[1] | f->linesize[2]) &
         1))
        return AVERROR(EINVAL);
    for (size_t i = 0; i < (size_t)f->height; ++i) {
        uint8_t *dst = (uint8_t *)y + i * ys;
        const uint8_t *src = f->data[0] + i * f->linesize[0];
        if (!ten)
            memcpy(dst, src, row);
        else
            for (int j = 0; j < w; j++)
                ((uint16_t *)dst)[j] = ((const uint16_t *)src)[j] << 6;
    }
    for (size_t i = 0; i < (size_t)f->height / 2; ++i) {
        uint8_t *dst = (uint8_t *)uv + i * uvs;
        const uint8_t *u = f->data[1] + i * f->linesize[1];
        const uint8_t *v = f->data[2] + i * f->linesize[2];
        if (ten) {
            for (int j = 0; j < w / 2; j++) {
                ((uint16_t *)dst)[2 * j] = ((const uint16_t *)u)[j] << 6;
                ((uint16_t *)dst)[2 * j + 1] = ((const uint16_t *)v)[j] << 6;
            }
        } else {
            for (int j = 0; j < w / 2; j++) {
                dst[2 * j] = u[j];
                dst[2 * j + 1] = v[j];
            }
        }
    }
    return 0;
}

static int unsupported(enum AVPacketSideDataType t) {
    return t == AV_PKT_DATA_DISPLAYMATRIX || t == AV_PKT_DATA_MASTERING_DISPLAY_METADATA ||
           t == AV_PKT_DATA_CONTENT_LIGHT_LEVEL || t == AV_PKT_DATA_DOVI_CONF ||
           t == AV_PKT_DATA_DYNAMIC_HDR10_PLUS;
}

static int matrix(const AVFrame *f) {
    if (!dimensions(f->width, f->height) || !depth(f) || f->color_range != AVCOL_RANGE_MPEG ||
        f->color_trc == AVCOL_TRC_SMPTE2084 || f->color_trc == AVCOL_TRC_ARIB_STD_B67 ||
        f->decode_error_flags || (f->flags & (AV_FRAME_FLAG_CORRUPT | AV_FRAME_FLAG_INTERLACED)) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DISPLAYMATRIX) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DYNAMIC_HDR_PLUS) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DYNAMIC_HDR_VIVID) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DOVI_RPU_BUFFER) ||
        av_frame_get_side_data(f, AV_FRAME_DATA_DOVI_METADATA))
        return 0;
    switch (f->colorspace) {
        case AVCOL_SPC_BT709:
            return 709;
        case AVCOL_SPC_SMPTE170M:
        case AVCOL_SPC_BT470BG:
            return 601;
        case AVCOL_SPC_BT2020_NCL:
            return 2020;
        case AVCOL_SPC_UNSPECIFIED:
            return f->height <= 576 ? 601 : 709;
        default:
            return 0;
    }
}

// FFmpeg may log a truncated Matroska segment yet return ordinary EOF. Check
// declared top-level sizes (RFC 8794, section 6) without installing a global
// FFmpeg log callback inside the player. Unknown-length segments cannot prove
// completeness. Compare the sample's independent frame count/hash as well.
static int segmentFits(const char *path, uint64_t size) {
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return 0;
    int ok = 0;
    uint64_t offset = 0;
    while (offset < size) {
        uint64_t id = 0, length = 0;
        for (int field = 0; field < 2; ++field) {
            int byte = fgetc(fp);
            if (byte <= 0)
                goto finish;
            unsigned mask = 0x80, bytes = 1;
            while (!(byte & mask)) {
                mask >>= 1;
                ++bytes;
            }
            if (!field && bytes > 4)
                goto finish;
            uint64_t value = field ? byte ^ mask : (unsigned)byte;
            for (unsigned i = 1; i < bytes; ++i) {
                byte = fgetc(fp);
                if (byte < 0)
                    goto finish;
                value = (value << 8) | (unsigned)byte;
            }
            offset += bytes;
            if (!field)
                id = value;
            else if (value == (UINT64_C(1) << (7 * bytes)) - 1) {
                ok = id == 0x18538067;
                goto finish;
            } else
                length = value;
        }
        if (offset > size || length > size - offset)
            break;
        if (id == 0x18538067) {
            ok = 1;
            break;
        }
        offset += length;
        if (fseek(fp, (long)length, SEEK_CUR))
            break;
    }
finish:
    fclose(fp);
    return ok;
}

// Both duration probing and decoding use the same local demux policy.
// The caller closes *format on every exit, including probing failures.
static int openVideo(const char *path, AVFormatContext **format) {
    struct stat info;
    if (!path || path[0] != '/' || stat(path, &info) || !S_ISREG(info.st_mode))
        return AVERROR(EINVAL);
    AVDictionary *options = NULL;
    int rc = av_dict_set(&options, "protocol_whitelist", "file", 0);
    if (rc >= 0)
        rc = av_dict_set(&options, "format_whitelist", "matroska,webm,mov,mp4,m4a,3gp,3g2,mj2,ivf",
                         0);
    if (rc >= 0)
        rc = avformat_open_input(format, path, NULL, &options);
    av_dict_free(&options);
    if (rc < 0)
        return rc;
    if (strstr((*format)->iformat->name, "matroska") && !segmentFits(path, info.st_size))
        return AVERROR_INVALIDDATA;
    rc = avformat_find_stream_info(*format, NULL);
    if (rc < 0)
        return rc;
    for (unsigned i = 0; i < (*format)->nb_streams; ++i) {
        if ((*format)->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO)
            return (int)i;
    }
    return AVERROR_STREAM_NOT_FOUND;
}

// Classify only clear local video streams with a known calibration format.
int xe_profile(const char *path) {
    AVFormatContext *format = NULL;
    int index = openVideo(path, &format);
    int ok = 0;
    if (index >= 0) {
        AVStream *stream = format->streams[index];
        AVCodecParameters *p = stream->codecpar;
        const char *name = p->codec_id == AV_CODEC_ID_VP9 ? "vp9" :
                           p->codec_id == AV_CODEC_ID_AV1 ? "av1" : NULL;
        int bits = p->format == AV_PIX_FMT_YUV420P ? 8 :
                   p->format == AV_PIX_FMT_YUV420P10LE ? 10 : 0;
        if (name && dimensions(p->width, p->height)) {
            AVRational rate = av_guess_frame_rate(format, stream, NULL);
            double fps = rate.den ? av_q2d(rate) : 0;
            if (bits && p->width * 9 == p->height * 16 && fps >= 1 && fps <= 120)
                printf("%s-%d-%d-%d\n", name, bits, p->height, (int)(fps + .5));
            else
                puts(name);
            ok = 1;
        }
    }
    avformat_close_input(&format);
    return !ok;
}

// Seconds for the scrubber, not proof of a complete decode. WebM frequently
// only reports segment duration, which can include an audio tail.
double xe_duration(const char *path) {
    AVFormatContext *format = NULL;
    int index = openVideo(path, &format);
    double duration = 0;
    if (index >= 0) {
        AVStream *s = format->streams[index];
        if (s->duration > 0 && s->time_base.num > 0 && s->time_base.den > 0)
            duration = s->duration * av_q2d(s->time_base);
        else if (format->duration > 0)
            duration = format->duration / (double)AV_TIME_BASE;
    }
    avformat_close_input(&format);
    return duration;
}

// Page-backed pools shared by the optional VP9 DR1 and dav1d paths.
// get_buffer2 is serialized per decoder even with frame threading. Pool
// returns may occur concurrently on other threads, including after close.
typedef struct {
    AVBufferPool *planes[3];
    int width, height, format;
    int pitch[3];
} XePool;

typedef struct {
    AVBuffer *owner[3];
    uint8_t *start[3];
    size_t size[3];
    int width, height, format, pitch[3];
} XeLayout;

static char layoutTag;

static void unmapPlane(void *opaque, uint8_t *data) { munmap(data, (size_t)(uintptr_t)opaque); }

static AVBufferRef *mapPlane(size_t bytes) {
    // Anonymous VM supplies fresh zeroed pages. No sharing between sessions.
    void *data = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (data == MAP_FAILED)
        return NULL;
    AVBufferRef *ref = av_buffer_create(data, bytes, unmapPlane, (void *)(uintptr_t)bytes, 0);
    if (!ref)
        munmap(data, bytes);
    return ref;
}

static int createPools(AVCodecContext *decoder, AVFrame *frame, XePool *pool) {
    int w = frame->width, h = frame->height;
    long page = sysconf(_SC_PAGESIZE);
    int align[AV_NUM_DATA_POINTERS] = {0};
    avcodec_align_dimensions2(decoder, &w, &h, align);
    if (page <= 0 || page > INT_MAX || w < frame->width || h < frame->height || w > 8192 ||
        h > 8192)
        return AVERROR(EINVAL);
    // Keep equal U/V pitches and a 2:1 luma/chroma ratio.
    int pitch = FFALIGN(((w + 1) / 2) * (depth(frame) == 10 ? 2 : 1), 256);
    for (int i = 0; i < 3; ++i) {
        int a = align[i];
        if (a < 1 || a > page || page % a || (a & (a - 1)))
            return AVERROR(EINVAL);
        pitch = FFALIGN(pitch, a);
    }
    for (int i = 0; i < 3; ++i) {
        pool->pitch[i] = i ? pitch : pitch * 2;
        size_t bytes =
            (size_t)pool->pitch[i] * (i ? (h + 1) / 2 : h) + AV_INPUT_BUFFER_PADDING_SIZE;
        size_t size = (bytes + page - 1) / page * page;
        pool->planes[i] = av_buffer_pool_init(size, mapPlane);
        if (!pool->planes[i]) {
            while (i)
                av_buffer_pool_uninit(&pool->planes[--i]);
            return AVERROR(ENOMEM);
        }
    }
    pool->width = frame->width;
    pool->height = frame->height;
    pool->format = frame->format;
    return 0;
}

static int fillPlanes(XePool *pool, AVFrame *frame) {
    XeLayout *layout = av_mallocz(sizeof(*layout));
    if (!layout)
        return AVERROR(ENOMEM);
    frame->opaque_ref =
        av_buffer_create((uint8_t *)layout, sizeof(*layout), av_buffer_default_free, &layoutTag, 0);
    if (!frame->opaque_ref) {
        av_free(layout);
        return AVERROR(ENOMEM);
    }
    layout->width = frame->width;
    layout->height = frame->height;
    layout->format = frame->format;
    for (int i = 0; i < 3; ++i) {
        frame->buf[i] = av_buffer_pool_get(pool->planes[i]);
        if (!frame->buf[i]) {
            av_frame_unref(frame);
            return AVERROR(ENOMEM);
        }
        frame->data[i] = frame->buf[i]->data;
        frame->linesize[i] = layout->pitch[i] = pool->pitch[i];
        layout->owner[i] = frame->buf[i]->buffer;
        layout->start[i] = frame->buf[i]->data;
        layout->size[i] = frame->buf[i]->size;
    }
    frame->extended_data = frame->data;
    return 0;
}

static int getPlanes(AVCodecContext *decoder, AVFrame *frame, int flags) {
    (void)flags;
    XePool *pool = decoder->opaque;
    if (!pool || frame->buf[0] || frame->buf[1] || frame->buf[2] ||
        !dimensions(frame->width, frame->height) || !depth(frame) ||
        frame->format != decoder->pix_fmt || frame->opaque_ref)
        return AVERROR(EINVAL);
    if (!pool->planes[0]) {
        int rc = createPools(decoder, frame, pool);
        if (rc < 0)
            return rc;
    }
    if (frame->width != pool->width || frame->height != pool->height ||
        frame->format != pool->format)
        return AVERROR(EINVAL);

    return fillPlanes(pool, frame);
}

// Only read during the loan. Release each successful token exactly once,
// after the final use of its MTLBuffer, even when no command was submitted.
int xe_borrow(void *frame, int plane, void **base, int *stride, size_t *capacity, void **token) {
    AVFrame *f = frame;
    if (!base || !stride || !capacity || !token)
        return AVERROR(EINVAL);
    *base = *token = NULL;
    *stride = 0;
    *capacity = 0;
    if (!f || plane < 0 || plane > 2 || f->crop_left || f->crop_right || f->crop_top ||
        f->crop_bottom || !f->opaque_ref || av_buffer_get_opaque(f->opaque_ref) != &layoutTag ||
        f->opaque_ref->size != sizeof(XeLayout))
        return AVERROR(EINVAL);
    const XeLayout *layout = (const XeLayout *)f->opaque_ref->data;
    AVBufferRef *buf = f->buf[plane];
    if (!buf || buf->buffer != layout->owner[plane] || f->data[plane] != buf->data ||
        buf->data != layout->start[plane] || buf->size != layout->size[plane] ||
        f->width != layout->width || f->height != layout->height || f->format != layout->format ||
        f->linesize[plane] != layout->pitch[plane])
        return AVERROR(EINVAL);
    AVBufferRef *ref = av_buffer_ref(buf);
    if (!ref)
        return AVERROR(ENOMEM);
    *token = ref;
    *base = ref->data;
    *capacity = ref->size;
    *stride = f->linesize[plane];
    return 0;
}

void xe_release(void *token) {
    AVBufferRef *ref = token;
    av_buffer_unref(&ref);
}

#ifdef XE_DAV1D
#include "dav1d_planes.inc"
#endif

// Seek is relative to the selected video stream, in seconds. Preroll remains
// internal. The callback gets elapsed PTS from the requested instant, so its
// first frame may have a positive delay. Native VP9 is still CPU decoding.
static int decodeFile(const char *path, int threads, int nativeVP9, double seekSeconds, void *ctx,
                      XeFrame callback, int borrowed) {
    XePool pool = {0};
    if (!callback || threads < 1 || threads > 32 || (nativeVP9 != 0 && nativeVP9 != 1) ||
        !isfinite(seekSeconds) || seekSeconds < 0 || seekSeconds > 1e10)
        return AVERROR(EINVAL);
    AVFormatContext *format = NULL;
    AVCodecContext *decoder = NULL;
    AVPacket *packet = NULL;
    AVFrame *frame = NULL;
    int rc;
    const int64_t seek = (int64_t)(seekSeconds * AV_TIME_BASE + 0.5);
    int64_t preroll = 0;
    int64_t origin = 0, last = -1, count = 0, samples = 0, discarded = 0;
#define REQUIRE(ok)                                                                                \
    do {                                                                                           \
        if (!(ok)) {                                                                               \
            rc = AVERROR_INVALIDDATA;                                                              \
            goto done;                                                                             \
        }                                                                                          \
    } while (0)
#define TRY(expr)                                                                                  \
    do {                                                                                           \
        rc = (expr);                                                                               \
        if (rc < 0)                                                                                \
            goto done;                                                                             \
    } while (0)
    TRY(openVideo(path, &format));
    int stream = rc;
    AVStream *s = format->streams[stream];
    const AVCodecParameters *p = s->codecpar;
    REQUIRE(dimensions(p->width, p->height) && p->color_range != AVCOL_RANGE_JPEG &&
            p->color_trc != AVCOL_TRC_SMPTE2084 && p->color_trc != AVCOL_TRC_ARIB_STD_B67 &&
            s->time_base.num > 0 && s->time_base.den > 0);
    for (int i = 0; i < p->nb_coded_side_data; ++i)
        REQUIRE(!unsupported(p->coded_side_data[i].type));
    int codec = p->codec_id == AV_CODEC_ID_AV1 ? 1 : p->codec_id == AV_CODEC_ID_VP9 ? 9 : 0;
    REQUIRE(codec);
    const AVCodec *impl = avcodec_find_decoder_by_name(codec == 1  ? "libdav1d"
                                                       : nativeVP9 ? "vp9"
                                                                   : "libvpx-vp9");
    if (!impl) {
        rc = AVERROR_DECODER_NOT_FOUND;
        goto done;
    }
    decoder = avcodec_alloc_context3(impl);
    packet = av_packet_alloc();
    frame = av_frame_alloc();
    if (!decoder || !packet || !frame) {
        rc = AVERROR(ENOMEM);
        goto done;
    }
    TRY(avcodec_parameters_to_context(decoder, p));
    if (borrowed) {
        REQUIRE(nativeVP9 && codec == 9 && (impl->capabilities & AV_CODEC_CAP_DR1));
        decoder->opaque = &pool;
        decoder->get_buffer2 = getPlanes;
        decoder->apply_cropping = 0;
    }
    decoder->thread_count = threads;
    decoder->pkt_timebase = s->time_base;
    decoder->max_pixels = 3840 * 2160;
    decoder->err_recognition = AV_EF_EXPLODE;
    TRY(avcodec_open2(decoder, impl, NULL));
    if (seek) {
        REQUIRE(s->start_time != AV_NOPTS_VALUE);
        origin = s->start_time;
        int64_t delta = av_rescale_q_rnd(seek, AV_TIME_BASE_Q, s->time_base, AV_ROUND_DOWN);
        REQUIRE(delta >= 0 && origin <= INT64_MAX - delta);
        TRY(av_seek_frame(format, stream, origin + delta, AVSEEK_FLAG_BACKWARD));
    }
    fprintf(stderr, "software decoder=%s threads=%d avcodec=%u\n", impl->name, threads,
            avcodec_version());
    for (;;) {
        rc = av_read_frame(format, packet);
        int drain = rc == AVERROR_EOF;
        if (!drain && rc < 0)
            goto done;
        if (!drain && packet->stream_index != stream) {
            av_packet_unref(packet);
            continue;
        }
        REQUIRE(!(packet->flags & AV_PKT_FLAG_CORRUPT));
        // MP4 edit lists retain preroll samples needed to decode the visible range.
        // Send them to the decoder, but do not demand a presentation for them.
        if (!drain) {
            ++samples;
            if (packet->flags & AV_PKT_FLAG_DISCARD)
                ++discarded;
        }
        TRY(avcodec_send_packet(decoder, drain ? NULL : packet));
        av_packet_unref(packet);
        for (;;) {
            rc = avcodec_receive_frame(decoder, frame);
            if ((!drain && rc == AVERROR(EAGAIN)) || (drain && rc == AVERROR_EOF))
                break;
            if (rc < 0)
                goto done;
            int m = matrix(frame);
            REQUIRE(m && frame->pts != AV_NOPTS_VALUE);
            if (!seek && !count)
                origin = frame->pts;
            if (seek && frame->pts < origin) {
                ++preroll;
                av_frame_unref(frame);
                continue;
            }
            REQUIRE(frame->pts >= origin && (origin >= 0 || frame->pts <= INT64_MAX + origin));
            int64_t pts = av_rescale_q(frame->pts - origin, s->time_base, AV_TIME_BASE_Q);
            REQUIRE(pts >= 0);
            if (pts < seek) {
                ++preroll;
                av_frame_unref(frame);
                continue;
            }
            pts -= seek;
            REQUIRE(pts > last);
            last = pts;
            rc = callback(ctx, frame, codec, frame->width, frame->height, depth(frame), m,
                          pts / (double)AV_TIME_BASE);
            av_frame_unref(frame);
            if (rc)
                goto done;
            ++count;
        }
        if (drain)
            break;
    }
    REQUIRE(count &&
            (!s->nb_frames || ((seek ? samples <= s->nb_frames : samples == s->nb_frames) &&
                               count + preroll == samples - discarded)) &&
            (!format->pb || !format->pb->error));
    rc = 0;
done:
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&decoder);
    for (int i = 0; i < 3; ++i)
        av_buffer_pool_uninit(&pool.planes[i]);
    avformat_close_input(&format);
    return rc;
#undef TRY
#undef REQUIRE
}

int xe_decode_borrowed(const char *path, int threads, int nativeVP9, double seekSeconds, void *ctx,
                       XeFrame callback) {
    return decodeFile(path, threads, nativeVP9, seekSeconds, ctx, callback, 1);
}

int xe_decode_ex(const char *path, int threads, int nativeVP9, double seekSeconds, void *ctx,
                 XeFrame callback) {
    return decodeFile(path, threads, nativeVP9, seekSeconds, ctx, callback, 0);
}

int xe_decode(const char *path, int threads, void *ctx, XeFrame callback) {
    return xe_decode_ex(path, threads, 0, 0, ctx, callback);
}

#ifdef XE_DECODE_TEST
// Host consumer for comparing all active bytes against ffmpeg -pix_fmt
// nv12/p010le -f rawvideo, independently checking row padding, cancellation,
// drain and PTS. This exercises CPU decode and packing only, before CoreVideo.
#include <stdlib.h>
struct check {
    int frames, cancel, planar, borrowed;
    void *tokens[3], *bases[3], *copies[3];
    size_t capacities[3];
    double last;
};

static int output(void *ctx, void *f, int codec, int w, int h, int bits, int matrix, double pts) {
    struct check *c = ctx;
    if (!c->frames)
        fprintf(stderr, "codec=%d size=%dx%d bits=%d matrix=%d\n", codec, w, h, bits, matrix);
    if (c->frames ? pts <= c->last : (c->planar ? pts < 0 : pts != 0))
        return 1;
    c->last = pts;
    ++c->frames;
    if (c->cancel)
        return 7;
    const int row = w * (bits == 10 ? 2 : 1);
    if (c->planar) {
        void *base;
        int stride;
        if (c->borrowed && c->frames == 1) {
            AVFrame crop = *(AVFrame *)f;
            crop.crop_right = 2;
            void *token;
            size_t capacity;
            if (!xe_borrow(&crop, 0, &base, &stride, &capacity, &token)) {
                xe_release(token);
                return 1;
            }
        }
        if (!xe_plane(f, -1, &base, &stride) || !xe_plane(f, 3, &base, &stride))
            return 1;
        for (int i = 0; i < 3; i++) {
            void *token;
            size_t capacity;
            int rc = xe_borrow(f, i, &base, &stride, &capacity, &token);
            if (c->borrowed) {
                if (rc)
                    return 1;
                long page = sysconf(_SC_PAGESIZE);
                if (page <= 0 || (uintptr_t)base % page || capacity % page || stride % 256 ||
                    capacity < (size_t)stride * (i ? h / 2 : h)) {
                    xe_release(token);
                    return 1;
                }
                if (c->frames == 1) {
                    c->tokens[i] = token;
                    c->bases[i] = base;
                    c->capacities[i] = capacity;
                    c->copies[i] = malloc(capacity);
                    if (!c->copies[i])
                        return 1;
                    memcpy(c->copies[i], base, capacity);
                } else
                    xe_release(token); // AVFrame still owns this callback's view.
            } else {
                if (!rc) {
                    xe_release(token);
                    return 1;
                }
                if (xe_plane(f, i, &base, &stride))
                    return 1;
            }
            size_t bytes = i ? row / 2 : row;
            for (int r = 0; r < (i ? h / 2 : h); r++) {
                if (fwrite((uint8_t *)base + (size_t)r * stride, 1, bytes, stdout) != bytes)
                    return 1;
            }
        }
        return 0;
    }
    const int ys = row + 14, uvs = row + 26;
    size_t size = (size_t)ys * h + (size_t)uvs * h / 2;
    uint8_t *y = malloc(size);
    if (!y)
        return 1;
    memset(y, 0xab, size);
    uint8_t *uv = y + ys * h;
    int bad = !xe_pack(f, y, row - 1, uv, uvs) || !xe_pack(f, y, ys, uv, row - 1) ||
              xe_pack(f, y, ys, uv, uvs);
    for (int i = 0; !bad && i < h + h / 2; ++i) {
        int pitch = i < h ? ys : uvs;
        uint8_t *p = i < h ? y + i * ys : uv + (i - h) * uvs;
        for (int j = row; j < pitch; ++j)
            if (p[j] != 0xab)
                bad = 1;
        if (fwrite(p, 1, row, stdout) != (size_t)row)
            bad = 1;
    }
    free(y);
    return bad;
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[2], "duration")) {
        printf("%.6f\n", xe_duration(argv[1]));
        return 0;
    }
    // FILE THREADS NATIVE_VP9 SEEK_SECONDS emits native planar YUV for
    // comparison with the corresponding slice of an independent raw decode.
    // With a final "borrow", retain the first picture beyond decoder and pool teardown.
    int borrowed = argc == 6 && !strcmp(argv[5], "borrow");
    int (*extended)(const char *, int, int, double, void *, XeFrame) =
        borrowed ? xe_decode_borrowed : xe_decode_ex;
#ifdef XE_DAV1D
    if (argc == 6 && !strcmp(argv[5], "av1borrow")) {
        extended = xe_decode_av1_borrowed;
        borrowed = 1;
    }
#endif
    if (argc != 3 && argc != 5 && !borrowed)
        return 2;
    struct check c = {
        .cancel = !strcmp(argv[2], "cancel"), .planar = argc >= 5, .borrowed = borrowed};
    int rc = c.planar
                 ? extended(argv[1], c.cancel ? 2 : atoi(argv[2]), atoi(argv[3]),
                            strtod(argv[4], NULL), &c, output)
                 : xe_decode(argv[1], c.cancel ? 2 : atoi(argv[2]), &c, output);
    for (int i = 2; i >= 0; --i) {
        if (c.copies[i] && memcmp(c.copies[i], c.bases[i], c.capacities[i]))
            rc = 1;
        free(c.copies[i]);
        xe_release(c.tokens[i]);
    }
    fprintf(stderr, "frames=%d last=%.6f rc=%d\n", c.frames, c.last, rc);
    if (c.cancel)
        return !(rc == 7 && c.frames == 1);
    return rc != 0 || fflush(stdout) != 0;
}
#endif
