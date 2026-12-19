// XePlayer local SDR decoder. FFmpeg 7.1+, libdav1d and libvpx VP8/VP9.
// The callback borrows the AVFrame only until return. xe_pack writes active
// samples directly into locked CV planes. No staging frame or swscale pass.
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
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

int xe_decode(const char *path, int threads, void *ctx, XeFrame callback) {
    struct stat info;
    if (!path || path[0] != '/' || stat(path, &info) || !S_ISREG(info.st_mode) || !callback ||
        threads < 1 || threads > 32)
        return AVERROR(EINVAL);
    AVFormatContext *format = NULL;
    AVCodecContext *decoder = NULL;
    AVPacket *packet = NULL;
    AVFrame *frame = NULL;
    AVDictionary *options = NULL;
    int rc, stream = -1;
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
    TRY(av_dict_set(&options, "protocol_whitelist", "file", 0));
    TRY(av_dict_set(&options, "format_whitelist", "matroska,webm,mov,mp4,m4a,3gp,3g2,mj2,ivf", 0));
    TRY(avformat_open_input(&format, path, NULL, &options));
    if (strstr(format->iformat->name, "matroska"))
        REQUIRE(segmentFits(path, info.st_size));
    TRY(avformat_find_stream_info(format, NULL));
    for (unsigned i = 0; i < format->nb_streams; ++i) {
        if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            stream = (int)i;
            break;
        }
    }
    REQUIRE(stream >= 0);
    AVStream *s = format->streams[stream];
    const AVCodecParameters *p = s->codecpar;
    REQUIRE(dimensions(p->width, p->height) && p->color_range != AVCOL_RANGE_JPEG &&
            p->color_trc != AVCOL_TRC_SMPTE2084 && p->color_trc != AVCOL_TRC_ARIB_STD_B67 &&
            s->time_base.num > 0 && s->time_base.den > 0);
    for (int i = 0; i < p->nb_coded_side_data; ++i)
        REQUIRE(!unsupported(p->coded_side_data[i].type));
    int codec;
    const char *decoderName;
    switch (p->codec_id) {
        case AV_CODEC_ID_AV1: codec = 1; decoderName = "libdav1d"; break;
        case AV_CODEC_ID_VP8: codec = 8; decoderName = "libvpx"; break;
        case AV_CODEC_ID_VP9: codec = 9; decoderName = "libvpx-vp9"; break;
        default: REQUIRE(0);
    }
    const AVCodec *impl = avcodec_find_decoder_by_name(decoderName);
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
    decoder->thread_count = threads;
    decoder->pkt_timebase = s->time_base;
    decoder->max_pixels = 3840 * 2160;
    decoder->err_recognition = AV_EF_EXPLODE;
    TRY(avcodec_open2(decoder, impl, NULL));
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
            REQUIRE(codec != 8 || depth(frame) == 8);
            int m = matrix(frame);
            REQUIRE(m && frame->pts != AV_NOPTS_VALUE);
            if (!count)
                origin = frame->pts;
            REQUIRE(frame->pts >= origin && (origin >= 0 || frame->pts <= INT64_MAX + origin));
            int64_t pts = av_rescale_q(frame->pts - origin, s->time_base, AV_TIME_BASE_Q);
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
    REQUIRE(count && (!s->nb_frames || (samples == s->nb_frames && count == samples - discarded)) &&
            (!format->pb || !format->pb->error));
    rc = 0;
done:
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&decoder);
    avformat_close_input(&format);
    av_dict_free(&options);
    return rc;
#undef TRY
#undef REQUIRE
}

#ifdef XE_DECODE_TEST
// Host consumer for comparing all active bytes against ffmpeg -pix_fmt
// nv12/p010le -f rawvideo, independently checking row padding, cancellation,
// drain and PTS. This exercises CPU decode and packing only, before CoreVideo.
#include <stdlib.h>
struct check {
    int frames, cancel;
    double last;
};

static int output(void *ctx, void *f, int codec, int w, int h, int bits, int matrix, double pts) {
    struct check *c = ctx;
    if (!c->frames)
        fprintf(stderr, "codec=%d size=%dx%d bits=%d matrix=%d\n", codec, w, h, bits, matrix);
    if (c->frames ? pts <= c->last : pts != 0)
        return 1;
    c->last = pts;
    ++c->frames;
    if (c->cancel)
        return 7;
    const int row = w * (bits == 10 ? 2 : 1);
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
    if (argc != 3)
        return 2;
    struct check c = {.cancel = !strcmp(argv[2], "cancel")};
    int rc = xe_decode(argv[1], c.cancel ? 2 : atoi(argv[2]), &c, output);
    fprintf(stderr, "frames=%d last=%.6f rc=%d\n", c.frames, c.last, rc);
    if (c.cancel)
        return !(rc == 7 && c.frames == 1);
    return rc != 0 || fflush(stdout) != 0;
}
#endif
